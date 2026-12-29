/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground.h Straight underground rail sections and their derived tile index. */

#ifndef UNDERGROUND_H
#define UNDERGROUND_H

#include <unordered_map>

#include "company_type.h"
#include "map_func.h"
#include "tunnelbridge_cmd.h"

/** Absolute heights in sixteenths of one terrain level, relative to sea level. */
static constexpr int32_t Z16_LEVEL = 16;
static constexpr int32_t UNDERGROUND_MIN_Z = -64 * Z16_LEVEL;
static constexpr int32_t UNDERGROUND_MAX_Z = -Z16_LEVEL;
static constexpr uint8_t UNDERGROUND_PORTAL_BIT = 6; ///< Bit in m5 of rail tunnel tiles. Valid from save version 369.

/** Both ends are inclusive and ordered by tile index. All sections carry conventional rail. */
struct UndergroundSection {
	uint32_t id;
	TileIndex first;
	TileIndex last;
	int32_t z16;
	CompanyID owner;
	bool portals = false; ///< Two one-tile ramps immediately outside the section.

	TileIndex Entry() const { return this->first - TileIndex(this->Step()); }
	TileIndex Exit() const { return this->last + TileIndex(this->Step()); }

	bool AlongX() const { return TileY(this->first) == TileY(this->last); }
	uint Step() const { return this->AlongX() ? 1 : Map::SizeX(); }
	uint Length() const { return (this->last.base() - this->first.base()) / this->Step() + 1; }
	bool IsEnd(TileIndex tile) const { return tile == this->first || tile == this->last; }
	bool ConnectsTo(const UndergroundSection &other) const;
	bool operator==(const UndergroundSection &) const = default;
};

/** Only occupied tiles have an entry. Section IDs and iteration order survive save and load. */
class UndergroundRailMap {
	std::map<uint32_t, UndergroundSection> sections;
	std::unordered_map<TileIndex, std::vector<uint32_t>> by_tile;
	std::unordered_map<TileIndex, uint32_t> portals;
	uint32_t next_id = 1;
	uint32_t tile_count = 0;

	void Insert(const UndergroundSection &section);
	void Erase(uint32_t id);

public:
	static constexpr uint32_t MAX_SECTIONS = 1U << 18;
	static constexpr uint32_t MAX_TILE_REFS = 1U << 20;

	const auto &Sections() const { return this->sections; }
	bool HasRoom(size_t count) const { return count <= MAX_TILE_REFS - this->tile_count; }
	uint32_t NextID() const { return this->next_id; }
	const UndergroundSection *Get(uint32_t id) const;
	std::span<const uint32_t> At(TileIndex tile) const;
	CommandCost Check(const UndergroundSection &section, std::optional<UndergroundMode> mode, TileIndex *obstacle = nullptr) const;
	bool Restore(const UndergroundSection &section);
	bool RestoreNextID(uint32_t id);
	void ChangeOwner(Owner from, Owner to);
	const UndergroundSection *AtPortal(TileIndex tile) const;
	bool HasPortals() const { return !this->portals.empty(); }
	bool CanConnect(const UndergroundSection &section, bool loading) const;
	bool Connect(uint32_t id);
	void RemovePortalPair(TileIndex tile);

	friend CommandCost InstallCorridors(std::span<struct CorridorWork> batch);
	friend CommandCost CmdBuildUndergroundRail(DoCommandFlags, TileIndex, TileIndex, int32_t, UndergroundMode);
	friend CommandCost CmdRemoveUndergroundRail(DoCommandFlags, TileIndex, uint32_t);
};

extern UndergroundRailMap _underground_rail;

#endif /* UNDERGROUND_H */
