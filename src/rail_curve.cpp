/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_curve.cpp Trace level curves through the native railway network. */

#include "stdafx.h"
#include "rail_curve.h"
#include "landscape.h"
#include "rail_map.h"
#include "train.h"
#include "vehicle_func.h"
#include "viewport_func.h"

#include "safeguards.h"

std::map<TileIndex, RailCurve> _rail_curves;

namespace {
/** Map each occupied tile to its step on the curve. Map nodes keep stable addresses. */
struct CurveLocation {
	const RailCurve *curve;
	size_t index;
};

std::unordered_map<TileIndex, CurveLocation> locations;

constexpr int UNIT = CurvePoint::UNIT;
constexpr int TILE = CurvePoint::TILE;
constexpr int ONE = 1 << 20;

/** Use the same integer coefficients on all clients. The quarter wave includes both axes. */
constexpr auto sine = [] {
	std::array<int, 257> values{};
	int64_t x = 1LL << 30;
	int64_t y = 0;
	for (int i = 0; i < 256; ++i) {
		values[i] = static_cast<int>((y + 512) >> 10);
		const auto nx = (x * 1073721611 - y * 6588356 + (1 << 29)) >> 30;
		y = (x * 6588356 + y * 1073721611 + (1 << 29)) >> 30;
		x = nx;
	}
	values[256] = ONE;
	return values;
}();

int Sin(int angle)
{
	angle &= 1023;
	int offset = angle & 255;
	int value = sine[(angle & 256) ? 256 - offset : offset];
	return angle >= 512 ? -value : value;
}

/** Interpolate within the table. At R32 one table interval spans more than three movement steps. */
int FineSin(int angle)
{
	const int phase = angle >> 12;
	return Sin(phase) + (Sin(phase + 1) - Sin(phase)) * (angle & 4095) / 4096;
}

int Scale(int distance, int factor)
{
	return static_cast<int>(static_cast<int64_t>(distance) * factor / ONE);
}

/** A native train advances by one unit on each moving axis per step. Measure
 * the smooth path in the same units. This also covers a corner crossed by
 * just one sample. Spread the difference in length over the complete run. */
void BuildMovement(RailCurve &line)
{
	const auto &path = line.path;
	std::vector<int64_t> distance(path.size());
	for (size_t i = 1; i < path.size(); ++i) {
		distance[i] = distance[i - 1] + std::max(std::abs(path[i].x - path[i - 1].x), std::abs(path[i].y - path[i - 1].y));
	}
	size_t count = 0;
	for (auto &step : line.steps) {
		step.first = count;
		count += IsDiagonalTrack(step.track) ? TILE_SIZE : TILE_SIZE / 2;
	}

	/* A tile owns its low edge. A train entering at the high edge starts
	 * one unit inside the tile. Match this convention at both ends. */
	auto high_edge = [](DiagDirection dir) { return dir == DiagDirection::NE || dir == DiagDirection::NW; };
	const size_t start = high_edge(line.steps.front().entry);
	const auto &last = line.steps.back();
	const size_t end = high_edge(TrackdirToExitdir(TrackEnterdirToTrackdir(last.track, last.entry)));
	line.movement.reserve(count);
	size_t j = 1, step = 0;
	for (size_t i = 0; i < count; ++i) {
		const int64_t d = distance.back() * static_cast<int64_t>(i + start) / static_cast<int64_t>(count + start - end);
		while (j + 1 < path.size() && distance[j] < d) ++j;
		if (step + 1 < line.steps.size() && line.steps[step + 1].first == i) line.steps[++step].sample = j - 1;
		const auto &a = path[j - 1], &b = path[j];
		const int span = std::max(1, static_cast<int>(distance[j] - distance[j - 1]));
		const int t = static_cast<int>(d - distance[j - 1]);
		auto &p = line.movement.emplace_back(t * 2 < span ? a : b);
		p.x = a.x + RoundDivSU((b.x - a.x) * t, span);
		p.y = a.y + RoundDivSU((b.y - a.y) * t, span);
	}
}

/** Keep the straight contact wire within one movement unit of the track centre. */
bool WireFits(const CurvePath &path, size_t first, size_t last)
{
	const auto &a = path[first], &b = path[last];
	const int length = static_cast<int>(last - first);
	for (int i = 1; i < length; ++i) {
		const auto &p = path[first + i];
		const int dx = p.x - a.x - RoundDivSU((b.x - a.x) * i, length);
		const int dy = p.y - a.y - RoundDivSU((b.y - a.y) * i, length);
		if (dx * dx + dy * dy > UNIT * UNIT) return false;
	}
	return true;
}

/** Start with the two-tile spacing of the conventional railway. On bends
 * increase the number of equal spans until each chord fits. Limit the
 * search to 16 tiles so a tight bend does not shorten distant spans. */
void BuildWireSupports(RailCurve &line)
{
	const size_t length = line.path.size() - 1;
	const size_t sections = CeilDiv(length, 16 * TILE_SIZE);
	line.supports.push_back(0);
	for (size_t section = 1; section <= sections; ++section) {
		const size_t first = line.supports.back();
		const size_t end = section * length / sections;
		const size_t count = line.supports.size();
		for (size_t spans = CeilDiv(end - first, 2 * TILE_SIZE); line.supports.back() < end; ++spans) {
			line.supports.resize(count);
			for (size_t j = 1; j <= spans; ++j) {
				const size_t next = first + (j * (end - first) + spans / 2) / spans;
				if (!WireFits(line.path, line.supports.back(), next)) break;
				line.supports.push_back(next);
			}
		}
	}
}

/** The point at a corner can cross two edges in one step. Include the
 * intermediate half track so the regular pathfinder sees a continuous route. */
void Trace(RailCurve &curve, DiagDirection entry, DiagDirection exit)
{
	auto &route = curve.steps;
	for (const auto &point : curve.path) {
		const TileIndex tile = point.Tile();
		if (!route.empty()) {
			const auto last = route.back().tile;
			if (last == tile) continue;
			if (DiagdirBetweenTiles(last, tile) == DiagDirection::Invalid) {
				const auto n = point.Normal();
				const auto middle = std::abs(n.y) >= std::abs(n.x) ? TileXY(TileX(tile), TileY(last)) : TileXY(TileX(last), TileY(tile));
				route.push_back({middle});
			}
		}
		route.push_back({tile});
	}
	for (size_t i = 0; i < route.size(); ++i) {
		auto &step = route[i];
		const auto next = i + 1 == route.size() ? exit : DiagdirBetweenTiles(step.tile, route[i + 1].tile);
		step.entry = entry;
		step.track = TrackBitsToTrack(DiagdirReachesTracks(entry) & DiagdirReachesTracks(ReverseDiagDir(next)));
		entry = next;
	}
}
} // namespace

Point CurvePoint::Normal() const
{
	return {-Scale(UNIT, Sin(this->angle)), Scale(UNIT, Sin(this->angle + 256))};
}

/** Use the screen axis perpendicular to the drag. Reversing the drag keeps
 * the same side of the chord for a given half of the destination tile. */
bool CurveStartsAlongX(TileIndex start, TileIndex end, Point cursor)
{
	const int x = cursor.x & TILE_UNIT_MASK;
	const int y = cursor.y & TILE_UNIT_MASK;
	const bool vertical = (TileX(start) < TileX(end)) == (TileY(start) < TileY(end));
	return vertical ? y < x : x + y >= static_cast<int>(TILE_SIZE);
}

/** Make a quarter circle between tile centres. Extend both tangents by half
 * a tile to meet the ordinary rail sprites exactly at the outer edges. */
std::optional<RailCurve> MakeRailCurve(TileIndex start, TileIndex end, bool x_first)
{
	if (start >= Map::Size() || end >= Map::Size() || !IsValidTile(start) || !IsValidTile(end) || start == end) return std::nullopt;
	if (TileX(start) > TileX(end)) std::swap(start, end);
	const int radius = TileX(end) - TileX(start);
	const int dy = static_cast<int>(TileY(end)) - static_cast<int>(TileY(start));
	if (radius != std::abs(dy)) return std::nullopt;
	const int sign = dy > 0 ? 1 : -1;
	const int x = TileX(start) * TILE + TILE / 2;
	const int y = TileY(start) * TILE + TILE / 2;
	const int z = GetTilePixelZ(start);
	const int length = (radius * static_cast<int>(TILE_SIZE) * 355 + 113) / 226;
	RailCurve curve{start, end, x_first};
	auto &path = curve.path;
	path.reserve(length + TILE_SIZE + 1);
	for (int i = 0; i <= length; ++i) {
		const int angle = static_cast<int>((static_cast<int64_t>(i) << 20) / length);
		const int along = Scale(radius * TILE, FineSin(angle));
		const int across = radius * TILE - Scale(radius * TILE, FineSin((1 << 20) - angle));
		const int heading = (angle + 2048) >> 12;
		path.push_back({x + (x_first ? along : across), y + sign * (x_first ? across : along), z, (sign * (x_first ? heading : 256 - heading)) & 1023});
	}
	const auto y_dir = dy > 0 ? DiagDirection::SE : DiagDirection::NW;
	Trace(curve, x_first ? DiagDirection::SW : y_dir, x_first ? y_dir : DiagDirection::SW);

	constexpr int half = TILE_SIZE / 2;
	const auto first = path.front(), last = path.back();
	path.insert(path.begin(), half, first);
	for (int i = 1; i <= half; ++i) {
		auto &p = path[half - i];
		p.x -= x_first ? i * UNIT : 0;
		p.y -= x_first ? 0 : sign * i * UNIT;
		path.push_back({last.x + (x_first ? 0 : i * UNIT), last.y + (x_first ? sign * i * UNIT : 0), z, last.angle});
	}
	return curve;
}

const RailCurve *GetRailCurve(TileIndex tile)
{
	const auto it = locations.find(tile);
	return it == locations.end() ? nullptr : it->second.curve;
}

void InstallRailCurve(RailCurve curve)
{
	BuildMovement(curve);
	BuildWireSupports(curve);
	const auto &line = _rail_curves.emplace(curve.start, std::move(curve)).first->second;
	for (size_t i = 0; i < line.steps.size(); ++i) locations.emplace(line.steps[i].tile, CurveLocation{&line, i});
}

/** Derive movement and wire positions from the saved endpoints. Only accept
 * intact routes and leave reservations on the native tiles untouched. */
bool RestoreRailCurve(TileIndex start, TileIndex end, bool x_first)
{
	auto curve = MakeRailCurve(start, end, x_first);
	if (!curve || curve->start != start || !IsPlainRailTile(start)) return false;
	for (const auto &step : curve->steps) {
		const auto t = step.tile;
		if (GetRailCurve(t) || !IsPlainRailTile(t) || HasSignals(t) || GetTileOwner(t) != GetTileOwner(start)) return false;
		if (GetTrackBits(t) != step.track || GetTileSlope(t) != SLOPE_FLAT || GetTileZ(t) != GetTileZ(start)) return false;
	}
	InstallRailCurve(std::move(*curve));
	return true;
}

void ForgetRailCurve(TileIndex tile)
{
	const auto *curve = GetRailCurve(tile);
	if (curve == nullptr) return;
	for (const auto &step : curve->steps) locations.erase(step.tile);
	const auto start = curve->start;
	_rail_curves.erase(start);
}

void ClearRailCurves()
{
	locations.clear();
	_rail_curves.clear();
}

/** Use the absolute sub-tile position so a reversal or reload gives the same point. */
const CurvePoint *CurveTrainPoint(const Train &train)
{
	const auto it = locations.find(train.tile);
	if (it == locations.end()) return nullptr;
	const auto &[line, index] = it->second;
	const auto &step = line->steps[index];
	if (!train.track.Test(step.track)) return nullptr;
	const uint x = train.x_pos & TILE_UNIT_MASK, y = train.y_pos & TILE_UNIT_MASK;
	const DiagDirectionIndexArray<uint> offset{TILE_UNIT_MASK - x, y, x, TILE_UNIT_MASK - y};
	const uint pos = offset[step.entry];
	if (!IsDiagonalTrack(step.track) && pos >= TILE_SIZE / 2) return nullptr;
	return &line->movement[step.first + pos];
}

/** Return an adjustment in viewport units for a camera or a vehicle sprite. */
Point CurveVehicleOffset(const Vehicle &vehicle, bool align_sprite)
{
	if (vehicle.type != VehicleType::Train || locations.empty()) return {};
	const auto *p = CurveTrainPoint(*Train::From(&vehicle));
	if (p == nullptr) return {};
	/* Project before rounding. Rounding world X and Y independently can
	 * move a sprite sideways by several pixels at maximum zoom. */
	const auto delta = RemapCoords(p->x - vehicle.x_pos * UNIT, p->y - vehicle.y_pos * UNIT, 0);
	Point offset{RoundDivSU(delta.x, UNIT), RoundDivSU(delta.y, UNIT)};
	if (!align_sprite || IsCustomVehicleSpriteNum(vehicle.spritenum)) return offset;

	/* The eight original views have different origins and bounding boxes.
	 * Centre them on the diagonal vehicle pivot during a turn. Fade out
	 * the correction as the tangent reaches a native sprite direction. */
	const int weight = std::min(32, std::abs(((p->angle + 64) & 127) - 64));
	if (weight == 0) return offset;
	Rect rect;
	vehicle.sprite_cache.sprite_seq.GetBounds(&rect);
	const auto &bounds = vehicle.bounds;
	const auto origin = RemapCoords(bounds.origin.x + bounds.offset.x, bounds.origin.y + bounds.offset.y, 0);
	const int cx = origin.x + (rect.left + rect.right + 1) / 2;
	const int cy = origin.y + (rect.top + rect.bottom + 1) / 2;
	constexpr int scale = ZOOM_BASE;
	constexpr Point pivot{scale, -4 * scale};
	offset.x += RoundDivSU((pivot.x - cx) * weight, 32);
	offset.y += RoundDivSU((pivot.y - cy) * weight, 32);
	return offset;
}
