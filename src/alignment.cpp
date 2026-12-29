/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file alignment.cpp Deterministic horizontal geometry, height profiles and rail movement. */

#include "stdafx.h"
#include "corridor.h"
#include "urban_rail.h"
#include "alignment.h"
#include "rail_design.h"
#include "command_func.h"
#include "company_base.h"
#include "company_func.h"
#include "gfx_func.h"
#include "rail.h"
#include "pathfinder/yapf/yapf_cache.h"
#include "settings_type.h"
#include "train.h"
#include "tunnelbridge_map.h"
#include "vehicle_func.h"
#include "viewport_func.h"
#include "window_func.h"

#include "table/strings.h"

#include "safeguards.h"

AlignmentMap _alignments;

uint16_t CurveSpeed(uint radius)
{
	static constexpr std::pair<uint, uint> limits[] = {{2, 60}, {3, 80}, {4, 100}, {6, 140}, {8, 180}, {12, 240}, {16, 300}, {24, 400}, {32, 500}};
	if (radius < 2) return UINT16_MAX;
	for (size_t i = 1; i < std::size(limits); ++i) {
		const auto [r0, v0] = limits[i - 1];
		const auto [r1, v1] = limits[i];
		if (radius <= r1) return v0 + (radius - r0) * (v1 - v0) / (r1 - r0);
	}
	return limits[std::size(limits) - 1].second;
}

uint8_t AlignmentRouteCount(AlignmentShape shape)
{
	if (shape == AlignmentShape::ThreeWay) return 3;
	if (shape >= AlignmentShape::Classic) return 2;
	return 1;
}

namespace {
constexpr int UNIT = AlignmentPoint::UNIT;
constexpr int TILE = AlignmentPoint::TILE;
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

/** Sample at one movement step per point. Preserve exact endpoints even on diagonal continuations. */
void Straight(AlignmentPath &path, int length, uint16_t limit = UINT16_MAX)
{
	if (length <= 0) return;
	const auto p = path.back();
	const int steps = (length + UNIT / 2) / UNIT;
	for (int i = 1; i <= steps; ++i) {
		const int distance = static_cast<int>(static_cast<int64_t>(length) * i / steps);
		path.push_back({p.x + Scale(distance, Sin(p.angle + 256)), p.y + Scale(distance, Sin(p.angle)), p.z16, p.angle, 0, limit});
	}
}

std::pair<int, int> ArcCentre(const AlignmentPoint &start, int r)
{
	return {start.x - Scale(r, Sin(start.angle)), start.y + Scale(r, Sin(start.angle + 256))};
}

void Arc(AlignmentPath &path, int radius, int eighths)
{
	const auto p = path.back();
	const int r = radius * TILE * (eighths < 0 ? -1 : 1);
	/* pi / 4 approximated by 355 / 452. */
	const int steps = (radius * static_cast<int>(TILE_SIZE) * std::abs(eighths) * 355 + 226) / 452;
	const auto limit = CurveSpeed(radius);
	path.back().limit = std::min(path.back().limit, limit);
	/* Round the two radius vectors separately so adjacent arcs share the exact tangent point. */
	const auto [cx, cy] = ArcCentre(p, r);
	for (int i = 1; i <= steps; ++i) {
		const int a = p.angle * 4096 + static_cast<int>(static_cast<int64_t>(eighths) * 128 * 4096 * i / steps);
		const int x = cx + Scale(r, FineSin(a));
		const int y = cy - Scale(r, FineSin(a + 256 * 4096));
		path.push_back({x, y, p.z16, ((a + 2048) >> 12) & 1023, 0, limit});
	}
}

void Offset(AlignmentPath &path, int radius, int side)
{
	Arc(path, radius, side);
	Arc(path, radius, -side);
}

/** A passing route leaves and rejoins the same reserved block. Each leg ends parallel to the stem. */
bool Junction(AlignmentPath &path, const AlignmentSpec &spec, int span, uint route)
{
	const auto shape = spec.shape;
	const int lead = 2 * TILE;
	int side = spec.left ? -1 : 1;
	int radius = spec.radius;
	if (shape == AlignmentShape::Left) side = -1;
	if (shape == AlignmentShape::Right) side = 1;
	if (shape == AlignmentShape::ThreeWay && route == 2) side = -side;
	if (shape == AlignmentShape::Symmetric && route == 0) side = -side;
	if ((shape == AlignmentShape::Inner && route == 0) || (shape == AlignmentShape::Outer && route == 1)) ++radius;
	if (radius > 32) return false;
	const bool curved = shape == AlignmentShape::Symmetric || shape == AlignmentShape::Inner || shape == AlignmentShape::Outer;
	if (route == 0 && !curved) {
		Straight(path, span);
		return true;
	}
	Straight(path, lead);
	if (shape == AlignmentShape::Classic) {
		const int run = Scale(TILE * 2, Sin(128));
		if (span < 2 * (lead + run)) return false;
		path.back().angle += side * 128;
		Straight(path, TILE * 2);
		path.back().angle -= side * 128;
		Straight(path, span - 2 * (lead + run));
		path.back().angle -= side * 128;
		Straight(path, TILE * 2);
		path.back().angle += side * 128;
	} else {
		const bool slip = shape == AlignmentShape::Slip;
		const int run = 2 * Scale(radius * TILE, Sin(128));
		const int shift = 2 * radius * TILE - run;
		const int middle = span - 2 * lead - 2 * run - (slip ? run + shift : 0);
		if (middle < TILE) return false;
		Offset(path, radius, side);
		if (slip) {
			/* Cross the through line on the diagonal, with tangent arcs at both ends. */
			Straight(path, middle / 2);
			Arc(path, radius, -side);
			const int diagonal = static_cast<int>((static_cast<int64_t>(shift) * ONE + Sin(128) - 1) / Sin(128));
			Straight(path, diagonal);
			Arc(path, radius, side);
			Straight(path, middle - middle / 2);
			side = -side;
		} else {
			Straight(path, middle);
		}
		Offset(path, radius, -side);
	}
	Straight(path, lead);
	return true;
}

void Profile(AlignmentPath &path, int grade, bool paired)
{
	const int last = static_cast<int>(path.size()) - 1;
	for (int i = 0; i <= last; ++i) {
		auto &p = path[i];
		if (grade != 0) {
			const int distance = paired ? std::min(i, last - i) : i;
			p.z16 += (distance + std::abs(grade) / 2) / grade;
			p.grade = paired && i * 2 >= last ? -grade : grade;
		}
		p.forward = p.backward = p.limit;
	}
	/* Bound the approach speed from either end. Every car keeps the local limit until it clears the curve. */
	for (int i = 1; i <= last; ++i) {
		path[i].backward = std::min<int>(path[i].limit, path[i - 1].backward + 2);
		path[last - i].forward = std::min<int>(path[last - i].limit, path[last - i + 1].forward + 2);
	}
}

bool Generate(TrackAlignment &piece, AlignmentPoint start, int span)
{
	const auto &s = piece.spec;
	const int side = s.left ? -1 : 1;
	piece.paths.clear();
	for (uint route = 0; route < AlignmentRouteCount(s.shape); ++route) {
		auto &path = piece.paths.emplace_back(1, start);
		switch (s.shape) {
			case AlignmentShape::Line:
				Straight(path, span);
				break;
			case AlignmentShape::Arc45:
			case AlignmentShape::Arc90:
			case AlignmentShape::Arc135:
			case AlignmentShape::Arc180:
				Arc(path, s.radius, side * to_underlying(s.shape));
				break;
			case AlignmentShape::S:
				Offset(path, s.radius, side);
				break;
			case AlignmentShape::Crossing:
				Straight(path, span);
				break;
			default:
				if (!Junction(path, s, span, route)) return false;
				break;
		}
		if (s.rise16 != 0) {
			const int length = static_cast<int>(path.size()) - 1;
			if (std::abs(s.rise16) > length) return false;
			const int grade = std::max(1, length / std::abs(s.rise16)) * (s.rise16 < 0 ? -1 : 1);
			for (int i = 0; i <= length; i++) {
				path[i].z16 += (i * s.rise16 + (s.rise16 < 0 ? -length / 2 : length / 2)) / length;
				path[i].grade = grade;
			}
		}
		Profile(path, s.grade, s.block != 0);
	}
	if (s.shape == AlignmentShape::Crossing) {
		auto centre = piece.Active()[span / UNIT / 2];
		centre.angle = (centre.angle + 256) & 1023;
		centre.x -= Scale(span / 2, Sin(centre.angle + 256));
		centre.y -= Scale(span / 2, Sin(centre.angle));
		centre.z16 = start.z16;
		auto &other = piece.paths.emplace_back(1, centre);
		Straight(other, span);
		Profile(other, s.grade, false);
	}
	return true;
}
} // namespace

/** Unit vector perpendicular to the track, in the same fixed-point units as x and y. */
Point AlignmentPoint::Normal() const
{
	return {-Scale(UNIT, Sin(this->angle)), Scale(UNIT, Sin(this->angle + 256))};
}

uint32_t TrackAlignment::Samples() const
{
	uint32_t n = 0;
	for (const auto &path : this->paths) n += static_cast<uint32_t>(path.size());
	return n;
}

const TrackAlignment *AlignmentMap::Get(uint32_t id) const
{
	const auto it = this->pieces.find(id);
	return it == this->pieces.end() ? nullptr : &it->second;
}

const TrackAlignment *AlignmentMap::Block(uint32_t id) const
{
	const auto it = this->by_block.find(id);
	return it == this->by_block.end() ? nullptr : this->Get(it->second);
}

std::span<const uint32_t> AlignmentMap::At(TileIndex tile) const
{
	auto it = this->by_tile.find(tile);
	if (it == this->by_tile.end()) return {};
	return it->second;
}

bool AlignmentMap::Obstructs(TileIndex tile, int z16) const
{
	for (auto id : this->At(tile)) {
		const auto [low, high] = this->pieces.at(id).heights.at(tile);
		if (low < z16 + Z16_LEVEL && high > z16 - Z16_LEVEL) return true;
	}
	return false;
}

static CommandCost CheckBlockAccess(const UndergroundSection &block)
{
	if (HasTunnelBridgeReservation(block.Entry()) || HasTunnelBridgeReservation(block.Exit())) return CommandCost(STR_ALIGNMENT_LOCKED);
	return TunnelBridgeIsFree(block.Entry(), block.Exit());
}

static bool ValidGrade(int n)
{
	return n == 0 || (std::abs(n) <= 16 && std::has_single_bit(static_cast<unsigned>(std::abs(n))));
}

/** Adjacent concentric tracks can occupy different corners of the same tile. */
bool TrackAlignment::IsConcentricWith(const TrackAlignment &other) const
{
	auto is_arc = [](AlignmentShape shape) { return shape >= AlignmentShape::Arc45 && shape <= AlignmentShape::Arc180; };
	if (!is_arc(this->spec.shape) || !is_arc(other.spec.shape) || this->spec.radius == other.spec.radius) return false;
	auto centre = [](const TrackAlignment &piece) {
		const int r = piece.spec.radius * TILE * (piece.spec.left ? -1 : 1);
		return ArcCentre(piece.Active().front(), r);
	};
	return centre(*this) == centre(other);
}

/** Generate the same path for a preview, a command and a restored game. */
CommandCost AlignmentMap::Plan(TrackAlignment &piece, bool loading, const AlignmentMap *world, std::span<const uint32_t> replace, TileIndex *collision) const
{
	const auto &s = piece.spec;
	if (piece.id < this->next_id || piece.id == UINT32_MAX || this->pieces.size() >= MAX_PIECES) return CommandCost(STR_UNDERGROUND_LIMIT);
	if (!IsValidTile(s.tile) || !Company::IsValidID(piece.owner) || s.heading >= 8) return CMD_ERROR;
	if (s.shape > AlignmentShape::Slip || s.way > AlignmentWay::Tram || s.route >= AlignmentRouteCount(s.shape)) return CMD_ERROR;
	if (s.radius < 2 || s.radius > 32 || s.length < 1 || s.length > 512 || !ValidGrade(s.grade)) return CMD_ERROR;
	const int upper = _settings_game.construction.map_height_limit * Z16_LEVEL;
	if (s.z16 < UNDERGROUND_MIN_Z || s.z16 > upper) return CommandCost(STR_ALIGNMENT_BOUNDS);
	if (s.rise16 != 0 && (s.grade != 0 || s.platform || s.block != 0 || s.shape == AlignmentShape::Crossing)) return CMD_ERROR;
	if (s.platform && (s.grade != 0 || s.shape >= AlignmentShape::Crossing || s.way != AlignmentWay::Rail)) return CommandCost(STR_ALIGNMENT_PLATFORM_ERROR);
	if (!loading && s.way == AlignmentWay::Rail && !HasRailTypeAvail(piece.owner, RAILTYPE_RAIL)) return CommandCost(STR_ERROR_INCOMPATIBLE_RAIL_TYPES);

	AlignmentPoint start{static_cast<int>(TileX(s.tile)) * TILE + TILE / 2, static_cast<int>(TileY(s.tile)) * TILE + TILE / 2, s.z16, s.heading * 128};
	int span = s.length * TILE;
	if (s.previous != 0) {
		const auto *parent = this->Get(s.previous);
		if (parent == nullptr || parent->owner != piece.owner || parent->spec.way != s.way || parent->spec.block != 0) return CMD_ERROR;
		const auto &end = parent->Active().back();
		if (s.tile != end.Tile() || s.z16 != end.z16 || start.angle != end.angle) return CommandCost(STR_ALIGNMENT_JOIN_ERROR);
		start.x = end.x;
		start.y = end.y;
	}
	if (s.block != 0) {
		const auto *block = _underground_rail.Get(s.block);
		if (block == nullptr || !block->portals || block->owner != piece.owner || this->Block(s.block) != nullptr) return CMD_ERROR;
		if (s.previous != 0 || s.tile != block->first || s.z16 != block->z16 || s.way != AlignmentWay::Rail) return CMD_ERROR;
		if (s.heading != (block->AlongX() ? 0 : 2) || s.grade > 0 || s.platform) return CommandCost(STR_ALIGNMENT_BLOCK_ERROR);
		if (s.shape != AlignmentShape::Line && s.shape < AlignmentShape::Classic) return CommandCost(STR_ALIGNMENT_BLOCK_ERROR);
		if (!loading) {
			auto access = CheckBlockAccess(*block);
			if (access.Failed()) return access;
		}
		if (block->Length() > 513) return CommandCost(STR_UNDERGROUND_LIMIT);
		piece.spec.length = block->Length() - 1;
		span = piece.spec.length * TILE;
	}
	if (!loading && s.block != 0 && UrbanAt(s.block) != nullptr) return CommandCost(STR_URBAN_BUSY);
	if (!Generate(piece, start, span)) return CommandCost(STR_ALIGNMENT_SHORT);
	if (piece.Samples() > MAX_SAMPLES - this->samples) return CommandCost(STR_UNDERGROUND_LIMIT);
	piece.heights.clear();
	piece.low = piece.high = start.z16;
	for (const auto &path : piece.paths) {
		if (s.block != 0) {
			const auto &end = path.back();
			if (end.x != start.x + (s.heading == 0 ? span : 0) || end.y != start.y + (s.heading == 2 ? span : 0) ||
					end.angle != start.angle || end.z16 != start.z16) return CommandCost(STR_ALIGNMENT_JOIN_ERROR);
		}
		for (const auto &p : path) {
			if (p.x < 0 || p.y < 0 || p.X() >= static_cast<int>(Map::SizeX() * TILE_SIZE) || p.Y() >= static_cast<int>(Map::SizeY() * TILE_SIZE)) return CommandCost(STR_ALIGNMENT_BOUNDS);
			const auto tile = p.Tile();
			if (!IsValidTile(tile) || p.z16 < UNDERGROUND_MIN_Z || p.z16 > upper) return CommandCost(STR_ALIGNMENT_BOUNDS);
			auto &range = piece.heights.try_emplace(tile, p.z16, p.z16).first->second;
			range.first = std::min(range.first, p.z16);
			range.second = std::max(range.second, p.z16);
		}
	}
	/* Only spatial conflicts leave a complete, bounded path for the design preview. */
	for (const auto &[tile, range] : piece.heights) {
		const auto [low, high] = range;
		auto obstruction = [&](StringID reason) {
			if (collision != nullptr) *collision = tile;
			return CommandCost(reason);
		};
		if (!loading && s.block == 0 && CorridorOccupied(tile, low, high)) return obstruction(STR_MC_BLOCKED);
		piece.low = std::min(low, piece.low);
		piece.high = std::max(high, piece.high);
		if (world != nullptr) {
			for (uint32_t id : world->At(tile)) {
				if (std::ranges::find(replace, id) != replace.end()) continue;
				const auto &other = *world->Get(id);
				const auto [bottom, top] = other.heights.at(tile);
				if (bottom < high + Z16_LEVEL && top > low - Z16_LEVEL && !piece.IsConcentricWith(other)) return obstruction(STR_UNDERGROUND_COLLISION);
			}
		}
		for (uint32_t id : this->At(tile)) {
			if (id == s.previous && tile == s.tile) continue;
			const auto &other = this->pieces.at(id);
			const auto [bottom, top] = other.heights.at(tile);
			if (bottom < high + Z16_LEVEL && top > low - Z16_LEVEL && !piece.IsConcentricWith(other)) return obstruction(STR_UNDERGROUND_COLLISION);
		}
		for (uint32_t id : _underground_rail.At(tile)) {
			if (id == s.block) continue;
			const auto z = _underground_rail.Get(id)->z16;
			if (z < high + Z16_LEVEL && z > low - Z16_LEVEL) return obstruction(STR_UNDERGROUND_COLLISION);
		}
		if (_underground_rail.AtPortal(tile) != nullptr && high > -2 * Z16_LEVEL && low < Z16_LEVEL) return obstruction(STR_UNDERGROUND_COLLISION);
		if (!loading && low <= GetTileZ(tile) * Z16_LEVEL && high >= GetTileZ(tile) * Z16_LEVEL && !IsTileType(tile, TileType::Clear) && !ReplacesSurfaceRail(tile, replace)) return obstruction(STR_UNDERGROUND_COLLISION);
	}
	const uint units = CeilDiv(piece.Samples() - static_cast<uint>(piece.paths.size()), TILE_SIZE);
	Money unit = s.way == AlignmentWay::Rail ? RailBuildCost(RAILTYPE_RAIL) : _price[Price::BuildRoad] * 2;
	if (s.platform) unit += _price[Price::BuildStationRail];
	return CommandCost(ExpensesType::Construction, unit * units);
}

void AlignmentMap::Insert(TrackAlignment piece)
{
	const uint32_t id = piece.id;
	this->samples += piece.Samples();
	this->next_id = id + 1;
	if (piece.spec.block != 0) this->by_block.emplace(piece.spec.block, id);
	for (const auto &[tile, range] : piece.heights) this->by_tile[tile].push_back(id);
	this->pieces.emplace(id, std::move(piece));
}

bool AlignmentMap::RestoreNextID(uint32_t id)
{
	if (id < this->next_id) return false;
	this->next_id = id;
	return true;
}

void AlignmentMap::Erase(uint32_t id)
{
	const auto &piece = this->pieces.at(id);
	for (const auto &[tile, range] : piece.heights) {
		auto it = this->by_tile.find(tile);
		std::erase(it->second, id);
		if (it->second.empty()) this->by_tile.erase(it);
	}
	this->samples -= piece.Samples();
	this->by_block.erase(piece.spec.block);
	this->pieces.erase(id);
}

/** Validate replacement of independent design chains before removing any piece. */
bool AlignmentMap::CanReplace(CompanyID owner, std::span<const uint32_t> ids, const AlignmentMap &plan) const
{
	std::set<uint32_t> replaced(ids.begin(), ids.end());
	if (replaced.size() != ids.size()) return false;
	uint old = 0;
	for (auto id : ids) {
		const auto *p = this->Get(id);
		if (p == nullptr || p->owner != owner || p->spec.block != 0 || p->spec.platform || p->spec.way != AlignmentWay::Rail || (p->spec.previous && !replaced.contains(p->spec.previous))) return false;
		old += p->Samples();
	}
	if (!ids.empty())
		for (const auto &[id, p] : this->pieces)
			if (replaced.contains(p.spec.previous) && !replaced.contains(id)) return false;
	return this->samples - old + plan.samples <= MAX_SAMPLES && this->pieces.size() - ids.size() + plan.pieces.size() <= MAX_PIECES;
}

void AlignmentMap::InstallDesign(std::span<const uint32_t> ids, AlignmentMap plan, const std::map<uint32_t, uint32_t> &retained)
{
	std::set<uint32_t> unchanged;
	for (const auto &[draft, existing] : retained) unchanged.insert(existing);
	for (auto id : ids)
		if (!unchanged.contains(id)) this->Erase(id);
	for (auto &[id, p] : plan.pieces) {
		if (retained.contains(id)) continue;
		auto it = retained.find(p.spec.previous);
		if (it != retained.end()) p.spec.previous = it->second;
		this->Insert(std::move(p));
	}
	InvalidateWindowData(WindowClass::UndergroundRail, 0);
	MarkWholeScreenDirty();
}

void AlignmentMap::RemoveBlock(uint32_t block)
{
	if (const auto *piece = this->Block(block)) this->Erase(piece->id);
}

void AlignmentMap::ChangeOwner(Owner from, Owner to)
{
	for (auto it = this->pieces.begin(); it != this->pieces.end();) {
		auto &piece = (it++)->second;
		if (piece.owner != from) continue;
		if (to == INVALID_OWNER) {
			ForgetSurfaceRail(std::span(&piece.id, 1));
			this->Erase(piece.id);
		} else {
			piece.owner = to;
		}
	}
}

static void AlignmentChanged(const AlignmentSpec &spec)
{
	if (const auto *block = _underground_rail.Get(spec.block)) {
		YapfNotifyTrackLayoutChange(block->Entry(), block->AlongX() ? Track::X : Track::Y);
	}
	InvalidateWindowData(WindowClass::UndergroundRail, 0);
	MarkWholeScreenDirty();
}

CommandCost CmdBuildAlignment(DoCommandFlags flags, TileIndex tile, uint32_t previous, uint32_t block, int32_t z16, uint8_t heading, uint8_t shape, uint8_t radius, uint16_t length, int8_t grade, uint8_t way, bool left, bool platform, uint8_t route)
{
	AlignmentSpec spec{tile, previous, block, z16, heading, static_cast<AlignmentShape>(shape), radius, length, grade, static_cast<AlignmentWay>(way), left, platform, route};
	TrackAlignment piece{spec, _current_company, _alignments.NextID()};
	auto cost = _alignments.Plan(piece);
	if (cost.Succeeded() && flags.Test(DoCommandFlag::Execute)) {
		_alignments.Insert(std::move(piece));
		AlignmentChanged(spec);
	}
	return cost;
}

static CommandCost CheckAlignmentEdit(const TrackAlignment *piece, TileIndex tile)
{
	if (piece == nullptr || tile != piece->spec.tile) return CMD_ERROR;
	auto permission = CheckOwnership(piece->owner);
	if (permission.Failed()) return permission;
	if (const auto *block = _underground_rail.Get(piece->spec.block)) return CheckBlockAccess(*block);
	for (const auto &[id, other] : _alignments.Pieces()) {
		if (other.spec.previous == piece->id) return CommandCost(STR_ALIGNMENT_REMOVE_END);
	}
	return CommandCost();
}

CommandCost CmdRemoveAlignment(DoCommandFlags flags, TileIndex tile, uint32_t id)
{
	const auto *piece = _alignments.Get(id);
	auto check = CheckAlignmentEdit(piece, tile);
	if (check.Failed()) return check;
	if (UrbanAt(piece->spec.block) != nullptr) return CommandCost(STR_URBAN_BUSY);
	if (GetSurfaceLine(id) != nullptr) return CommandCost(STR_ALIGNMENT_LOCKED);
	for (const auto &[key, project] : _rail_projects)
		if (std::ranges::find(project.installed, id) != project.installed.end()) return CommandCost(STR_ALIGNMENT_LOCKED);
	const auto spec = piece->spec;
	const auto units = CeilDiv(piece->Samples() - static_cast<uint>(piece->paths.size()), TILE_SIZE);
	const Money cost = _price[spec.way == AlignmentWay::Rail ? Price::ClearRail : Price::ClearRoad] * units;
	if (flags.Test(DoCommandFlag::Execute)) {
		_alignments.Erase(id);
		AlignmentChanged(spec);
	}
	return CommandCost(ExpensesType::Construction, cost);
}

CommandCost CmdSetAlignmentRoute(DoCommandFlags flags, TileIndex tile, uint32_t id, uint8_t route)
{
	const auto *piece = _alignments.Get(id);
	auto check = CheckAlignmentEdit(piece, tile);
	if (check.Failed()) return check;
	if (route >= AlignmentRouteCount(piece->spec.shape)) return CMD_ERROR;
	if (flags.Test(DoCommandFlag::Execute)) {
		_alignments.pieces.at(id).spec.route = route;
		AlignmentChanged(piece->spec);
	}
	return CommandCost(ExpensesType::Construction);
}

static const TrackAlignment *PortalAlignment(TileIndex tile)
{
	const auto *block = _underground_rail.AtPortal(tile);
	return block == nullptr ? nullptr : _alignments.Block(block->id);
}

static bool Forward(const Train *part)
{
	const auto direction = part->GetMovingDirection();
	return direction == Direction::SW || direction == Direction::SE;
}

const AlignmentPoint *TrainAlignmentPoint(const Train *part)
{
	if (part->alignment_step == 0) return nullptr;
	const auto *piece = PortalAlignment(part->tile);
	if (piece == nullptr || part->alignment_step > piece->Active().size()) return nullptr;
	return &piece->Active()[part->alignment_step - 1];
}

/** The track direction on the portal stays valid for PBS and reversal. Draw each car on its own tangent. */
Direction AlignmentDirection(const Train *part)
{
	const auto *p = TrainAlignmentPoint(part);
	if (p == nullptr) return part->direction;
	const bool reversed = part->direction == Direction::NE || part->direction == Direction::NW;
	return static_cast<Direction>((5 + (reversed ? 4 : 0) - (p->angle + 64) / 128) & 7);
}

/** Advance one distance unit along the selected path. The portal pair stays locked until the tail leaves. */
bool AdvanceOnAlignment(Train *part, int x, int y)
{
	const auto *piece = PortalAlignment(part->tile);
	if (piece == nullptr) return false;
	const auto &path = piece->Active();
	const bool forward = Forward(part);
	if (part->alignment_step == 0) {
		const auto &start = forward ? path.front() : path.back();
		if (x != start.X() || y != start.Y()) return false;
		part->alignment_step = forward ? 1 : static_cast<uint32_t>(path.size());
	} else if (forward) {
		++part->alignment_step;
	} else {
		--part->alignment_step;
	}
	if (part->alignment_step == 0 || part->alignment_step > path.size()) {
		part->alignment_step = 0;
		return false;
	}
	const auto &p = path[part->alignment_step - 1];
	part->gv_flags.Reset({GroundVehicleFlag::GoingUp, GroundVehicleFlag::GoingDown});
	part->x_pos = p.X();
	part->y_pos = p.Y();
	part->z_pos = p.Z();
	part->UpdatePosition();
	MarkTileDirtyByTile(p.Tile());
	return true;
}

int AlignmentSpeed(const Train *part)
{
	const auto *p = TrainAlignmentPoint(part);
	if (p == nullptr) return UINT16_MAX;
	/* Speed is updated before moving. Include the first point reached in this update. */
	const auto &path = PortalAlignment(part->tile)->Active();
	if (Forward(part)) {
		return std::min(p->limit, path[std::min<size_t>(part->alignment_step, path.size() - 1)].forward);
	}
	return std::min(p->limit, path[part->alignment_step > 1 ? part->alignment_step - 2 : 0].backward);
}

int64_t AlignmentResistance(const Train *train)
{
	int64_t resistance = 0;
	for (const Train *part = train; part != nullptr; part = part->Next()) {
		const auto *p = TrainAlignmentPoint(part);
		if (p == nullptr || p->grade == 0) continue;
		const auto force = static_cast<int64_t>(part->gcache.cached_slope_resistance) / p->grade;
		resistance += Forward(part) ? force : -force;
	}
	return resistance;
}

uint AlignmentTunnelLength(TileIndex portal, uint ordinary)
{
	const auto *piece = PortalAlignment(portal);
	if (piece == nullptr) return ordinary;
	return 1 + CeilDiv(static_cast<uint>(piece->Active().size() - 1), TILE_SIZE);
}
