/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file corridor.h Main line construction, cross sections and movable spans. */

#ifndef CORRIDOR_H
#define CORRIDOR_H

#include "underground.h"
#include "track_type.h"
#include "zoom_type.h"

enum class CorridorAction : uint8_t {
	Build,
	Remove,
	Assign,
	MovePier,
	Lift
};

/** Distance and lateral offset are in tiles. Heading 0 is +X, 2 is +Y.
 * A positive offset is on the right of the directed axis in map coordinates. */
struct RailAxis {
	TileIndex anchor;
	uint heading;
	TileIndex At(int distance, int offset = 0) const;
};

struct CorridorSpec {
	TileIndex first = INVALID_TILE;
	TileIndex last = INVALID_TILE;
	uint8_t in = 2;
	uint8_t out = 2;
	uint8_t group = 2;
	uint8_t gap = 0;
	int level = 0;
	uint8_t span = 6;
	bool loop = false;
	bool signals = true;
	bool road = false;

	uint32_t Pack() const;
	static CorridorSpec Unpack(TileIndex first, TileIndex last, uint32_t bits);
	/** In MAIN and project records only, level zero means follow terrain. */
	int Height16(TileIndex tile) const;
	bool AlongX() const { return TileY(this->first) == TileY(this->last); }
	uint Length() const { return DistanceManhattan(this->first, this->last) + 1; }
	uint Width() const { return std::max(this->in, this->out) + this->loop; }
	uint Offset(uint lane) const { return lane + lane / this->group * this->gap; }
	TileIndex At(uint distance, uint offset = 0) const;
};

struct Corridor {
	CorridorSpec spec;
	CompanyID owner;
	uint32_t id = 0;
	uint32_t lines = 0; ///< Membership bits. One structure can carry several named main lines.
	std::map<TileIndex, TrackBits> tracks{};
	std::vector<TileIndex> signals{};
	std::vector<uint32_t> piers{};
	uint32_t tunnel = 0; ///< First of a consecutive group of underground section IDs.
	Money track_cost = 0;
	Money civil_cost = 0;
	Money Cost() const { return this->track_cost + this->civil_cost; }
	bool PierAt(TileIndex tile) const;
	bool Layout();
	bool CanSupport(uint distance, TileIndex *conflict = nullptr) const;
	bool MovePier(uint from, uint to);
};

struct CorridorMap {
	std::map<uint32_t, Corridor> sections;
	std::unordered_map<TileIndex, std::vector<uint32_t>> by_tile;
	uint32_t next = 1;
	uint32_t cells = 0;
	static constexpr uint32_t MAX_CELLS = 1U << 20;
	const Corridor *Get(uint32_t id) const;
	std::span<const uint32_t> At(TileIndex tile) const;
	void Insert(Corridor section);
	void Erase(uint32_t id);
	void ChangeOwner(Owner from, Owner to);
	Money Total(Owner owner, uint32_t lines, uint &length, uint &count) const;
};

extern CorridorMap _corridors;
/** One native command in a quoted construction unit. A corner is a single rail operation. */
struct RailOperation {
	enum class Kind {
		Rail,
		Signal,
		Tunnel
	};
	Kind kind;
	TileIndex tile;
	Track track = Track::Invalid;
	TileIndex end = INVALID_TILE;
	int z16 = 0;
	Money price = 0;
	CommandCost Run(DoCommandFlags flags) const;
	CommandCost Quote(TrackBits previous = {});
};

struct CorridorWork {
	Corridor section;
	std::vector<RailOperation> operations{};
};

extern bool _installing_corridor;
CommandCost PlanCorridor(Corridor &section, TileIndex &error, std::vector<RailOperation> *operations = nullptr);
CommandCost InstallCorridors(std::span<CorridorWork> batch);
bool MatchesSurfaceTrack(TileIndex tile, CompanyID owner, TrackBits tracks);
enum class SpaceUse {
	Alignment,
	Route,
	Pier
};
struct SpaceConflict {
	TileIndex tile;
	StringID reason;
};
std::optional<SpaceConflict> CheckRailSpace(TileIndex tile, int low, int high, SpaceUse use, uint32_t own = 0);
bool CorridorOccupied(TileIndex tile, int low, int high);
void DetachCorridor(TileIndex tile, int level);
bool CorridorPier(TileIndex tile);
bool AllowsHouseHeight(TileIndex tile, int height);
int HouseClearance(TileIndex tile, uint16_t house);
void ShowCorridorWindow();
void DrawCorridors(ZoomLevel zoom);

enum class LiftPhase : uint8_t {
	Closed,
	Drain,
	Opening,
	Open,
	Closing
};
struct LiftBridge {
	TileIndex tile;
	TileIndex north;
	TileIndex south;
	LiftPhase phase = LiftPhase::Closed;
	uint32_t ticks = 0;
	static constexpr uint32_t LIFT_TICKS = 48;
	void Advance(bool request, bool clear, bool passing);
	bool Valid() const;
};
extern std::map<TileIndex, LiftBridge> _lift_bridges;
bool WaitForLift(TileIndex tile);
bool LiftBlocksLand(TileIndex end);
void TickLiftBridges();
#endif /* CORRIDOR_H */
