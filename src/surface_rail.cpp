/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file surface_rail.cpp Connect the two ends of a level design to the tile railway. */

#include "stdafx.h"
#include "surface_rail.h"
#include "rail_design.h"
#include "company_base.h"
#include "company_gui.h"
#include "corridor.h"
#include "landscape.h"
#include "viewport_func.h"
#include "pathfinder/yapf/yapf_cache.h"
#include "rail.h"
#include "rail_map.h"
#include "train.h"
#include "vehicle_func.h"
#include "safeguards.h"

namespace {
/* The map stores ordinary rail tiles, including their reservations. These derived
 * indices only identify the owning design and its smooth centre line. */
std::map<uint32_t, SurfaceLine> lines;
std::unordered_map<uint32_t, uint32_t> roots;
std::unordered_multimap<TileIndex, std::pair<uint32_t, size_t>> steps;

constexpr int UNIT = AlignmentPoint::UNIT;
constexpr int TILE = AlignmentPoint::TILE;

DiagDirection EndDirection(int angle, DiagDirection adjacent)
{
	const int heading = (angle / 128) & 7;
	auto axis = static_cast<DiagDirection>((2 - heading / 2) & 3);
	if ((heading & 1) && DiagDirToAxis(axis) == DiagDirToAxis(adjacent)) axis = static_cast<DiagDirection>((to_underlying(axis) + 3) & 3);
	return axis;
}

/** Blend the end of the curve into the middle of the connecting edge. An arc can
 * end between tile centres, particularly after a 45 degree turn. */
void JoinEdge(AlignmentPath &path, DiagDirection out, bool start, int blend)
{
	const auto end = start ? path.front() : path.back();
	const auto tile = end.Tile();
	const auto delta = TileIndexDiffCByDiagDir(out);
	const int x = TileX(tile) * TILE + (1 + delta.x) * TILE / 2;
	const int y = TileY(tile) * TILE + (1 + delta.y) * TILE / 2;
	const Point n = end.Normal();
	const int sign = start ? -1 : 1;
	const int length = std::max(0, RoundDivSU(sign * ((x - end.x) * n.y - (y - end.y) * n.x), UNIT * UNIT));
	const int dx = x - end.x - sign * length * n.y;
	const int dy = y - end.y + sign * length * n.x;
	for (int i = 0; i < blend; ++i) {
		auto &p = start ? path[i] : path[path.size() - 1 - i];
		const int weight = (blend - i) * (blend - i) * (blend + 2 * i);
		p.x += RoundDivSU(dx * weight, blend * blend * blend);
		p.y += RoundDivSU(dy * weight, blend * blend * blend);
	}
	AlignmentPath lead;
	for (int i = 0; i < length; ++i) {
		auto p = end;
		p.x = x - sign * i * n.y;
		p.y = y + sign * i * n.x;
		lead.push_back(p);
	}
	if (start)
		path.insert(path.begin(), lead.begin(), lead.end());
	else
		path.insert(path.end(), lead.rbegin(), lead.rend());
}

/** A native train advances by one unit on each moving axis per step. Measure
 * the smooth path in the same units. This also covers a corner crossed by
 * just one sample. Spread the difference in length over the complete run. */
void BuildMovement(SurfaceLine &line)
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

/** Follow the crossed tile edges in order. A diagonal sample can cross
 * two edges at a corner. Insert the intervening half track in that case. */
TileIndex Trace(SurfaceLine &line, SurfacePlan &plan)
{
	auto &path = line.path;
	auto &route = line.steps;
	for (const auto &point : path) {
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
	if (route.size() < 2) return route.front().tile;
	const auto first = EndDirection(path.front().angle + 512, DiagdirBetweenTiles(route[0].tile, route[1].tile));
	const auto last = EndDirection(path.back().angle, DiagdirBetweenTiles(route.back().tile, route[route.size() - 2].tile));
	auto enter = ReverseDiagDir(first);
	for (size_t i = 0; i < route.size(); ++i) {
		auto &step = route[i];
		const auto exit = i + 1 == route.size() ? last : DiagdirBetweenTiles(step.tile, route[i + 1].tile);
		if (exit == ReverseDiagDir(enter)) return step.tile;
		step.entry = enter;
		step.track = TrackBitsToTrack(DiagdirReachesTracks(enter) & DiagdirReachesTracks(ReverseDiagDir(exit)));
		auto &bits = plan.tracks[step.tile];
		if (bits.Test(step.track) || TracksOverlap(bits | step.track)) return step.tile;
		bits.Set(step.track);
		enter = exit;
	}
	const size_t original = path.size();
	/* Spread the lateral correction over up to four tiles. On a short
	 * 45 degree turn the whole arc shares it, with zero slope at each end. */
	const int blend = std::min<size_t>(4 * TILE_SIZE, original - 1);
	JoinEdge(path, first, true, blend);
	JoinEdge(path, last, false, blend);
	return INVALID_TILE;
}

TileIndex BuildPlan(SurfacePlan &plan, const AlignmentMap &geometry, std::span<const uint32_t> ids, size_t legs)
{
	for (size_t i = 0; i < ids.size(); i += legs) {
		auto &line = plan.lines.emplace_back();
		for (auto id : ids.subspan(i, legs)) {
			const auto &piece = *geometry.Get(id);
			const auto &path = piece.Active();
			if (piece.paths.size() != 1 || piece.low != piece.high || std::ranges::any_of(piece.heights, [&](const auto &entry) {
					return GetTileSlope(entry.first) != SLOPE_FLAT || GetTileZ(entry.first) * Z16_LEVEL != piece.low;
				})) {
				line.path.clear();
				break;
			}
			/* Adjacent legs share the tangent point. */
			line.path.insert(line.path.end(), line.path.empty() ? path.begin() : std::next(path.begin()), path.end());
		}
		if (line.path.empty()) continue;
		auto conflict = Trace(line, plan);
		if (conflict != INVALID_TILE) return conflict;
		for (const auto &step : line.steps) {
			if (!IsValidTile(step.tile) || GetTileSlope(step.tile) != SLOPE_FLAT || GetTileZ(step.tile) * Z16_LEVEL != line.path.front().z16) return step.tile;
		}
	}
	return INVALID_TILE;
}

/** Keep the straight contact wire within one movement unit of the track centre. */
bool WireFits(const AlignmentPath &path, size_t first, size_t last)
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
void BuildWireSupports(SurfaceLine &line)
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

void Index(std::span<const uint32_t> ids, size_t legs, SurfacePlan plan)
{
	for (size_t i = 0; i < plan.lines.size(); ++i) {
		auto &line = plan.lines[i];
		if (line.path.empty()) continue;
		BuildMovement(line);
		BuildWireSupports(line);
		const auto root = ids[i * legs];
		for (size_t j = 0; j < legs; ++j) roots.emplace(ids[i * legs + j], root);
		for (size_t j = 0; j < line.steps.size(); ++j) steps.emplace(line.steps[j].tile, std::pair{root, j});
		lines.emplace(root, std::move(line));
	}
}
} // namespace

bool IsSurfaceRail(TileIndex tile)
{
	return steps.contains(tile);
}

bool ReplacesSurfaceRail(TileIndex tile, std::span<const uint32_t> ids)
{
	const auto [first, last] = steps.equal_range(tile);
	if (first == last) return false;
	for (auto it = first; it != last; ++it) {
		if (std::ranges::find(ids, it->second.first) == ids.end()) return false;
	}
	return true;
}

const SurfaceLine *GetSurfaceLine(uint32_t piece)
{
	const auto it = roots.find(piece);
	return it == roots.end() ? nullptr : &lines.at(it->second);
}

/** Use the absolute sub-tile position so a reversal or a reload gives
 * exactly the same point. A half track has eight steps on either axis. */
const AlignmentPoint *SurfaceTrainPoint(const Train &train)
{
	if (steps.empty()) return nullptr;
	const auto [first, last] = steps.equal_range(train.tile);
	for (auto it = first; it != last; ++it) {
		const auto &[root, index] = it->second;
		const auto &line = lines.at(root);
		const auto &step = line.steps[index];
		if (!train.track.Test(step.track)) continue;
		const uint x = train.x_pos & TILE_UNIT_MASK, y = train.y_pos & TILE_UNIT_MASK;
		const DiagDirectionIndexArray<uint> offset{TILE_UNIT_MASK - x, y, x, TILE_UNIT_MASK - y};
		const uint pos = offset[step.entry];
		if (!IsDiagonalTrack(step.track) && pos >= TILE_SIZE / 2) continue;
		return &line.movement[step.first + pos];
	}
	return nullptr;
}

/** Return an adjustment in viewport units for a camera or a vehicle sprite. */
Point SurfaceVehicleOffset(const Vehicle &vehicle, bool align_sprite)
{
	if (vehicle.type != VehicleType::Train || steps.empty()) return {};
	const auto *p = SurfaceTrainPoint(*Train::From(&vehicle));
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

void PlanSurfaceRail(DesignPlan &plan, size_t legs, const RailProject *previous)
{
	plan.conflict = BuildPlan(plan.surface, plan.geometry, plan.ids, legs);
	if (plan.conflict != INVALID_TILE) return;
	if (previous != nullptr && (previous->installed.size() != plan.retained.size() || plan.ids.size() != plan.retained.size())) {
		RailTypes old_types{};
		for (auto id : previous->installed) {
			auto it = lines.find(id);
			if (it == lines.end()) continue;
			for (const auto &step : it->second.steps) {
				const auto tile = step.tile;
				if (!IsPlainRailTile(tile) || !IsTileOwner(tile, previous->owner) || HasSignals(tile) || GetRailReservationTrackBits(tile).Any() || EnsureNoVehicleOnGround(tile).Failed()) {
					plan.conflict = tile;
					return;
				}
				old_types.Set(GetRailType(tile));
			}
		}
		plan.surface.electrified = old_types == RAILTYPE_ELECTRIC;
	}
	for (const auto &[tile, bits] : plan.surface.tracks) {
		if (previous && ReplacesSurfaceRail(tile, previous->installed)) continue;
		if (plan.surface.electrified) {
			const Money cost = RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC) * bits.Count();
			plan.cost += cost;
			plan.total += cost;
		}
		const int z = GetTileZ(tile) * Z16_LEVEL;
		/* For sampled tiles AlignmentMap::Plan has already checked other
		 * alignments, including the chain being replaced. */
		const bool corner = plan.geometry.At(tile).empty();
		if (!IsTileType(tile, TileType::Clear) || CorridorOccupied(tile, z, z) || (corner && _alignments.Obstructs(tile, z)) || EnsureNoVehicleOnGround(tile).Failed()) {
			plan.conflict = tile;
			return;
		}
	}
}

void ClearSurfaceRail()
{
	lines.clear();
	roots.clear();
	steps.clear();
}

void ForgetSurfaceRail(std::span<const uint32_t> ids)
{
	for (auto id : ids) {
		auto it = lines.find(id);
		if (it != lines.end()) {
			for (const auto &step : it->second.steps) {
				auto [current, end] = steps.equal_range(step.tile);
				while (current != end) {
					if (current->second.first == id)
						current = steps.erase(current);
					else
						++current;
				}
			}
			lines.erase(it);
		}
		roots.erase(id);
	}
}

/** Change only tiles validated in the quote. The design command accounts
 * for the cost. The normal track and signal caches see each changed edge. */
void InstallSurfaceRail(const RailProject &project, SurfacePlan plan, std::span<const uint32_t> old)
{
	if (std::ranges::equal(old, project.installed) && std::ranges::any_of(old, [](uint32_t id) { return lines.contains(id); })) return;
	std::map<TileIndex, TrackBits> changed;
	for (auto id : old) {
		auto it = lines.find(id);
		if (it == lines.end()) continue;
		for (const auto &step : it->second.steps) changed[step.tile].Set(step.track);
	}
	ForgetSurfaceRail(old);
	auto &counts = Company::Get(project.owner)->infrastructure.rail;
	for (const auto &[tile, bits] : changed) {
		counts[GetRailType(tile)] -= bits.Count();
		if (!plan.tracks.contains(tile)) DoClearSquare(tile);
	}
	for (const auto &[tile, bits] : plan.tracks) {
		const RailType type = changed.contains(tile) ? GetRailType(tile) : (plan.electrified ? RAILTYPE_ELECTRIC : RAILTYPE_RAIL);
		MakeRailNormal(tile, project.owner, bits, type);
		counts[type] += bits.Count();
		changed[tile] |= bits;
	}
	Index(project.installed, project.layout.legs.size(), std::move(plan));
	for (const auto &[tile, bits] : changed) {
		for (auto track : bits) {
			AddTrackToSignalBuffer(tile, track, project.owner);
			YapfNotifyTrackLayoutChange(tile, track);
		}
	}
	if (!changed.empty()) DirtyCompanyInfrastructureWindows(project.owner);
}

/** Restore the index without resetting reservations. Only a saved design can
 * supply missing rails from an older game. Check the entire route first. */
static void RestoreLine(std::span<const uint32_t> ids, size_t legs, CompanyID owner, bool migrate)
{
	SurfacePlan plan;
	if (BuildPlan(plan, _alignments, ids, legs) != INVALID_TILE) return;
	for (const auto &[tile, bits] : plan.tracks) {
		if (migrate && IsTileType(tile, TileType::Clear)) {
			const auto z = GetTileZ(tile) * Z16_LEVEL;
			if (CorridorOccupied(tile, z, z)) return;
			continue;
		}
		if (!IsPlainRailTile(tile) || !IsTileOwner(tile, owner) || HasSignals(tile)) return;
		if (GetRailType(tile) != RAILTYPE_RAIL && GetRailType(tile) != RAILTYPE_ELECTRIC) return;
		/* Two concentric lanes can use opposite corners on the same tile.
		 * After Discard each lane has its own chain of geometry IDs. */
		const auto existing = GetTrackBits(tile);
		if (migrate) {
			if (existing != bits || IsSurfaceRail(tile)) return;
		} else if (TracksOverlap(existing) || (existing & bits) != bits) {
			return;
		}
	}
	for (const auto &[tile, bits] : plan.tracks) {
		if (IsTileType(tile, TileType::Clear)) MakeRailNormal(tile, owner, bits, RAILTYPE_RAIL);
	}
	Index(ids, legs, std::move(plan));
}

void RestoreSurfaceRails()
{
	std::set<uint32_t> installed;
	for (const auto &[id, project] : _rail_projects) {
		if (project.installed.empty()) continue;
		installed.insert(project.installed.begin(), project.installed.end());
		RestoreLine(project.installed, project.layout.legs.size(), project.owner, true);
	}
	/* Discard releases the project record but keeps the track. Recover its
	 * ordered chain only if the existing rail tiles match the geometry. */
	std::map<uint32_t, std::vector<uint32_t>> chains;
	std::map<uint32_t, uint32_t> first;
	for (const auto &[id, piece] : _alignments.Pieces()) {
		const auto &s = piece.spec;
		if (installed.contains(id) || s.block || s.platform || s.way != AlignmentWay::Rail) continue;
		if (s.previous && !first.contains(s.previous)) continue;
		const auto root = s.previous ? first.at(s.previous) : id;
		if (s.previous && chains[root].back() != s.previous) continue;
		first[id] = root;
		chains[root].push_back(id);
	}
	for (const auto &[root, ids] : chains) RestoreLine(ids, ids.size(), _alignments.Get(root)->owner, false);
}
