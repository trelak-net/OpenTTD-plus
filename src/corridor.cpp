/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file corridor.cpp Shared validation of main line construction and bridge operations. */

#include "stdafx.h"
#include "investment.h"
#include "corridor.h"
#include "alignment.h"
#include "bridge_map.h"
#include "command_func.h"
#include "company_base.h"
#include "company_func.h"
#include "gfx_func.h"
#include "landscape.h"
#include "rail.h"
#include "rail_cmd.h"
#include "viewport_func.h"
#include "rail_map.h"
#include "pathfinder/yapf/yapf_cache.h"
#include "signal_func.h"
#include "strings_func.h"
#include "core/backup_type.hpp"
#include "road_map.h"
#include "ship.h"
#include "sprite.h"
#include "town.h"
#include "town_map.h"
#include "tunnelbridge_map.h"
#include "urban_rail.h"
#include "vehicle_func.h"
#include "water_map.h"
#include "window_func.h"

#include "table/strings.h"
#include "safeguards.h"

#ifdef WITH_M0_PROBE
TileIndex _corridor_failure_tile = INVALID_TILE; ///< Fail a nested operation in the headless probe.
#else
static constexpr TileIndex _corridor_failure_tile = INVALID_TILE;
#endif
CorridorMap _corridors;
std::map<TileIndex, LiftBridge> _lift_bridges;

uint32_t CorridorSpec::Pack() const
{
	return this->in | (this->out << 4) | (this->group << 8) | (this->gap << 12) | (static_cast<uint8_t>(this->level) << 16) | (this->span << 24) | (this->loop << 28) | (this->signals << 29) | (this->road << 30);
}

CorridorSpec CorridorSpec::Unpack(TileIndex first, TileIndex last, uint32_t bits)
{
	return {first, last, static_cast<uint8_t>(bits & 15), static_cast<uint8_t>((bits >> 4) & 15), static_cast<uint8_t>((bits >> 8) & 15), static_cast<uint8_t>((bits >> 12) & 15), static_cast<int8_t>(bits >> 16), static_cast<uint8_t>((bits >> 24) & 15), (bits & (1U << 28)) != 0, (bits & (1U << 29)) != 0, (bits & (1U << 30)) != 0};
}

TileIndex RailAxis::At(int distance, int offset) const
{
	static constexpr int dx[] = {1, 1, 0, -1, -1, -1, 0, 1};
	static constexpr int dy[] = {0, 1, 1, 1, 0, -1, -1, -1};
	if (this->heading >= 8 || !IsValidTile(this->anchor)) return INVALID_TILE;
	const int x = static_cast<int>(TileX(this->anchor)) + distance * dx[this->heading] - offset * dy[this->heading];
	const int y = static_cast<int>(TileY(this->anchor)) + distance * dy[this->heading] + offset * dx[this->heading];
	if (x < 0 || y < 0 || x >= static_cast<int>(Map::SizeX()) || y >= static_cast<int>(Map::SizeY())) return INVALID_TILE;
	return TileXY(x, y);
}

TileIndex CorridorSpec::At(uint distance, uint offset) const
{
	return RailAxis{this->first, this->AlongX() ? 0U : 2U}.At(distance, this->AlongX() ? static_cast<int>(offset) : -static_cast<int>(offset));
}

int CorridorSpec::Height16(TileIndex tile) const
{
	return (this->level == 0 ? GetTileMaxZ(tile) : this->level) * Z16_LEVEL;
}

/** Generate the actual rail pieces. Each turnout diverges from the previous lane, in order. */
bool Corridor::Layout()
{
	const auto &s = this->spec;
	if (!IsValidTile(s.first) || !IsValidTile(s.last) || s.first >= s.last || (!s.AlongX() && TileX(s.first) != TileX(s.last))) return false;
	if (s.in < 1 || s.out < 1 || s.Width() > 8 || s.group < 1 || s.group > 8 || s.gap > 8 || s.span < 2 || s.span > 12 || s.level < -64 || s.level > 64) return false;
	if (s.level != 0 && (s.loop || s.in != s.out)) return false;
	if (s.road && (s.level <= 0 || s.Width() > 4)) return false;
	const uint side = s.Offset(s.Width() - 1);
	if (s.AlongX() ? TileY(s.first) + side >= Map::SizeY() : TileX(s.first) + side >= Map::SizeX()) return false;
	const uint len = s.Length();
	const uint common = std::min(s.in, s.out);
	const uint extra = s.Width() - common;
	if (extra > 0 && len < 2 * extra + (s.loop ? 7 : 3)) return false;
	this->tracks.clear();
	this->signals.clear();
	const Track straight = s.AlongX() ? Track::X : Track::Y;
	for (uint lane = 0; lane < s.Width(); ++lane) {
		uint left = 0, right = len - 1;
		const uint offset = s.Offset(lane);
		auto join = [&](uint distance, bool reverse) {
			const auto near = s.Offset(lane - 1);
			auto curve = [&](bool outer) {
				if (!reverse) return outer ? Track::Left : Track::Right;
				return outer ? Track::Upper : Track::Lower;
			};
			this->tracks[s.At(distance, near)].Set(curve(false));
			for (uint j = near + 1; j < offset; ++j) this->tracks[s.At(distance, j)].Set(s.AlongX() ? Track::Y : Track::X);
			this->tracks[s.At(distance, offset)].Set(curve(true));
		};
		if (lane >= s.in) {
			left = 2 * (lane - s.in + 1);
			join(left++, false);
		}
		if (lane >= s.out) {
			right -= 2 * (lane - s.out + 1);
			join(right--, true);
		}
		for (uint i = left; i <= right; ++i) this->tracks[s.At(i, offset)].Set(straight);
		if (s.signals && s.level == 0 && right >= left + 2) {
			for (uint i : {left, right}) this->signals.push_back(s.At(i, offset));
		}
	}
	return true;
}

const Corridor *CorridorMap::Get(uint32_t id) const
{
	auto it = this->sections.find(id);
	return it == this->sections.end() ? nullptr : &it->second;
}

std::span<const uint32_t> CorridorMap::At(TileIndex tile) const
{
	auto it = this->by_tile.find(tile);
	return it == this->by_tile.end() ? std::span<const uint32_t>{} : it->second;
}

void CorridorMap::Insert(Corridor section)
{
	this->next = section.id + 1;
	this->cells += section.tracks.size();
	for (const auto &[tile, bits] : section.tracks) this->by_tile[tile].push_back(section.id);
	this->sections.emplace(section.id, std::move(section));
}

void CorridorMap::Erase(uint32_t id)
{
	const auto &section = this->sections.at(id);
	this->cells -= section.tracks.size();
	for (const auto &[tile, bits] : section.tracks) {
		auto it = this->by_tile.find(tile);
		std::erase(it->second, id);
		if (it->second.empty()) this->by_tile.erase(it);
	}
	this->sections.erase(id);
}

void CorridorMap::ChangeOwner(Owner from, Owner to)
{
	for (auto it = this->sections.begin(); it != this->sections.end();) {
		auto &[id, section] = *it++;
		if (section.owner != from) continue;
		if (to == INVALID_OWNER) {
			this->Erase(id);
		} else {
			section.owner = to;
		}
	}
}

/** Count each physical section once even when several selected lines use it. */
Money CorridorMap::Total(Owner owner, uint32_t lines, uint &length, uint &count) const
{
	Money total = 0;
	length = count = 0;
	for (const auto &[id, section] : this->sections) {
		if (section.owner != owner || (lines & section.lines) == 0) continue;
		total += section.Cost();
		length += section.spec.Length();
		++count;
	}
	return total;
}

bool Corridor::PierAt(TileIndex tile) const
{
	if (this->piers.empty() || !this->tracks.contains(tile)) return false;
	const auto &s = this->spec;
	uint offset = s.AlongX() ? TileY(tile) - TileY(s.first) : TileX(tile) - TileX(s.first);
	uint distance = s.AlongX() ? TileX(tile) - TileX(s.first) : TileY(tile) - TileY(s.first);
	return offset % (s.group + s.gap) == 0 && std::ranges::binary_search(this->piers, distance);
}

bool CorridorPier(TileIndex tile)
{
	for (auto id : _corridors.At(tile))
		if (_corridors.Get(id)->PierAt(tile)) return true;
	return false;
}

/** Closed physical intervals in Z16. Exactly one level of separation is legal.
 * A support touches the ground and its deck. Only another support at the
 * same XY can carry a higher deck through a lower one. AlignmentMap checks
 * its own replaced IDs, connected ends and concentric curves separately. */
std::optional<SpaceConflict> CheckRailSpace(TileIndex tile, int low, int high, SpaceUse use, uint32_t own)
{
	const bool pier = use == SpaceUse::Pier;
	if (!IsValidTile(tile) || low > high) return SpaceConflict{tile, STR_MC_BAD};
	if (pier && (!IsTileType(tile, TileType::Clear) || IsBridgeAbove(tile))) return SpaceConflict{tile, STR_MC_BLOCKED};
	if (ReservedSpace(tile, low, high)) return SpaceConflict{tile, STR_IP_SPACE};
	auto overlaps = [&](int bottom, int top) { return low < top + Z16_LEVEL && high > bottom - Z16_LEVEL; };
	for (auto id : _corridors.At(tile)) {
		if (id == own) continue;
		const auto &other = *_corridors.Get(id);
		const int deck = other.spec.Height16(tile);
		const bool supported = other.PierAt(tile);
		if (pier && supported && deck < high) continue;
		if (overlaps(supported ? GetTileMaxZ(tile) * Z16_LEVEL : deck, deck)) return SpaceConflict{tile, STR_MC_BLOCKED};
	}
	if (use != SpaceUse::Alignment) {
		for (auto id : _alignments.At(tile)) {
			const auto [bottom, top] = _alignments.Get(id)->heights.at(tile);
			if (overlaps(bottom, top)) return SpaceConflict{tile, STR_UNDERGROUND_COLLISION};
		}
	}
	return {};
}

bool CorridorOccupied(TileIndex tile, int low, int high)
{
	return CheckRailSpace(tile, low, high, SpaceUse::Alignment).has_value();
}

int HouseClearance(TileIndex tile, uint16_t house)
{
	if (house >= NEW_HOUSE_OFFSET) return 16;
	const auto &bounds = GetTownDrawTileData()[(house << 4) | (TileHash2Bit(TileX(tile) * TILE_SIZE, TileY(tile) * TILE_SIZE) << 2) | TOWN_HOUSE_COMPLETED];
	return std::max(1, (bounds.origin.z + bounds.extent.z + 7) / 8);
}

bool AllowsHouseHeight(TileIndex tile, int height)
{
	const int base = GetTileMaxZ(tile);
	if (ReservedSpace(tile, base * Z16_LEVEL, (base + height) * Z16_LEVEL)) return false;
	for (auto id : _corridors.At(tile)) {
		const auto &section = *_corridors.Get(id);
		if (section.spec.level > 0 && (section.PierAt(tile) || GetTileMaxZ(tile) + height >= section.spec.level)) return false;
	}
	return true;
}

bool Corridor::CanSupport(uint distance, TileIndex *conflict) const
{
	const auto &s = this->spec;
	if (distance >= s.Length() || s.level <= 0) return false;
	for (uint lane = 0; lane < s.Width(); lane += s.group) {
		const auto tile = s.At(distance, s.Offset(lane));
		const auto blocked = CheckRailSpace(tile, GetTileMaxZ(tile) * Z16_LEVEL, s.Height16(tile), SpaceUse::Pier, this->id);
		if (blocked) {
			if (conflict) *conflict = blocked->tile;
			return false;
		}
	}
	return true;
}

bool Corridor::MovePier(uint from, uint to)
{
	auto it = std::ranges::find(this->piers, from);
	if (it == this->piers.end() || it == this->piers.begin() || std::next(it) == this->piers.end()) return false;
	if (to <= it[-1] || to >= it[1] || to - it[-1] > this->spec.span || it[1] - to > this->spec.span || !this->CanSupport(to)) return false;
	for (const auto &[id, upper] : _corridors.sections) {
		if (upper.spec.level <= this->spec.level) continue;
		for (uint lane = 0; lane < this->spec.Width(); lane += this->spec.group) {
			if (upper.PierAt(this->spec.At(from, this->spec.Offset(lane)))) return false;
		}
	}
	*it = to;
	return true;
}

static int SharedPercent(uint lanes, uint group)
{
	static constexpr int percent[] = {0, 100, 170, 230, 280, 325, 365, 400, 430};
	return lanes / group * percent[group] + percent[lanes % group];
}

/** Save only flat, clear cells used by surface construction. */
struct RailCell {
	Tile tile;
	uint8_t type, m1, m3, m4, m5, m6, m7;
	uint16_t m2, m8;
	explicit RailCell(Tile t) : tile(t), type(t.type()), m1(t.m1()), m3(t.m3()), m4(t.m4()), m5(t.m5()), m6(t.m6()), m7(t.m7()), m2(t.m2()), m8(t.m8()) {}
	void Restore()
	{
		std::tie(tile.type(), tile.m1(), tile.m3(), tile.m4(), tile.m5(), tile.m6(), tile.m7(), tile.m2(), tile.m8()) = std::tie(type, m1, m3, m4, m5, m6, m7, m2, m8);
	}
};

CommandCost RailOperation::Run(DoCommandFlags flags) const
{
	switch (this->kind) {
		case Kind::Rail:
			return Command<Commands::BuildRail>::Do(flags, this->tile, RAILTYPE_RAIL, this->track, false);
		case Kind::Signal:
			return Command<Commands::BuildSignal>::Do(flags, this->tile, this->track, SignalType::Path, SignalVariant::Electric, false, false, false, SignalType::Path, SignalType::Path, 0, 0);
		case Kind::Tunnel:
			return Command<Commands::BuildUndergroundRail>::Do(flags, this->tile, this->end, this->z16, UndergroundMode::Build);
	}
	return CMD_ERROR;
}

/** Present the result of earlier rail operations to the native command validator.
 * Only one cell is overlaid during the synchronous query. No command executes here. */
CommandCost RailOperation::Quote(TrackBits previous)
{
	RailCell original(this->tile);
	if (previous.Any()) MakeRailNormal(this->tile, _current_company, previous, RAILTYPE_RAIL);
	auto cost = this->Run(DoCommandFlag::QueryCost);
	if (previous.Any()) original.Restore();
	if (cost.Succeeded()) this->price = cost.GetCost();
	return cost;
}

/** Quote the entire job before touching any tile. The same check is used by automatic construction. */
CommandCost PlanCorridor(Corridor &c, TileIndex &error, std::vector<RailOperation> *operations)
{
	const auto &s = c.spec;
	error = s.first;
	c.track_cost = c.civil_cost = 0;
	c.piers.clear();
	if (operations) operations->clear();
	auto quote = [&](RailOperation op, TrackBits previous = {}) {
		auto result = op.Quote(previous);
		if (result.Succeeded()) {
			if (op.kind != RailOperation::Kind::Tunnel) c.track_cost += op.price;
			if (operations) operations->push_back(op);
		}
		return result;
	};
	if (!Company::IsValidID(c.owner) || !c.Layout() || c.id == UINT32_MAX || c.tracks.size() > CorridorMap::MAX_CELLS - _corridors.cells) return CommandCost(STR_MC_BAD);
	if (s.level == 0 && c.tracks.size() > (Company::Get(c.owner)->clear_limit >> 16)) return CommandCost(STR_ERROR_CLEARING_LIMIT_REACHED);
	if (!s.road && !HasRailTypeAvail(c.owner, RAILTYPE_RAIL)) return CommandCost(STR_ERROR_INCOMPATIBLE_RAIL_TYPES);
	for (const auto &[tile, bits] : c.tracks) {
		error = tile;
		if (!IsValidTile(tile)) return CommandCost(STR_MC_BAD);
		const int z = s.Height16(tile);
		if (auto blocked = CheckRailSpace(tile, z, z, SpaceUse::Route)) return CommandCost(blocked->reason);
		if (s.level == 0) {
			if (!IsTileType(tile, TileType::Clear) || GetTileSlope(tile) != SLOPE_FLAT || CorridorPier(tile)) return CommandCost(STR_MC_BLOCKED);
			TrackBits previous;
			for (auto track : bits) {
				auto result = quote({RailOperation::Kind::Rail, tile, track}, previous);
				if (result.Failed()) return result;
				previous.Set(track);
			}
		} else if (s.level > 0) {
			int top = GetTileMaxZ(tile);
			if (IsTileType(tile, TileType::House)) top += HouseClearance(tile, GetHouseType(tile));
			if (IsTileType(tile, TileType::Industry) || IsTileType(tile, TileType::Object) || IsTileType(tile, TileType::Station) || IsTileType(tile, TileType::TunnelBridge)) return CommandCost(STR_MC_BLOCKED);
			if (top >= s.level || (IsBridgeAbove(tile) && GetBridgeHeight(GetNorthernBridgeEnd(tile)) >= s.level)) return CommandCost(STR_MC_BLOCKED);
		}
	}
	if (s.level < 0) {
		if (_underground_rail.NextID() > UINT32_MAX - s.Width() || _underground_rail.Sections().size() + s.Width() > UndergroundRailMap::MAX_SECTIONS || !_underground_rail.HasRoom(c.tracks.size())) return CommandCost(STR_UNDERGROUND_LIMIT);
		for (uint i = 0; i < s.Width(); ++i) {
			UndergroundSection section{_underground_rail.NextID() + i, s.At(0, s.Offset(i)), s.At(s.Length() - 1, s.Offset(i)), s.level * Z16_LEVEL, c.owner};
			auto check = _underground_rail.Check(section, UndergroundMode::Build, &error);
			if (check.Failed()) return check;
			auto price = quote({RailOperation::Kind::Tunnel, section.first, Track::Invalid, section.last, section.z16});
			if (price.Failed()) return price;
		}
	}
	if (s.level > 0) {
		auto unsupported = [&]() {
			CommandCost result(STR_MC_SUPPORT);
			if (IsLocalCompany()) result.SetEncodedMessage(GetEncodedString(STR_MC_SUPPORT, TileX(error), TileY(error)));
			return result;
		};
		for (uint pos = 0;;) {
			error = s.At(pos);
			if (!c.CanSupport(pos, &error)) return unsupported();
			c.piers.push_back(pos);
			if (pos == s.Length() - 1) break;
			uint next = std::min(pos + s.span, s.Length() - 1);
			if (next + 1 < s.Length() && next > pos + 2) --next;
			while (next > pos && !c.CanSupport(next, &error)) --next;
			if (next == pos && pos + s.span < s.Length() && c.CanSupport(pos + s.span)) next = pos + s.span;
			if (next == pos) return unsupported();
			pos = next;
		}
	}
	for (TileIndex tile : c.signals) {
		error = tile;
		auto price = quote({RailOperation::Kind::Signal, tile, s.AlongX() ? Track::X : Track::Y}, c.tracks.at(tile));
		if (price.Failed()) return price;
	}
	if (s.level != 0) {
		c.track_cost += (s.road ? _price[Price::BuildRoad] * 2 : RailBuildCost(RAILTYPE_RAIL)) * static_cast<uint>(c.tracks.size());
		for (uint i = 0; i < s.Length(); ++i) {
			const int terrain = GetTileMaxZ(s.At(i));
			const int factor = s.level < 0 ? 300 + 15 * std::min(20, terrain - s.level - 1) : 200 + 20 * (s.level - terrain - 1);
			c.civil_cost += RailBuildCost(RAILTYPE_RAIL) * SharedPercent(s.Width(), s.group) * factor / 10000;
		}
	}
	error = INVALID_TILE;
	return CommandCost(ExpensesType::Construction, c.Cost());
}

bool _installing_corridor = false;

/** The outer command owns payment. Defer publication, signal scans and path invalidation
 * until every nested command has succeeded at its quoted price. */
CommandCost InstallCorridors(std::span<CorridorWork> batch)
{
	auto *company = Company::Get(_current_company);
	const auto infrastructure = company->infrastructure;
	const auto limit = company->clear_limit;
	const auto next = _underground_rail.NextID();
	std::vector<RailCell> journal;
	AutoRestoreBackup defer(_installing_corridor, true);
	for (auto &work : batch) {
		if (work.section.spec.level < 0) work.section.tunnel = _underground_rail.NextID();
		for (const auto &op : work.operations) {
			if (op.kind == RailOperation::Kind::Rail && IsTileType(op.tile, TileType::Clear)) journal.emplace_back(op.tile);
			auto result = op.tile == _corridor_failure_tile ? CommandCost(STR_MC_BLOCKED) : op.Run(DoCommandFlag::Execute);
			if (result.Succeeded() && result.GetCost() == op.price) continue;
			for (auto &cell : journal) cell.Restore();
			while (_underground_rail.next_id > next) _underground_rail.Erase(--_underground_rail.next_id);
			company->infrastructure = infrastructure;
			company->clear_limit = limit;
			if (result.Failed()) return result;
			return CommandCost(STR_IP_STALE);
		}
	}
	for (auto &work : batch) {
		for (const auto &op : work.operations) {
			if (op.kind != RailOperation::Kind::Rail) continue;
			AddTrackToSignalBuffer(op.tile, op.track, _current_company);
			YapfNotifyTrackLayoutChange(op.tile, op.track);
		}
		_corridors.Insert(std::move(work.section));
	}
	return CommandCost();
}

/** Ordinary track editing detaches the affected section from the main line register. */
void DetachCorridor(TileIndex tile, int level)
{
	for (auto id : _corridors.At(tile)) {
		if (_corridors.Get(id)->spec.level == level) {
			_corridors.Erase(id);
			return;
		}
	}
}

/** The tile owner of a level crossing is the railway company. Road ownership is independent. */
bool MatchesSurfaceTrack(TileIndex tile, CompanyID owner, TrackBits tracks)
{
	if (IsPlainRailTile(tile)) return IsTileOwner(tile, owner) && GetTrackBits(tile) == tracks;
	return IsLevelCrossingTile(tile) && IsTileOwner(tile, owner) && tracks == TrackBits{GetCrossingRailTrack(tile)};
}

static CommandCost RemoveCorridor(DoCommandFlags flags, const Corridor &c)
{
	const auto &s = c.spec;
	CommandCost cost(ExpensesType::Construction);
	if (s.level == 0) {
		for (const auto &[tile, tracks] : c.tracks) {
			if (!MatchesSurfaceTrack(tile, c.owner, tracks) || (IsLevelCrossingTile(tile) ? HasCrossingReservation(tile) : GetRailReservationTrackBits(tile).Any()) || EnsureNoVehicleOnGround(tile).Failed()) return CommandCost(STR_MC_BUSY);
			for (auto track : tracks) {
				auto result = Command<Commands::RemoveRail>::Do({}, tile, track);
				if (result.Failed()) return result;
				cost.AddCost(std::move(result));
			}
		}
	} else if (s.level < 0) {
		for (uint i = 0; i < s.Width(); ++i) {
			const auto *block = _underground_rail.Get(c.tunnel + i);
			if (block == nullptr || block->portals || UrbanAt(block->id) != nullptr) return CommandCost(STR_MC_BUSY);
			auto result = Command<Commands::RemoveUndergroundRail>::Do({}, block->first, block->id);
			if (result.Failed()) return result;
			cost.AddCost(std::move(result));
		}
	} else {
		for (const auto &[tile, bits] : c.tracks) {
			for (auto id : _corridors.At(tile)) {
				const auto *upper = _corridors.Get(id);
				if (upper->spec.level > s.level && upper->PierAt(tile)) return CommandCost(STR_MC_BUSY);
			}
		}
		cost.AddCost(c.civil_cost / 10);
	}
	if (flags.Test(DoCommandFlag::Execute)) {
		auto copy = c;
		_corridors.Erase(copy.id);
		if (copy.spec.level == 0) {
			for (const auto &[tile, tracks] : copy.tracks) {
				for (auto track : tracks) Command<Commands::RemoveRail>::Do(flags, tile, track);
			}
		} else if (copy.spec.level < 0) {
			for (uint i = 0; i < copy.spec.Width(); ++i) {
				Command<Commands::RemoveUndergroundRail>::Do(flags, copy.spec.At(0, copy.spec.Offset(i)), copy.tunnel + i);
			}
		}
	}
	return cost;
}

bool LiftBridge::Valid() const
{
	return IsValidTile(this->tile) && IsWaterTile(this->tile) && IsBridgeAbove(this->tile) && GetNorthernBridgeEnd(this->tile) == this->north && GetSouthernBridgeEnd(this->tile) == this->south && GetTunnelBridgeTransportType(this->north) != TransportType::Water;
}

void LiftBridge::Advance(bool request, bool clear, bool passing)
{
	switch (this->phase) {
		case LiftPhase::Closed:
			if (request) this->phase = LiftPhase::Drain;
			break;
		case LiftPhase::Drain:
			if (clear) {
				this->phase = LiftPhase::Opening;
				this->ticks = LIFT_TICKS;
			}
			break;
		case LiftPhase::Opening:
			if (--this->ticks == 0) {
				this->phase = LiftPhase::Open;
				this->ticks = LIFT_TICKS;
			}
			break;
		case LiftPhase::Open:
			if (passing || request)
				this->ticks = LIFT_TICKS;
			else if (--this->ticks == 0) {
				this->phase = LiftPhase::Closing;
				this->ticks = LIFT_TICKS;
			}
			break;
		case LiftPhase::Closing:
			if (--this->ticks == 0) this->phase = LiftPhase::Closed;
			break;
	}
}

bool WaitForLift(TileIndex tile)
{
	auto it = _lift_bridges.find(tile);
	if (it == _lift_bridges.end()) return false;
	auto &lift = it->second;
	if (lift.phase == LiftPhase::Open) return false;
	if (lift.phase == LiftPhase::Closed) lift.Advance(true, false, false);
	return true;
}

bool LiftBlocksLand(TileIndex end)
{
	for (const auto &[tile, lift] : _lift_bridges) {
		if ((end == lift.north || end == lift.south) && lift.phase != LiftPhase::Closed) return true;
	}
	return false;
}

void TickLiftBridges()
{
	for (auto &[tile, lift] : _lift_bridges) {
		if (lift.phase == LiftPhase::Closed) continue;
		bool clear = false;
		if (lift.phase == LiftPhase::Drain) {
			const bool reserved = GetTunnelBridgeTransportType(lift.north) == TransportType::Rail && (HasTunnelBridgeReservation(lift.north) || HasTunnelBridgeReservation(lift.south));
			clear = !reserved && TunnelBridgeIsFree(lift.north, lift.south).Succeeded();
		}
		lift.Advance(false, clear, HasVehicleOnTile(tile, [](const Vehicle *v) { return v->type == VehicleType::Ship; }));
		MarkTileDirtyByTile(tile);
	}
}

CommandCost CmdManageCorridor(DoCommandFlags flags, TileIndex tile, TileIndex end, uint32_t settings, uint32_t id, uint8_t action, uint32_t value)
{
	if (!Company::IsValidID(_current_company) || !IsValidTile(tile)) return CMD_ERROR;
	const bool execute = flags.Test(DoCommandFlag::Execute);
	auto kind = static_cast<CorridorAction>(action);
	CommandCost result(ExpensesType::Construction);
	if (kind == CorridorAction::Build) {
		auto spec = CorridorSpec::Unpack(tile, end, settings);
		if (spec.Pack() != settings || value >= 8) return CMD_ERROR;
		if (!CanBuildProject()) return CommandCost(STR_IP_PAUSE);
		CorridorWork work{{spec, _current_company, _corridors.next, 1U << value}};
		TileIndex conflict;
		result = PlanCorridor(work.section, conflict, &work.operations);
		if (result.Succeeded() && execute) {
			if (!ProjectHasFunds(Company::Get(_current_company)->money, 0, result.GetCost())) return CommandCost(STR_IP_CASH);
			auto built = InstallCorridors(std::span(&work, 1));
			if (built.Failed()) return built;
		}
	} else if (kind == CorridorAction::Lift) {
		if (!IsWaterTile(tile) || !IsBridgeAbove(tile)) return CommandCost(STR_MC_BAD);
		LiftBridge lift{tile, GetNorthernBridgeEnd(tile), GetSouthernBridgeEnd(tile)};
		if (!lift.Valid() || !IsTileOwner(lift.north, _current_company) || LiftBlocksLand(lift.north)) return CommandCost(STR_MC_BUSY);
		if (_lift_bridges.contains(tile)) {
			if (execute) _lift_bridges.erase(tile);
		} else {
			for (const auto &[other, existing] : _lift_bridges)
				if (existing.north == lift.north) return CommandCost(STR_MC_BAD);
			result.AddCost(_price[Price::BuildBridge] * 6);
			if (execute) _lift_bridges.emplace(tile, lift);
		}
	} else {
		const auto *c = _corridors.Get(id);
		if (c == nullptr || tile != c->spec.first || c->owner != _current_company) return CMD_ERROR;
		if (kind == CorridorAction::Remove) {
			result = RemoveCorridor(flags, *c);
		} else if (kind == CorridorAction::Assign) {
			if (value >= 8) return CMD_ERROR;
			if (execute) _corridors.sections.at(id).lines ^= 1U << value;
		} else if (kind == CorridorAction::MovePier) {
			auto copy = *c;
			if (!copy.MovePier(settings, value)) return CommandCost(STR_MC_BLOCKED);
			if (execute) _corridors.sections.at(id).piers = std::move(copy.piers);
		} else {
			return CMD_ERROR;
		}
	}
	if (result.Succeeded() && execute) {
		InvalidateWindowData(WindowClass::UndergroundRail, 1);
		MarkWholeScreenDirty();
	}
	return result;
}
