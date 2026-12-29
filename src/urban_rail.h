/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file urban_rail.h Underground stations, platform reservations and metro services. */

#ifndef URBAN_RAIL_H
#define URBAN_RAIL_H

#include "underground.h"
#include "station_type.h"
#include "vehicle_type.h"

struct Train;
struct TrackAlignment;

enum class UrbanAspect : uint8_t {
	Clear,
	Approach,
	Reserved,
	Occupied,
	Waiting,
	Group,
	TooLong,
	Deadlock,
};

/** The two bits are the physical halves of the platform, independent of direction. */
struct PlatformRequest {
	uint32_t id;
	uint32_t length;
	bool forward;
	uint32_t group;
	uint32_t priority = 3;
	uint32_t wait = 0;
	uint32_t sectors = 0;
	uint32_t dwell = 0;
	bool arrived = false;
	bool departed = false;
	uint32_t blocker = UINT32_MAX;
	UrbanAspect aspect = UrbanAspect::Waiting;

	uint32_t Rank() const { return this->priority + this->wait / 74; }
};

/** A fleet rotates through the terminal siding. Only one train uses the common line at a time. */
struct MetroLine {
	uint32_t type = 0;
	uint32_t fleet = 1;
	uint32_t interval = 222;
	uint32_t delay = 0;
	uint32_t trips = 0;
	uint32_t phase = 0;
	uint32_t node = 0;
	bool short_turn = false;
	uint32_t Speed() const { return 80 + 40 * this->type; }
};

struct UrbanStation {
	static constexpr uint32_t HALF = 6 * TILE_SIZE;
	static constexpr uint32_t DWELL = 370;
	static constexpr uint32_t MAX_LINES = 2;
	uint32_t block = 0;
	StationID station = StationID::Invalid();
	bool signals = true;
	uint32_t group = UINT32_MAX;
	std::vector<TileIndex> entrances{};
	std::map<uint32_t, PlatformRequest> requests{};
	std::vector<MetroLine> lines{};
	uint32_t running = 0;
	uint32_t progress = 0;
	uint32_t pause = 0;
	uint32_t next_line = 0;
	uint32_t transfers = 0;
	uint32_t onboard = 0;
	bool terminal = false;
	bool hold = false; ///< Finish the current round trip before closing the metro track.

	const UndergroundSection &Section() const { return *_underground_rail.Get(this->block); }
	TileIndex Centre() const;
	uint32_t Span() const;
	uint32_t Position(const Train &train) const;
	const PlatformRequest *Occupant(uint32_t sector) const;
	void Dispatch();
	void CheckCycles();
	void TickMetro();
	uint32_t MetroPosition() const;
	bool ValidPlatform(const TrackAlignment *piece) const;
};

extern std::map<uint32_t, UrbanStation> _urban_stations;

UrbanStation *UrbanAt(uint32_t block);
UrbanStation *UrbanAtPortal(TileIndex tile);
void UrbanRailTick();
void RemoveUrbanOwner(Owner owner);
StringID UrbanEntryError(const Train &train, TileIndex portal);
bool AdmitUrbanTrain(Train &train, TileIndex portal);
bool UrbanTrainStop(Train *train);
bool TurnAtUrbanStation(const Train *train);
int UrbanTrainSpeed(const Train *train);
bool AtUrbanStation(const Vehicle *front, StationID station);
CommandCost CreateUrbanStation(DoCommandFlags flags, TileIndex centre, Station *&station);
void UpdateUrbanCatchment(Station &station);
void RestoreUrbanSpread(Station &station);
#endif /* URBAN_RAIL_H */
