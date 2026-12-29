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
#include "pathfinder/yapf/yapf_cache.h"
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

/** Follow the crossed tile edges in order. A diagonal sample can cross
 * two edges at a corner. Insert the intervening half track in that case. */
TileIndex Trace(SurfaceLine &line, SurfacePlan &plan)
{
	auto &path = line.path;
	auto &route = line.steps;
	for (size_t i = 0; i < path.size(); ++i) {
		const TileIndex tile = path[i].Tile();
		if (!route.empty()) {
			const auto last = route.back().tile;
			if (last == tile) continue;
			if (DiagdirBetweenTiles(last, tile) == DiagDirection::Invalid) {
				const auto n = path[i].Normal();
				const auto middle = std::abs(n.y) >= std::abs(n.x) ? TileXY(TileX(tile), TileY(last)) : TileXY(TileX(last), TileY(tile));
				route.push_back({middle, i});
			}
		}
		route.push_back({tile, i});
	}
	if (route.size() < 2) return route.front().tile;
	const auto first = EndDirection(path.front().angle + 512, DiagdirBetweenTiles(route[0].tile, route[1].tile));
	const auto last = EndDirection(path.back().angle, DiagdirBetweenTiles(route.back().tile, route[route.size() - 2].tile));
	auto enter = ReverseDiagDir(first);
	for (size_t i = 0; i < route.size(); ++i) {
		auto &step = route[i];
		const auto exit = i + 1 == route.size() ? last : DiagdirBetweenTiles(step.tile, route[i + 1].tile);
		if (exit == ReverseDiagDir(enter)) return step.tile;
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
	for (auto &step : route) step.sample += path.size() - original;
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

void Index(std::span<const uint32_t> ids, size_t legs, SurfacePlan plan)
{
	for (size_t i = 0; i < plan.lines.size(); ++i) {
		auto &line = plan.lines[i];
		if (line.path.empty()) continue;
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

const AlignmentPath *SurfacePath(uint32_t piece)
{
	const auto it = roots.find(piece);
	return it == roots.end() ? nullptr : &lines.at(it->second).path;
}

/** Use the train's native track to select its lane. Restrict the projection
 * to nearby samples so that a hairpin cannot move a coach to the other arm. */
const AlignmentPoint *SurfaceTrainPoint(const Train &train)
{
	if (steps.empty()) return nullptr;
	const auto [first, last] = steps.equal_range(train.tile);
	for (auto it = first; it != last; ++it) {
		const auto &[root, index] = it->second;
		const auto &line = lines.at(root);
		const auto &step = line.steps[index];
		if (!train.track.Test(step.track)) continue;
		const size_t from = step.sample > 16 ? step.sample - 16 : 0;
		const size_t to = std::min(line.path.size(), step.sample + 40);
		const AlignmentPoint *nearest = nullptr;
		int64_t best = INT64_MAX;
		for (size_t i = from; i < to; ++i) {
			const auto &p = line.path[i];
			const int64_t dx = p.x - train.x_pos * UNIT, dy = p.y - train.y_pos * UNIT;
			if (dx * dx + dy * dy >= best) continue;
			best = dx * dx + dy * dy;
			nearest = &p;
		}
		return nearest;
	}
	return nullptr;
}

void PlanSurfaceRail(DesignPlan &plan, size_t legs, const RailProject *previous)
{
	plan.conflict = BuildPlan(plan.surface, plan.geometry, plan.ids, legs);
	if (plan.conflict != INVALID_TILE) return;
	if (previous != nullptr && (previous->installed.size() != plan.retained.size() || plan.ids.size() != plan.retained.size())) {
		for (auto id : previous->installed) {
			auto it = lines.find(id);
			if (it == lines.end()) continue;
			for (const auto &step : it->second.steps) {
				const auto tile = step.tile;
				if (!IsPlainRailTile(tile) || !IsTileOwner(tile, previous->owner) || HasSignals(tile) || GetRailReservationTrackBits(tile).Any() || EnsureNoVehicleOnGround(tile).Failed()) {
					plan.conflict = tile;
					return;
				}
			}
		}
	}
	for (const auto &[tile, bits] : plan.surface.tracks) {
		if (previous && ReplacesSurfaceRail(tile, previous->installed)) continue;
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
	auto &count = Company::Get(project.owner)->infrastructure.rail[RAILTYPE_RAIL];
	for (const auto &[tile, bits] : changed) {
		if (!plan.tracks.contains(tile)) DoClearSquare(tile);
		count -= bits.Count();
	}
	for (const auto &[tile, bits] : plan.tracks) {
		MakeRailNormal(tile, project.owner, bits, RAILTYPE_RAIL);
		count += bits.Count();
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
		if (!IsPlainRailTile(tile) || !IsTileOwner(tile, owner) || GetRailType(tile) != RAILTYPE_RAIL || HasSignals(tile)) return;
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
