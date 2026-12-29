/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground.cpp Construction, validation and removal of underground rail. */

#include "stdafx.h"
#include "investment.h"
#include "corridor.h"
#include "urban_rail.h"
#include "alignment.h"
#include "underground.h"
#include "command_func.h"
#include "company_base.h"
#include "company_func.h"
#include "gfx_func.h"
#include "landscape_cmd.h"
#include "rail.h"
#include "tunnelbridge_map.h"
#include "tile_map.h"
#include "window_func.h"

#include "table/strings.h"

#include "safeguards.h"

UndergroundRailMap _underground_rail;

/** Only an end-to-end continuation can carry traffic between sections. */
bool UndergroundSection::ConnectsTo(const UndergroundSection &other) const
{
	return this->z16 == other.z16 && this->owner == other.owner && this->AlongX() == other.AlongX() &&
			(this->first == other.last || this->last == other.first);
}

const UndergroundSection *UndergroundRailMap::Get(uint32_t id) const
{
	auto it = this->sections.find(id);
	return it == this->sections.end() ? nullptr : &it->second;
}

std::span<const uint32_t> UndergroundRailMap::At(TileIndex tile) const
{
	auto it = this->by_tile.find(tile);
	if (it == this->by_tile.end()) return {};
	return it->second;
}

/**
 * Check the complete footprint before changing any tile. During load there is no
 * construction tool. The remaining geometry determines all legal contacts.
 */
CommandCost UndergroundRailMap::Check(const UndergroundSection &section, std::optional<UndergroundMode> mode, TileIndex *obstacle) const
{
	if (obstacle != nullptr) *obstacle = INVALID_TILE;
	if (!Company::IsValidID(section.owner) || (mode && *mode > UndergroundMode::Cross)) return CMD_ERROR;
	if (mode && !HasRailTypeAvail(section.owner, RAILTYPE_RAIL)) return CommandCost(STR_ERROR_INCOMPATIBLE_RAIL_TYPES);
	if (section.z16 < UNDERGROUND_MIN_Z || section.z16 > UNDERGROUND_MAX_Z) return CMD_ERROR;
	if (!IsValidTile(section.first) || !IsValidTile(section.last) || section.first >= section.last ||
			(!section.AlongX() && TileX(section.first) != TileX(section.last))) {
		return CommandCost(STR_UNDERGROUND_GEOMETRY);
	}
	if (this->sections.size() >= MAX_SECTIONS || section.Length() > MAX_TILE_REFS - this->tile_count || section.id == UINT32_MAX) {
		return CommandCost(STR_UNDERGROUND_LIMIT);
	}

	const bool allow_join = !mode || *mode == UndergroundMode::Join;
	const bool allow_cross = !mode || *mode == UndergroundMode::Cross;
	bool contact = false;
	for (TileIndex tile = section.first; tile <= section.last; tile += section.Step()) {
		if (!IsValidTile(tile)) return CMD_ERROR;
		if (mode && ReservedSpace(tile, section.z16, section.z16)) return CommandCost(STR_IP_SPACE);
		if ((section.z16 > -2 * Z16_LEVEL && this->AtPortal(tile) != nullptr) || (mode && _alignments.Obstructs(tile, section.z16))) {
			if (obstacle != nullptr) *obstacle = tile;
			return CommandCost(STR_UNDERGROUND_COLLISION);
		}
		for (uint32_t id : this->At(tile)) {
			const auto &other = this->sections.at(id);
			if (std::abs(section.z16 - other.z16) >= Z16_LEVEL) continue;
			bool join = section.ConnectsTo(other);
			bool cross = section.owner == other.owner && section.z16 == other.z16 && section.AlongX() != other.AlongX() &&
					!section.IsEnd(tile) && !other.IsEnd(tile);
			if (!other.portals && ((join && allow_join) || (cross && allow_cross))) {
				contact = true;
				continue;
			}
			if (obstacle != nullptr) *obstacle = tile;
			return CommandCost(STR_UNDERGROUND_COLLISION);
		}
	}
	if (!mode) return CommandCost();
	if (!contact && mode == UndergroundMode::Join) return CommandCost(STR_UNDERGROUND_JOIN_ERROR);
	if (!contact && mode == UndergroundMode::Cross) return CommandCost(STR_UNDERGROUND_CROSS_ERROR);
	return CommandCost(ExpensesType::Construction, section.Length() * (_price[Price::BuildTunnel] + RailBuildCost(RAILTYPE_RAIL)));
}

void UndergroundRailMap::Insert(const UndergroundSection &section)
{
	this->sections.emplace(section.id, section);
	this->next_id = section.id + 1;
	this->tile_count += section.Length();
	for (TileIndex tile = section.first; tile <= section.last; tile += section.Step()) {
		this->by_tile[tile].push_back(section.id);
	}
}

void UndergroundRailMap::Erase(uint32_t id)
{
	const auto &section = this->sections.at(id);
	for (TileIndex tile = section.first; tile <= section.last; tile += section.Step()) {
		auto it = this->by_tile.find(tile);
		std::erase(it->second, id);
		if (it->second.empty()) this->by_tile.erase(it);
	}
	this->tile_count -= section.Length();
	this->sections.erase(id);
}

/** Load in ascending ID order. Gaps are sections removed before the save. */
bool UndergroundRailMap::Restore(const UndergroundSection &section)
{
	if (section.id < this->next_id || this->Check(section, std::nullopt).Failed()) return false;
	this->Insert(section);
	return true;
}

bool UndergroundRailMap::RestoreNextID(uint32_t id)
{
	if (id < this->next_id) return false;
	this->next_id = id;
	return true;
}

const UndergroundSection *UndergroundRailMap::AtPortal(TileIndex tile) const
{
	auto it = this->portals.find(tile);
	return it == this->portals.end() ? nullptr : this->Get(it->second);
}

/** A ramp descends one level. Keep the whole block free of other contacts until junctions have routing support. */
bool UndergroundRailMap::CanConnect(const UndergroundSection &section, bool loading) const
{
	if (section.portals || section.z16 != UNDERGROUND_MAX_Z || (!loading && UrbanAt(section.id) != nullptr)) return false;
	if (section.AlongX()) {
		if (TileX(section.first) == 0 || TileX(section.last) >= Map::MaxX()) return false;
	} else if (TileY(section.first) == 0 || TileY(section.last) >= Map::MaxY()) {
		return false;
	}
	for (TileIndex tile = section.Entry(); tile <= section.Exit(); tile += section.Step()) {
		if (!IsValidTile(tile) || this->AtPortal(tile) != nullptr) return false;
		for (uint32_t id : this->At(tile)) {
			if (id != section.id && this->Get(id)->z16 > -2 * Z16_LEVEL) return false;
		}
	}
	for (TileIndex tile : {section.Entry(), section.Exit()}) {
		if (GetTileZ(tile) != 0 || GetTileSlope(tile) != SLOPE_FLAT) return false;
		if (loading) {
			if (!IsTunnelTile(tile) || !HasBit(Tile(tile).m5(), UNDERGROUND_PORTAL_BIT) || GetTunnelBridgeTransportType(tile) != TransportType::Rail) return false;
			if (GetRailType(tile) != RAILTYPE_RAIL || !IsTileOwner(tile, section.owner)) return false;
			if (GetTunnelBridgeDirection(tile) != DiagdirBetweenTiles(tile, tile == section.Entry() ? section.first : section.last)) return false;
		} else if (!IsTileType(tile, TileType::Clear) || IsBridgeAbove(tile) || _alignments.Obstructs(tile, 0) || _alignments.Obstructs(tile, -Z16_LEVEL)) {
			return false;
		}
	}
	return true;
}

/** Derive both portal references from a validated section. */
bool UndergroundRailMap::Connect(uint32_t id)
{
	auto *section = this->Get(id);
	if (section == nullptr || !this->CanConnect(*section, true)) return false;
	this->sections.at(id).portals = true;
	this->portals.emplace(section->Entry(), id);
	this->portals.emplace(section->Exit(), id);
	return true;
}

/** Called by normal tunnel removal once the occupancy check has passed. */
void UndergroundRailMap::RemovePortalPair(TileIndex tile)
{
	const auto *section = this->AtPortal(tile);
	if (section == nullptr) return;
	DetachCorridor(section->first, section->z16 / Z16_LEVEL);
	_alignments.RemoveBlock(section->id);
	this->portals.erase(section->Entry());
	this->portals.erase(section->Exit());
	this->Erase(section->id);
	InvalidateWindowData(WindowClass::UndergroundRail, 0);
	MarkWholeScreenDirty();
}

void UndergroundRailMap::ChangeOwner(Owner from, Owner to)
{
	for (auto it = this->sections.begin(); it != this->sections.end();) {
		auto &section = (it++)->second;
		if (section.owner != from) continue;
		if (to == INVALID_OWNER) {
			this->Erase(section.id);
		} else {
			section.owner = to;
		}
	}
}

CommandCost CmdBuildUndergroundRail(DoCommandFlags flags, TileIndex start, TileIndex end, int32_t z16, UndergroundMode mode)
{
	UndergroundSection section{_underground_rail.NextID(), std::min(start, end), std::max(start, end), z16, _current_company};
	CommandCost cost = _underground_rail.Check(section, mode);
	if (cost.Succeeded() && flags.Test(DoCommandFlag::Execute)) {
		_underground_rail.Insert(section);
		InvalidateWindowData(WindowClass::UndergroundRail, 0);
		MarkWholeScreenDirty();
	}
	return cost;
}

CommandCost CmdRemoveUndergroundRail(DoCommandFlags flags, TileIndex start, uint32_t id)
{
	const auto *section = _underground_rail.Get(id);
	if (section == nullptr || start != section->first) return CommandCost(STR_ERROR_THERE_IS_NO_RAILROAD_TRACK);
	CommandCost permission = CheckOwnership(section->owner);
	if (permission.Failed()) return permission;

	if (UrbanAt(id) != nullptr) return CommandCost(STR_URBAN_BUSY);
	if (section->portals) return Command<Commands::LandscapeClear>::Do(flags, section->Entry());

	CommandCost cost(ExpensesType::Construction, section->Length() * (_price[Price::ClearTunnel] + RailClearCost(RAILTYPE_RAIL)));
	if (flags.Test(DoCommandFlag::Execute)) {
		DetachCorridor(section->first, section->z16 / Z16_LEVEL);
		_underground_rail.Erase(id);
		InvalidateWindowData(WindowClass::UndergroundRail, 0);
		MarkWholeScreenDirty();
	}
	return cost;
}
