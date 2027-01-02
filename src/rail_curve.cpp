/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_curve.cpp Trace rail curves through the native railway network. */

#include "stdafx.h"
#include "rail_curve.h"
#include "rail_ramp.h"
#include "bridge_map.h"
#include "landscape.h"
#include "rail_map.h"
#include "road_map.h"
#include "tilearea_type.h"
#include "train.h"
#include "vehicle_func.h"
#include "viewport_func.h"

#include "safeguards.h"

std::map<RailCurveID, RailCurve> _rail_curves;

namespace {
/** Store both routes in endpoint order, including on the common approach. */
std::unordered_map<TileIndex, std::vector<CurveLocation>> locations;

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
		p.z = a.z + RoundDivSU((b.z - a.z) * t, span);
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

Track ThroughTrack(DiagDirection entry, DiagDirection exit)
{
	const auto tracks = DiagdirReachesTracks(entry) & DiagdirReachesTracks(ReverseDiagDir(exit));
	return tracks.Count() == 1 ? TrackBitsToTrack(tracks) : Track::Invalid;
}

/** The point at a corner can cross two edges in one step. Include the
 * intermediate half track so the regular pathfinder sees a continuous route. */
bool Trace(RailCurve &curve, DiagDirection entry, DiagDirection exit)
{
	auto &route = curve.steps;
	/* End samples lie on the boundary with the next conventional tile.
	 * Retain the original rounding for existing quarter turns. */
	const bool quarter = curve.shape == RailCurveShape::Arc90;
	const size_t skip = quarter ? 0 : 1;
	for (size_t i = skip; i < curve.path.size() - skip; ++i) {
		const auto &point = curve.path[i];
		if (point.x < 0 || point.y < 0 || static_cast<uint>(point.x / TILE) >= Map::MaxX() || static_cast<uint>(point.y / TILE) >= Map::MaxY()) return false;
		const TileIndex tile = quarter ? point.Tile() : TileXY(point.x / TILE, point.y / TILE);
		if (!IsValidTile(tile)) return false;
		if (!route.empty()) {
			const auto last = route.back().tile;
			if (last == tile) continue;
			/* A tangent can touch the next row at a single point. */
			if (route.size() > 1 && route[route.size() - 2].tile == tile) {
				route.pop_back();
				continue;
			}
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
		step.track = ThroughTrack(entry, next);
		if (step.track == Track::Invalid || !IsValidTile(step.tile)) return false;
		entry = next;
	}
	return !route.empty() && route.front().tile == curve.start && route.back().tile == curve.end;
}

/** Draw a tangent to a tile edge or to the next arc in local coordinates. */
void LineTo(CurvePath &path, int x, int y)
{
	const auto p = path.back();
	const int dx = x - p.x, dy = y - p.y;
	const int distance = std::max(std::abs(dx), std::abs(dy));
	if (distance < UNIT / 2) {
		path.back().x = x;
		path.back().y = y;
		return;
	}
	const int count = CeilDiv(distance, UNIT);
	for (int i = 1; i <= count; ++i) {
		path.push_back({p.x + static_cast<int>(int64_t{dx} * i / count), p.y + static_cast<int>(int64_t{dy} * i / count), 0, p.angle});
	}
}

/** Use the quarter-turn sine table for every arc. The signed sweep is in eighths of a turn. */
void AppendArc(CurvePath &path, int radius, int eighths)
{
	const auto p = path.back();
	const int r = eighths > 0 ? radius : -radius;
	const int cx = p.x - Scale(r, Sin(p.angle));
	const int cy = p.y + Scale(r, Sin(p.angle + 256));
	const int steps = static_cast<int>((int64_t{radius} * std::abs(eighths) * 355 + 226 * UNIT) / (452 * UNIT));
	for (int i = 1; i <= steps; ++i) {
		const int angle = p.angle * 4096 + static_cast<int>(int64_t{eighths} * 128 * 4096 * i / steps);
		path.push_back({cx + Scale(r, FineSin(angle)), cy - Scale(r, FineSin(angle + ONE)), 0, (angle + 2048) >> 12});
	}
}

/** The local X axis follows the longer tile displacement. A diagonal exit
 * must hit the midpoint of an edge, so fit the largest circle between the
 * two tangents and use the small remainder for straight track. */
bool MakeBend(RailCurve &curve, int run, int offset)
{
	const int length = run * TILE;
	const int shift = offset * TILE;
	auto &path = curve.path;
	const bool sideways = curve.shape == RailCurveShape::Arc135 || curve.shape == RailCurveShape::Arc180;
	bool exit_y = false;
	path.push_back(sideways ? CurvePoint{0, -TILE / 2, 0, 256} : CurvePoint{-TILE / 2, 0, 0, 0});
	const int diagonal = Sin(128);
	auto fit = [](int distance, int factor) { return static_cast<int>(int64_t{distance} * ONE / factor); };
	switch (curve.shape) {
		case RailCurveShape::Arc45:
		case RailCurveShape::S: {
			const bool s = curve.shape == RailCurveShape::S;
			exit_y = !s && shift < Scale(length, 2 * diagonal - ONE);
			const int x = s ? length / 2 : length + (exit_y ? 0 : TILE / 2);
			const int y = s ? shift / 2 : shift + (exit_y ? TILE / 2 : 0);
			/* Reserve the last half track for the diagonal approach. */
			const int clearance = !s && !exit_y ? TILE / 2 : 0;
			const int radius = std::min(fit(y - clearance, ONE - diagonal), fit(x - y, 2 * diagonal - ONE));
			const int lead = x - y - (2 * Scale(radius, diagonal) - radius);
			LineTo(path, lead, 0);
			AppendArc(path, radius, 1);
			if (s) {
				const auto p = path.back();
				LineTo(path, length - p.x, shift - p.y);
				AppendArc(path, radius, -1);
				LineTo(path, length + TILE / 2, shift);
			} else {
				LineTo(path, x, y);
			}
			break;
		}
		case RailCurveShape::Arc135: {
			const int x = length + TILE / 2;
			const int radius = std::min(fit(length, ONE + diagonal), fit(x + shift, ONE + 2 * diagonal));
			LineTo(path, 0, x + shift - radius - 2 * Scale(radius, diagonal));
			AppendArc(path, radius, -3);
			LineTo(path, x, shift);
			break;
		}
		case RailCurveShape::Arc180:
			LineTo(path, 0, 0);
			AppendArc(path, length / 2, -4);
			LineTo(path, length, -TILE / 2);
			break;
		default:
			return false;
	}

	/* Rotate or reflect the local axes onto the map. */
	const int x = TileX(curve.start) * TILE + TILE / 2;
	const int y = TileY(curve.start) * TILE + TILE / 2;
	const int z = GetTilePixelZ(curve.start);
	const bool swap = Delta(TileY(curve.start), TileY(curve.end)) == static_cast<uint>(run);
	int sx = TileX(curve.start) < TileX(curve.end) ? 1 : -1;
	int sy = TileY(curve.start) < TileY(curve.end) ? 1 : -1;
	if (curve.shape == RailCurveShape::Arc180) {
		if (swap)
			sx = curve.side ? 1 : -1;
		else
			sy = curve.side ? 1 : -1;
	}
	for (auto &p : path) {
		if (swap) {
			std::swap(p.x, p.y);
			p.angle = 256 - p.angle;
		}
		p.x = x + sx * p.x;
		p.y = y + sy * p.y;
		p.z = z * UNIT;
		if (sx < 0) p.angle = 512 - p.angle;
		if (sy < 0) p.angle = -p.angle;
		p.angle &= 1023;
	}
	const auto x_dir = sx > 0 ? DiagDirection::SW : DiagDirection::NE;
	const auto y_dir = sy > 0 ? DiagDirection::SE : DiagDirection::NW;
	const auto along = swap ? y_dir : x_dir;
	const auto across = swap ? x_dir : y_dir;
	const auto exit = curve.shape == RailCurveShape::Arc180 ? ReverseDiagDir(across) : (exit_y ? across : along);
	return Trace(curve, sideways ? across : along, exit);
}
} // namespace

Point CurvePoint::Normal() const
{
	return {-Scale(UNIT, Sin(this->angle)), Scale(UNIT, Sin(this->angle + 256))};
}

/** Use the screen axis perpendicular to the drag. Reversing the drag keeps
 * the same side of the chord for a given half of the destination tile. */
bool RailCurveSide(TileIndex start, TileIndex end, Point cursor)
{
	const int x = cursor.x & TILE_UNIT_MASK;
	const int y = cursor.y & TILE_UNIT_MASK;
	if (TileX(start) == TileX(end)) return x >= static_cast<int>(TILE_SIZE / 2);
	if (TileY(start) == TileY(end)) return y >= static_cast<int>(TILE_SIZE / 2);
	const bool vertical = (TileX(start) < TileX(end)) == (TileY(start) < TileY(end));
	return vertical ? y < x : x + y >= static_cast<int>(TILE_SIZE);
}

/** Shorter tile displacement for both the guides and the construction command.
 * The 45 and 135 degree chords and the S use tan(22.5 degrees), rounded to tiles. */
int RailCurveOffset(RailCurveShape shape, int run)
{
	switch (shape) {
		case RailCurveShape::Arc90:
			return run;
		case RailCurveShape::Arc180:
			return 0;
		case RailCurveShape::Arc45:
		case RailCurveShape::Arc135:
		case RailCurveShape::S:
			return (run * (2 * Sin(128) - ONE) + ONE / 2) / ONE;
		default:
			return -1;
	}
}

std::optional<RailCurve> MakeRailCurve(TileIndex start, TileIndex end, bool side, RailCurveShape shape)
{
	if (start >= Map::Size() || end >= Map::Size() || !IsValidTile(start) || !IsValidTile(end) || start == end) return std::nullopt;
	if (TileX(start) > TileX(end) || (TileX(start) == TileX(end) && TileY(start) > TileY(end))) std::swap(start, end);
	const int dx = TileX(end) - TileX(start);
	const int dy = static_cast<int>(TileY(end)) - static_cast<int>(TileY(start));
	const int run = std::max(dx, std::abs(dy));
	const int offset = std::min(dx, std::abs(dy));
	if (offset != RailCurveOffset(shape, run)) return std::nullopt;
	if (shape != RailCurveShape::Arc90) {
		if (run < 2) return std::nullopt;
		/* Reflect the bend by swapping which endpoint has the diagonal tangent. */
		if (shape == RailCurveShape::Arc45 || shape == RailCurveShape::Arc135) {
			const bool along_y = dx < std::abs(dy);
			const bool starts_on_x = shape == RailCurveShape::Arc45 ? !along_y : along_y;
			if (side != starts_on_x) std::swap(start, end);
		}
		RailCurve curve{start, end, side, shape};
		if (!MakeBend(curve, run, offset)) return std::nullopt;
		return curve;
	}

	/* Preserve the quarter-turn samples and tile order of the first saves. */
	const int radius = run;
	const bool x_first = side;
	const int sign = dy > 0 ? 1 : -1;
	const int x = TileX(start) * TILE + TILE / 2;
	const int y = TileY(start) * TILE + TILE / 2;
	const int z = GetTilePixelZ(start) * UNIT;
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
	if (!Trace(curve, x_first ? DiagDirection::SW : y_dir, x_first ? y_dir : DiagDirection::SW)) return std::nullopt;

	constexpr int half = TILE_SIZE / 2;
	const auto first = path.front(), last = path.back();
	path.insert(path.begin(), half, first);
	for (int i = 1; i <= half; ++i) {
		auto &p = path[half - i];
		p.x -= x_first ? i * UNIT : 0;
		p.y -= x_first ? 0 : sign * i * UNIT;
		path.push_back({last.x + (x_first ? 0 : i * UNIT), last.y + (x_first ? sign * i * UNIT : 0), z, last.angle});
	}
	/* One sample per map unit, including both half-tile tangents.
	 * Use the canonical endpoints so reversing the drag gives identical rails. */
	const int rise = GetTilePixelZ(end) * UNIT - z;
	if (std::abs(rise) == TILE_HEIGHT * UNIT) {
		const int run_length = curve.Length();
		for (int i = 0; i <= run_length; ++i) path[i].z = z + RoundDivSU(i * rise, run_length);
	}
	return curve;
}

/** A one-level embankment joins the lower ground to the upper platform.
 * Apply the ramp length limits to the distance along the rails. */
bool RailCurve::FitsTerrain() const
{
	if (GetTileSlope(this->start) != SLOPE_FLAT || GetTileSlope(this->end) != SLOPE_FLAT) return false;
	const auto [low, high] = std::minmax({GetTileZ(this->start), GetTileZ(this->end)});
	if (low != high) {
		if (high - low != 1 || this->shape != RailCurveShape::Arc90) return false;
		constexpr int min_length = 4 * TILE_SIZE;
		constexpr int max_length = (RailRamp::MAX_SPAN + 2) * TILE_SIZE;
		if (this->Length() < min_length || this->Length() > max_length) return false;
	}
	for (const auto &step : this->steps) {
		if (step.tile == this->start || step.tile == this->end) continue;
		if (GetTileZ(step.tile) != low || GetTileMaxZ(step.tile) > high) return false;
	}
	return true;
}

namespace {
/* Minimum centre distances in map units. The ground sprites need nine units.
 * A mast can stand four units from its axis with one more for its base.
 * Use the largest distance even if the player changes the track type later. */
constexpr int RAIL_GAP = 9;
constexpr int ELECTRIC_GAP = 10;
constexpr int MONORAIL_GAP = 9;
constexpr int MAGLEV_GAP = 9;
constexpr int CURVE_GAP = std::max({RAIL_GAP, ELECTRIC_GAP, MONORAIL_GAP, MAGLEV_GAP}) * UNIT;
static_assert(CURVE_GAP <= TILE);

/** The first tile after the points must connect to the through route. */
bool LeavesTurnout(const RailCurve &curve, TileIndex tile, DiagDirection entry)
{
	for (const auto end : {curve.start, curve.end}) {
		const auto turnout = curve.TurnoutAt(end);
		if (!turnout || turnout->direction != entry) continue;
		/* The next curve can supply the straight bit at these points. */
		if (!IsPlainRailTile(turnout->fork) || !HasTrack(turnout->fork, turnout->straight)) continue;
		if (tile == AddTileIndexDiffCWrap(turnout->fork, TileIndexDiffCByDiagDir(entry))) return true;
	}
	return false;
}

/** Native tracks connect the midpoints of two tile edges. A half track
 * has two moving axes, each with half the length of a tile. */
struct TrackSegment {
	TileIndex tile;
	Track track;
	Point start, end;

	TrackSegment(TileIndex tile, Track track) : tile(tile), track(track)
	{
		auto edge = [tile](Trackdir td) {
			const auto d = TileIndexDiffCByDiagDir(TrackdirToExitdir(td));
			return Point{static_cast<int>(TileX(tile)) * TILE + (1 + d.x) * (TILE / 2),
				static_cast<int>(TileY(tile)) * TILE + (1 + d.y) * (TILE / 2)};
		};
		const auto td = TrackToTrackdir(track);
		this->start = edge(td);
		this->end = edge(ReverseTrackdir(td));
	}

	bool Meets(const CurvePoint &p) const
	{
		return (this->start.x == p.x && this->start.y == p.y) || (this->end.x == p.x && this->end.y == p.y);
	}

	/** Project onto the finite segment. Scale squared distances by two on half tracks. */
	bool TooClose(const CurvePoint &p, const RailCurve &curve) const
	{
		const int dx = p.x - this->start.x, dy = p.y - this->start.y;
		if (std::abs(dx) >= TILE + CURVE_GAP || std::abs(dy) >= TILE + CURVE_GAP) return false;
		const int ux = (this->end.x - this->start.x) / (TILE / 2);
		const int uy = (this->end.y - this->start.y) / (TILE / 2);
		const int scale = ux * ux + uy * uy;
		const int along = dx * ux + dy * uy;
		const int beyond = along - std::clamp(along, 0, scale * (TILE / 2));
		const int across = dx * uy - dy * ux;
		if (beyond * beyond + across * across >= CURVE_GAP * CURVE_GAP * scale) return false;

		/* At a turnout the rails can still be close at the entrance.
		 * A projection inside the segment means they come closer again. */
		if (along > 0 && along < scale * (TILE / 2)) return true;
		const auto dir = TrackToTrackdir(this->track);
		const auto edge = along <= 0 ? dir : ReverseTrackdir(dir);
		return !LeavesTurnout(curve, this->tile, ReverseDiagDir(TrackdirToExitdir(edge)));
	}

	bool Overlaps(const RailCurve &curve, std::span<const CurvePoint> samples) const
	{
		if (this->Meets(curve.path.front()) || this->Meets(curve.path.back())) return false;
		return std::ranges::any_of(samples, [&](const auto &p) { return this->TooClose(p, curve); });
	}
};

/** The branches can still be closer than the normal clearance at the
 * exit. Exclude only the samples that move away from the other branch. */
std::span<const CurvePoint> BeyondTurnout(const RailCurve &line, const RailCurve &other)
{
	auto path = std::span<const CurvePoint>{line.path};
	for (bool reverse : {false, true}) {
		const auto &step = reverse ? line.steps.back() : line.steps.front();
		const auto entry = reverse ? ReverseDiagDir(TrackdirToExitdir(TrackEnterdirToTrackdir(step.track, step.entry))) : step.entry;
		if (!LeavesTurnout(other, step.tile, entry)) continue;

		int previous = 0;
		while (path.size() > 1) {
			const auto &p = reverse ? path.back() : path.front();
			int nearest = CURVE_GAP * CURVE_GAP;
			for (const auto &q : other.path) {
				const int dx = p.x - q.x, dy = p.y - q.y;
				if (std::abs(dx) < CURVE_GAP && std::abs(dy) < CURVE_GAP) nearest = std::min(nearest, dx * dx + dy * dy);
			}
			if (nearest == CURVE_GAP * CURVE_GAP || nearest <= previous) break;
			previous = nearest;
			path = reverse ? path.first(path.size() - 1) : path.subspan(1);
		}
	}
	return path;
}

/** Two curves may continue through a common edge. Limit this exception to
 * the join so the same two paths still have to clear each other elsewhere. */
bool AtJoin(const RailCurve &a, const RailCurve &b, const CurvePoint &p, Point q)
{
	for (const auto *end : {&a.path.front(), &a.path.back()}) {
		if (std::abs(p.x - end->x) > TILE || std::abs(p.y - end->y) > TILE ||
				std::abs(q.x - end->x) > TILE || std::abs(q.y - end->y) > TILE) continue;
		for (const auto *other : {&b.path.front(), &b.path.back()}) {
			if (end->x == other->x && end->y == other->y) return true;
		}
	}
	return false;
}

/** On the shared approach the two paths coincide. Follow them outwards
 * until they reach full clearance. Reject a return towards the other
 * branch, allowing for the spacing of the centre line samples. */
bool BranchesSeparate(std::span<const int> gaps, bool reverse)
{
	constexpr int limit = CURVE_GAP * CURVE_GAP;
	int largest = 0;
	for (size_t i = 0; i < gaps.size(); ++i) {
		const int gap = gaps[reverse ? gaps.size() - 1 - i : i];
		if (largest == limit && gap < limit) return false;
		if (gap + UNIT * UNIT < largest) return false;
		largest = std::max(largest, gap);
	}
	return largest == limit;
}

/** A tight bend can cut across a longer one before the gap between
 * samples exceeds one map unit. Check the segments between samples. */
bool BranchesCross(const CurvePoint &a, const CurvePoint &b, const CurvePoint &c, const CurvePoint &d)
{
	auto straddles = [](const CurvePoint &p, const CurvePoint &q, const CurvePoint &r, const CurvePoint &s) {
		auto side = [&](const CurvePoint &v) {
			return int64_t{q.x - p.x} * (v.y - p.y) - int64_t{q.y - p.y} * (v.x - p.x);
		};
		const auto first = side(r), last = side(s);
		return (first < 0 && last > 0) || (first > 0 && last < 0);
	};
	return straddles(a, b, c, d) && straddles(c, d, a, b);
}

bool RailCurvesOverlap(const RailCurve &a, const RailCurve &b)
{
	const auto turnout = FindCurvedTurnout(a, b);
	auto first = turnout ? std::span<const CurvePoint>{a.path} : BeyondTurnout(a, b);
	auto second = turnout ? std::span<const CurvePoint>{b.path} : BeyondTurnout(b, a);
	/* Compare both paths from the same edge. Before the later curve
	 * starts, its train follows the straight at one sample per map unit. */
	CurvePath extended;
	const bool shifted = turnout && turnout->lead != turnout->approach;
	if (shifted) {
		const auto delta = TileIndexDiffCByDiagDir(DiagdirBetweenTiles(turnout->approach, turnout->lead));
		const int length = DistanceManhattan(turnout->lead, turnout->approach) * TILE_SIZE;
		const bool extend_a = turnout->Entrance(a) == turnout->approach;
		const auto &later = extend_a ? a : b;
		const bool reverse = later.end == turnout->approach;
		auto p = reverse ? later.path.back() : later.path.front();
		extended.reserve(later.path.size() + length);
		if (reverse) extended = later.path;
		for (int i = 0; i < length; ++i) {
			p.x += delta.x * UNIT;
			p.y += delta.y * UNIT;
			extended.push_back(p);
		}
		if (!reverse) {
			std::ranges::reverse(extended);
			extended.insert(extended.end(), later.path.begin(), later.path.end());
		}
		(extend_a ? first : second) = extended;
	}
	std::vector<int> gap_a, gap_b;
	if (turnout) {
		gap_a.resize(first.size(), CURVE_GAP * CURVE_GAP);
		gap_b.resize(second.size(), CURVE_GAP * CURVE_GAP);
	}
	std::unordered_map<TileIndex, std::vector<size_t>> samples;
	for (size_t i = 0; i < first.size(); ++i) samples[TileXY(first[i].x / TILE, first[i].y / TILE)].push_back(i);
	for (size_t j = 0; j < second.size(); ++j) {
		const auto &p = second[j];
		for (int x = (p.x - CURVE_GAP) / TILE; x <= (p.x + CURVE_GAP) / TILE; ++x) {
			for (int y = (p.y - CURVE_GAP) / TILE; y <= (p.y + CURVE_GAP) / TILE; ++y) {
				const auto it = samples.find(TileXY(x, y));
				if (it == samples.end()) continue;
				for (size_t i : it->second) {
					const auto &q = first[i];
					const int dx = p.x - q.x, dy = p.y - q.y;
					const int gap = dx * dx + dy * dy;
					if (gap >= CURVE_GAP * CURVE_GAP) continue;
					if (!turnout) {
						if (!AtJoin(a, b, p, {q.x, q.y})) return true;
						continue;
					}
					if (shifted && i > 0 && j > 0 && BranchesCross(first[i - 1], q, second[j - 1], p)) return true;
					gap_a[i] = std::min(gap_a[i], gap);
					gap_b[j] = std::min(gap_b[j], gap);
				}
			}
		}
	}
	return turnout && (!BranchesSeparate(gap_a, a.end == turnout->Entrance(a)) || !BranchesSeparate(gap_b, b.end == turnout->Entrance(b)));
}
} // namespace

/** Align the two routes on their entry axis. An offset is valid only
 * within the straight part of the earlier route, including its points. */
std::optional<CurvedTurnout> FindCurvedTurnout(const RailCurve &a, const RailCurve &b)
{
	if (a.IsIncline() || b.IsIncline()) return std::nullopt;
	for (const auto start_a : {a.start, a.end}) {
		for (const auto start_b : {b.start, b.end}) {
			TileIndex lead = start_a, approach = start_b;
			if (start_a != start_b) {
				const auto arm_a = a.TurnoutAt(start_a), arm_b = b.TurnoutAt(start_b);
				if (!arm_a || !arm_b || arm_a->direction != arm_b->direction) continue;
				if (arm_b->Contains(start_a))
					std::swap(lead, approach);
				else if (!arm_a->Contains(start_b))
					continue;
			}

			const size_t distance = DistanceManhattan(lead, approach);
			const size_t offset_a = start_a == lead ? distance : 0;
			const size_t offset_b = start_b == lead ? distance : 0;
			auto step = [](const RailCurve &line, TileIndex start, size_t i) -> const CurveStep & {
				return line.steps[line.start == start ? i : line.steps.size() - 1 - i];
			};
			auto direction = [](const RailCurve &line, TileIndex start, const CurveStep &part) {
				if (line.start == start) return part.entry;
				return ReverseDiagDir(TrackdirToExitdir(TrackEnterdirToTrackdir(part.track, part.entry)));
			};
			for (size_t i = 0; i + offset_a < a.steps.size() && i + offset_b < b.steps.size(); ++i) {
				const auto &left = step(a, start_a, i + offset_a), &right = step(b, start_b, i + offset_b);
				if (left.tile != right.tile || direction(a, start_a, left) != direction(b, start_b, right)) break;
				if (left.track == right.track) continue;
				if (i == 0 && distance == 0) break;
				return CurvedTurnout{lead, approach, left.tile, {left.track, right.track}, i};
			}
		}
	}
	return std::nullopt;
}

TileIndex CurvedTurnout::Entrance(const RailCurve &line) const
{
	return line.start == this->approach || line.end == this->approach ? this->approach : this->lead;
}

size_t CurvedTurnout::Offset(const RailCurve &line) const
{
	return DistanceManhattan(this->Entrance(line), this->approach);
}

bool CurvedTurnout::Contains(const RailCurve &line, const CurveStep &step) const
{
	const auto index = static_cast<size_t>(&step - line.steps.data());
	const auto distance = this->Entrance(line) == line.start ? index : line.steps.size() - 1 - index;
	const auto offset = this->Offset(line);
	return distance >= offset && distance - offset <= this->shared;
}

bool IsSharedCurveTile(TileIndex tile)
{
	const auto routes = GetRailCurveLocations(tile);
	if (routes.size() < 2) return false;
	if (routes.size() > 2) return true;
	return TrackOverlapsTracks(TrackBits{routes[0].step->track}, routes[1].step->track);
}

bool RailTurnout::OnAxis(TileIndex tile) const
{
	return tile == this->approach || DiagdirBetweenTiles(this->approach, tile) == this->direction;
}

bool RailTurnout::Contains(TileIndex tile) const
{
	return this->OnAxis(tile) && (tile == this->fork || DiagdirBetweenTiles(tile, this->fork) == this->direction);
}

bool RailTurnout::HasStraight() const
{
	return IsPlainRailTile(this->fork) && GetTrackBits(this->fork).Test(this->straight) && !GetRailCurve(this->fork, this->straight);
}

/** Search from either end. A specified straight can extend past the fork.
 * The diagonal ends of 45 and 135 degree bends use half tracks. */
std::optional<RailTurnout> RailCurve::TurnoutAt(TileIndex tile, Track straight) const
{
	if (this->IsIncline()) return std::nullopt;
	std::optional<RailTurnout> candidate;
	for (bool reverse : {false, true}) {
		const auto &end = reverse ? this->steps.back() : this->steps.front();
		if (!IsDiagonalTrack(end.track) || (straight != Track::Invalid && straight != end.track)) continue;
		for (size_t i = 1; i < this->steps.size(); ++i) {
			const auto &step = this->steps[reverse ? this->steps.size() - 1 - i : i];
			if (step.track == end.track) continue;
			const RailTurnout turnout{end.tile, step.tile, end.track, step.track, DiagdirBetweenTiles(end.tile, step.tile)};
			if (straight != Track::Invalid) {
				if (turnout.OnAxis(tile)) return turnout;
			} else if (turnout.Contains(tile)) {
				/* On the smallest quarter turn both ends have the same fork. */
				if (tile != turnout.fork || turnout.HasStraight()) return turnout;
				candidate = turnout;
			}
			break;
		}
	}
	return candidate;
}

/** Follow overlapping approaches in both directions. The through
 * track has its independent bit at the last fork, even when the first
 * curve has already left the main line. */
RailTurnout RailTurnout::Span() const
{
	RailTurnout span = *this;
	for (bool forward : {false, true}) {
		auto &edge = forward ? span.fork : span.approach;
		const auto direction = forward ? span.direction : ReverseDiagDir(span.direction);
		TileIndex previous;
		do {
			previous = edge;
			for (const auto &route : GetRailCurveLocations(previous)) {
				const auto arm = route.curve->TurnoutAt(previous, span.straight);
				if (!arm || arm->direction != span.direction || !arm->Contains(previous)) continue;
				const auto end = forward ? arm->fork : arm->approach;
				if (DiagdirBetweenTiles(edge, end) != direction) continue;
				edge = end;
				if (forward) span.bend = arm->bend;
			}
		} while (edge != previous);
	}
	return span;
}

/** A train can follow the axis to a later curve even after the player
 * removes the independent straight. Draw that section up to the entrance. */
std::optional<RailTurnout> GetStraightTurnout(TileIndex tile, bool include_later_branches)
{
	for (const auto &location : GetRailCurveLocations(tile)) {
		const auto turnout = location.curve->TurnoutAt(tile);
		if (!turnout) continue;
		const auto span = turnout->Span();
		if (span.HasStraight()) return span;
		if (!include_later_branches) continue;
		for (auto t = tile; t != span.fork;) {
			t = TileAddByDiagDir(t, span.direction);
			for (const auto &route : GetRailCurveLocations(t)) {
				if (route.step->track == span.straight && (t == route.curve->start || t == route.curve->end)) return span;
			}
		}
	}
	return std::nullopt;
}

Track GetStraightOnCurve(TileIndex tile)
{
	const auto turnout = GetStraightTurnout(tile);
	return turnout ? turnout->straight : Track::Invalid;
}

/** The visible approach can extend to a second curve without a separate
 * through track. Construction and removal still use GetStraightOnCurve. */
Track GetTurnoutSurfaceTrack(TileIndex tile)
{
	const auto turnout = GetStraightTurnout(tile, true);
	return turnout ? turnout->straight : Track::Invalid;
}

/** Apply the same clearance when the player adds a straight track last.
 * A drag towards the points tests the adjacent tile before the fork. */
bool HasRailCurveClearance(TileIndex tile, Track track, TileIndex drag_start, TileIndex drag_end)
{
	if (locations.empty()) return true;
	const TrackSegment segment(tile, track);
	std::set<RailCurveID> checked;
	for (TileArea neighbours(tile, 1, 1); const auto other : neighbours.Expand(1)) {
		for (const auto &location : GetRailCurveLocations(other)) {
			const auto &curve = *location.curve;
			if (!curve.IsIncline() && GetTileZ(tile) != GetTileZ(other)) continue;
			if (!checked.insert(curve.ID()).second) continue;
			if (const auto turnout = curve.TurnoutAt(tile, track)) {
				if (turnout->Contains(tile) || turnout->HasStraight()) continue;
				if (drag_start != INVALID_TILE && TileArea(drag_start, drag_end).Contains(turnout->fork)) continue;
			}
			if (std::ranges::any_of(GetRailCurveLocations(tile), [&](const auto &route) { return route.curve == &curve; }) ||
					segment.Overlaps(curve, curve.path)) return false;
		}
	}
	return true;
}

/** There are two ways round a tile corner. If the nearest one would
 * share an edge with a parallel track, cross the two edges in the other
 * order. Keep the centre line, both tangents and both ends unchanged.
 * On load the previous tile identifies the saved exit unambiguously,
 * even if the neighbouring curve has since been removed. */
static void FitCorners(RailCurve &curve, bool loading)
{
	auto &route = curve.steps;
	size_t skip = 0;
	for (size_t i = 2; i + 2 < route.size(); ++i) {
		auto &prev = route[i - 1], &middle = route[i], &next = route[i + 1];
		if (i == skip || IsDiagonalTrack(middle.track)) continue;
		if (loading) {
			if (!IsPlainRailTile(prev.tile) || GetTrackBits(prev.tile).Test(prev.track)) continue;
		} else if (!GetRailCurve(middle.tile) || !TrackOverlapsTracks(GetTrackBits(middle.tile), middle.track)) {
			continue;
		}
		if (!loading) {
			if (std::ranges::any_of(GetRailCurveLocations(middle.tile), [&](const auto &other) {
					const auto turnout = FindCurvedTurnout(curve, *other.curve);
					return turnout && turnout->Contains(curve, middle);
				})) continue;
		}
		const auto tile = TileAddByDiagDir(prev.tile, next.entry);
		const auto before = ThroughTrack(prev.entry, next.entry);
		const auto corner = ThroughTrack(next.entry, middle.entry);
		const auto after = ThroughTrack(middle.entry, route[i + 2].entry);
		if (before == Track::Invalid || after == Track::Invalid || !IsValidTile(tile)) continue;
		if (!loading) {
			const auto others = GetRailCurveLocations(tile);
			if (!others.empty() && (TrackOverlapsTracks(GetTrackBits(tile), corner) || std::ranges::any_of(others, [&](const auto &other) { return RailCurvesOverlap(curve, *other.curve); }))) continue;
		}
		prev.track = before;
		std::swap(middle.entry, next.entry);
		middle.tile = tile;
		middle.track = corner;
		next.track = after;
		skip = i + 1; // Consecutive swaps would change the same edge twice.
	}
}

/** Check adjacent tiles as well as shared ones. Group the samples by
 * their actual position, independent of the native route round a corner. */
bool FitRailCurveTracks(RailCurve &curve)
{
	std::set<RailCurveID> checked;
	auto samples = std::span<const CurvePoint>{curve.path};
	while (!samples.empty()) {
		const auto &p = samples.front();
		const auto tile = TileXY(p.x / TILE, p.y / TILE);
		size_t count = 1;
		while (count < samples.size() && samples[count].x / TILE == p.x / TILE && samples[count].y / TILE == p.y / TILE) ++count;
		for (TileArea neighbours(tile, 1, 1); const auto other : neighbours.Expand(1)) {
			if (!IsPlainRailTile(other) && !IsLevelCrossingTile(other)) continue;
			const auto routes = GetRailCurveLocations(other);
			if (!curve.IsIncline() && GetTileZ(other) != GetTileZ(curve.start) && (routes.empty() || !routes.front().curve->IsIncline())) continue;
			const TrackBits tracks = IsPlainRailTile(other) ? GetTrackBits(other) : TrackBits{GetCrossingRailTrack(other)};
			for (Track track : tracks) {
				if (!routes.empty() && track != GetStraightOnCurve(other)) continue;
				if (!TrackSegment(other, track).Overlaps(curve, samples.first(count))) continue;
				const auto turnout = curve.TurnoutAt(other, track);
				if (!turnout) return false;
				/* A longer curve can still share this straight at the new fork. */
				if (!turnout->HasStraight()) {
					const auto through = GetStraightTurnout(turnout->fork);
					if (!through || through->direction != turnout->direction || through->straight != track) return false;
				}
			}
			for (const auto &location : routes) {
				const auto &line = *location.curve;
				if (checked.insert(line.ID()).second && RailCurvesOverlap(curve, line)) return false;
			}
		}
		samples = samples.subspan(count);
	}
	if (!checked.empty()) FitCorners(curve, false);
	return true;
}

std::span<const CurveLocation> GetRailCurveLocations(TileIndex tile)
{
	const auto it = locations.find(tile);
	if (it == locations.end()) return {};
	return it->second;
}

const RailCurve *GetRailCurve(TileIndex tile, Track track)
{
	for (const auto &location : GetRailCurveLocations(tile)) {
		if (track == Track::Invalid || location.step->track == track) return location.curve;
	}
	return nullptr;
}

bool IsInclinedRailCurve(TileIndex tile)
{
	const auto *curve = GetRailCurve(tile);
	return curve != nullptr && curve->IsIncline();
}

void InstallRailCurve(RailCurve curve)
{
	BuildMovement(curve);
	BuildWireSupports(curve);
	const auto id = curve.ID();
	const auto &line = _rail_curves.emplace(id, std::move(curve)).first->second;
	for (const auto &step : line.steps) {
		auto &routes = locations[step.tile];
		auto pos = std::ranges::lower_bound(routes, id, {}, [](const CurveLocation &location) { return location.curve->ID(); });
		routes.insert(pos, CurveLocation{&line, &step});
	}
}

/** Derive movement and wire positions from the saved endpoints. Only accept
 * intact routes and leave reservations on the native tiles untouched. */
bool RestoreRailCurve(TileIndex start, TileIndex end, bool side, RailCurveShape shape)
{
	auto curve = MakeRailCurve(start, end, side, shape);
	if (!curve || curve->start != start || !IsPlainRailTile(start) || _rail_curves.contains(curve->ID())) return false;
	FitCorners(*curve, true);
	if (!curve->FitsTerrain()) return false;
	for (const auto &step : curve->steps) {
		const auto t = step.tile;
		if (!IsPlainRailTile(t) || GetTileOwner(t) != GetTileOwner(start)) return false;
		if (!GetTrackBits(t).Test(step.track)) return false;
	}
	InstallRailCurve(std::move(*curve));
	return true;
}

/** A straight at the fork can be part of a second curve loaded later.
 * Check the complete set of routes before interpreting those track bits. */
bool ValidateRailCurveTracks()
{
	for (const auto &[tile, routes] : locations) {
		TrackBits expected;
		for (const auto &route : routes) {
			if (route.curve->IsIncline() != routes.front().curve->IsIncline()) return false;
			expected.Set(route.step->track);
		}
		if (IsSharedCurveTile(tile)) {
			if (HasSignals(tile)) return false;
			for (size_t i = 0; i < routes.size(); ++i) {
				const auto &a = routes[i];
				for (const auto &b : std::span{routes}.first(i)) {
					const auto split = FindCurvedTurnout(*a.curve, *b.curve);
					if (!split) return false;
					if (!split->Contains(*a.curve, *a.step) || !split->Contains(*b.curve, *b.step)) return false;
					if (tile == split->approach && RailCurvesOverlap(*a.curve, *b.curve)) return false;
				}
			}
		}
		const auto straight = GetStraightOnCurve(tile);
		if (straight != Track::Invalid) {
			if (HasSignals(tile) || (routes.size() > 1 && !IsSharedCurveTile(tile))) return false;
			expected.Set(straight);
		}
		if (GetTrackBits(tile) != expected) return false;
	}
	return true;
}

void ForgetRailCurve(const RailCurve &curve)
{
	for (const auto &step : curve.steps) {
		const auto it = locations.find(step.tile);
		auto &routes = it->second;
		std::erase_if(routes, [&](const CurveLocation &route) { return route.curve == &curve; });
		if (routes.empty()) locations.erase(it);
	}
	_rail_curves.erase(curve.ID());
}

void ClearRailCurves()
{
	locations.clear();
	_rail_curves.clear();
}

/** The native track selects the exit at a fork, including in older saves.
 * Use the stored index to distinguish routes on the same piece of track. */
const CurveLocation *GetTrainCurveLocation(const Train &train)
{
	const auto routes = GetRailCurveLocations(train.tile);
	if (routes.empty()) return nullptr;
	if (train.turnout_branch == routes.size() && GetStraightTurnout(train.tile, true)) return nullptr;
	if (train.turnout_branch < routes.size() && train.track.Test(routes[train.turnout_branch].step->track)) return &routes[train.turnout_branch];
	for (const auto &location : routes) {
		if (train.track.Test(location.step->track)) return &location;
	}
	return nullptr;
}

/** Use the absolute sub-tile position so a reversal or reload gives the same point. */
const CurvePoint *CurveLocation::MovementPoint(uint x, uint y) const
{
	x &= TILE_UNIT_MASK;
	y &= TILE_UNIT_MASK;
	const DiagDirectionIndexArray<uint> offset{TILE_UNIT_MASK - x, y, x, TILE_UNIT_MASK - y};
	const uint pos = offset[this->step->entry];
	if (!IsDiagonalTrack(this->step->track) && pos >= TILE_SIZE / 2) return nullptr;
	return &this->curve->movement[this->step->first + pos];
}

const CurvePoint *CurveTrainPoint(const Train &train)
{
	const auto *location = GetTrainCurveLocation(train);
	return location ? location->MovementPoint(train.x_pos, train.y_pos) : nullptr;
}

/** Return an adjustment in viewport units for a camera or a vehicle sprite. */
Point RailVehicleOffset(const Vehicle &vehicle, bool align_sprite)
{
	if (vehicle.type != VehicleType::Train) return {};
	const auto &train = *Train::From(&vehicle);
	if (IsRailRampHead(train.tile)) {
		/* Physics uses whole pixels. Project the grade before rounding so
		 * the camera and every wagon follow the same line at maximum zoom. */
		const RailRamp ramp(train.tile, GetOtherBridgeEnd(train.tile));
		const int z = ramp.VehicleZ(train.x_pos, train.y_pos, ZOOM_BASE);
		return {0, train.z_pos * static_cast<int>(ZOOM_BASE) - z};
	}
	if (locations.empty()) return {};
	const auto *p = CurveTrainPoint(train);
	if (p == nullptr) return {};
	/* Project before rounding. Rounding world X and Y independently can
	 * move a sprite sideways by several pixels at maximum zoom. */
	const auto delta = RemapCoords(p->x - vehicle.x_pos * UNIT, p->y - vehicle.y_pos * UNIT, p->z - vehicle.z_pos * UNIT);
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
