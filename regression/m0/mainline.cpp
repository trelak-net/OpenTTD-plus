/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mainline.cpp Main line transitions, stacked decks and a navigable crossing. */

#include "stdafx.h"
#include "probe.h"
#include "corridor.h"
#include "command_func.h"
#include "company_base.h"
#include "engine_base.h"
#include "engine_func.h"
#include "openttd.h"
#include "order_cmd.h"
#include "rail_map.h"
#include "rail_cmd.h"
#include "road_cmd.h"
#include "road_map.h"
#include "saveload/saveload_func.h"
#include "ship.h"
#include "tile_cmd.h"
#include "station_map.h"
#include "vehicle_cmd.h"
#include "viewport_func.h"
#include "water_cmd.h"
#include "waypoint_cmd.h"
#include "safeguards.h"

using MainCommand = Command<Commands::ManageCorridor>;

static bool Change(const CorridorSpec &s, CorridorAction action = CorridorAction::Build, uint32_t id = 0, uint32_t value = 0)
{
	return MainCommand::Post(s.first, s.last, s.Pack(), id, to_underlying(action), value);
}

void CheckCrossings(std::string_view mode, const std::string &input, const std::string &output)
{
	LoadGame(input);
	auto *company = Company::Get(_current_company);
	const bool create = mode == "m4-cross-create";
	const bool end = mode == "m4-cross-end";
	const auto rail = company->infrastructure.rail[RAILTYPE_RAIL];
	const auto road = company->infrastructure.road[ROADTYPE_ROAD];
	for (bool x : {true, false}) {
		CorridorSpec s{x ? TileXY(12, 12) : TileXY(22, 18), x ? TileXY(24, 12) : TileXY(22, 30)};
		s.in = s.out = 1;
		const auto t = s.At(6);
		const auto axis = x ? Axis::Y : Axis::X;
		const auto track = x ? Track::X : Track::Y;
		if (end) {
			Require(_corridors.At(t).empty() && (x ? IsTileType(t, TileType::Clear) : IsNormalRoadTile(t)), "Detached crossing");
			continue;
		}
		if (create) {
			Require(Change(s), "Surface section");
			Require(Command<Commands::BuildRoad>::Post(t, AxisToRoadBits(axis), ROADTYPE_ROAD, DisallowedRoadDirections{}, TownID::Invalid()), "Crossing");
		}
		Require(IsLevelCrossingTile(t) && GetCrossingRailTrack(t) == track && GetCrossingRoadAxis(t) == axis && _corridors.At(t).size() == 1, "Lost crossing");
		const auto id = _corridors.At(t).front();
		Require(Command<Commands::RemoveRail>::Do(DoCommandFlag::QueryCost, t, track).Succeeded() && _corridors.Get(id), "Query detached section");
		if (create) continue;
		if (x) {
			Require(Command<Commands::RemoveRoadLong>::Post(t, t, ROADTYPE_ROAD, axis, false, true) && IsPlainRailTile(t) && _corridors.Get(id), "Road removal");
			Require(Command<Commands::RemoveRail>::Post(t, track), "Manual track removal");
		} else {
			Require(Change(s, CorridorAction::Remove, id) && IsNormalRoadTile(t), "Unsafe section removal");
		}
		Require(!_corridors.Get(id), "Stale section");
	}
	if (end) return;
	if (create) {
		Require(company->infrastructure.rail[RAILTYPE_RAIL] == rail + 24 + 2 * LEVELCROSSING_TRACKBIT_FACTOR && company->infrastructure.road[ROADTYPE_ROAD] == road + 4, "Infrastructure charge");
	} else {
		Require(company->infrastructure.rail[RAILTYPE_RAIL] + 12 + 2 * LEVELCROSSING_TRACKBIT_FACTOR == rail && company->infrastructure.road[ROADTYPE_ROAD] + 2 == road, "Infrastructure removal");
	}
	_savegame_format = "none";
	SaveCopy(output);
	if (create) {
		const TileIndex tile = TileXY(18, 12);
		SetTileOwner(tile, OWNER_NONE);
		SaveCopy(output + ".owner");
		SetTileOwner(tile, _current_company);
		MakeRoadCrossing(tile, _current_company, OWNER_NONE, _current_company, Axis::X, RAILTYPE_RAIL, ROADTYPE_ROAD, INVALID_ROADTYPE, TownID::Invalid());
		SaveCopy(output + ".axis");
		MakeRoadNormal(tile, AxisToRoadBits(Axis::Y), ROADTYPE_ROAD, INVALID_ROADTYPE, TownID::Invalid(), _current_company, OWNER_NONE);
		SaveCopy(output + ".missing");
	}
}

static void Transitions()
{
	CorridorSpec s{TileXY(10, 8), TileXY(52, 8)};
	s.gap = 1;
	auto *company = Company::Get(_current_company);
	const auto available = company->clear_limit;
	company->clear_limit = 1U << 16;
	Require(!Change(s) && _corridors.sections.empty() && IsTileType(s.first, TileType::Clear), "Partial construction at clearing limit");
	company->clear_limit = UINT32_MAX;
	uint count = 0;
	for (s.in = 1; s.in <= 8; ++s.in) {
		for (s.out = 1; s.out <= 8; ++s.out) {
			if (s.in == s.out) continue;
			const auto id = _corridors.next;
			Require(Change(s), "Transition");
			const auto &c = _corridors.sections.at(id);
			for (const auto &[tile, bits] : c.tracks) Require(IsPlainRailTile(tile) && GetTrackBits(tile) == bits, "Missing turnout");
			for (auto signal : c.signals) Require(HasSignals(signal), "Missing signal");
			Require(Change(s, CorridorAction::Remove, id) && _corridors.sections.empty(), "Transition removal");
			++count;
		}
	}
	company->clear_limit = available;
	Require(count == 56, "Incomplete transition matrix");
	s.in = s.out = 8;
	s.level = -4;
	TileIndex conflict;
	Corridor shared{s, _current_company};
	Require(PlanCorridor(shared, conflict).Succeeded(), "Shared tunnel");
	s.group = 1;
	Corridor separate{s, _current_company};
	Require(PlanCorridor(separate, conflict).Succeeded() && separate.civil_cost > shared.civil_cost && separate.track_cost == shared.track_cost, "Discount on equipment");
	s.group = 2;
	Require(Change(s), "Build four tunnel pairs");
	Require(!Change(s), "Duplicate tunnel");
	Require(Change(s, CorridorAction::Assign, _corridors.next - 1, 1), "Shared main line");
	uint length, sections;
	auto total = _corridors.Total(_current_company, 3, length, sections);
	Require(total == _corridors.Total(_current_company, 1, length, sections) && sections == 1 && length == 43, "Double charged tunnel");
	fmt::print("T16 transitions={} shared={} separate={}\n", count, shared.civil_cost.base(), separate.civil_cost.base());
}

static void BuildDecks()
{
	CorridorSpec lower{TileXY(17, 21), TileXY(49, 21)};
	lower.level = 3;
	const auto id = _corridors.next;
	Require(Change(lower), "Elevated railway");
	auto &c = _corridors.sections.at(id);
	auto move = [&](uint from, uint to) { return MainCommand::Post(lower.first, lower.last, from, id, to_underlying(CorridorAction::MovePier), to); };
	Require(!move(5, 8) && move(5, 6) && move(6, 5), "Pier spacing");
	Require(AllowsHouseHeight(lower.At(1), 2) && !AllowsHouseHeight(lower.At(1), 3) && !AllowsHouseHeight(lower.At(5), 1), "Height clearance");
	auto upper = lower;
	upper.level = 5;
	upper.road = true;
	Require(Change(upper), "Road deck");
	Require(c.piers == _corridors.sections.at(id + 1).piers && !move(5, 6) && !Change(lower, CorridorAction::Remove, id), "Shared supports");
	CorridorSpec s{TileXY(15, 13), TileXY(49, 13)};
	s.in = 2;
	s.out = 8;
	s.group = 2;
	Require(Change(s), "Eight-track fan");
	CorridorSpec loop{TileXY(15, 10), TileXY(49, 10)};
	loop.loop = true;
	Require(Change(loop), "Passing loop");
	Require(!Change(loop), "Overlapping track");
}

static void Waterway()
{
	/* A branch on the north bank feeds an aqueduct across a valley. */
	for (uint x = 8; x <= 16; ++x) {
		for (uint y = 24; y <= 49; ++y) {
			if (y <= 30 || y >= 37) SetTileHeight(TileXY(x, y), 1);
		}
	}
	auto water = [](uint x, uint y) { return TileXY(x, y); };
	using Canal = Command<Commands::BuildCanal>;
	Require(Canal::Post(water(12, 29), water(12, 25), WaterClass::Canal, false), "North reach");
	Require(Canal::Post(water(11, 28), water(9, 28), WaterClass::Canal, false), "Canal branch");
	Require(Canal::Post(water(12, 47), water(12, 37), WaterClass::Canal, false), "South reach");
	Require(Command<Commands::BuildBridge>::Post(water(12, 36), water(12, 30), TransportType::Water, 0, RAILTYPE_RAIL, INVALID_ROADTYPE), "Aqueduct");
	Require(Command<Commands::BuildBridge>::Post(water(13, 41), water(11, 41), TransportType::Rail, 0, RAILTYPE_RAIL, INVALID_ROADTYPE), "Rail bridge");
	Require(MainCommand::Post(water(12, 41), water(12, 41), 0, 0, to_underlying(CorridorAction::Lift), 0), "Movable span");
	auto depot = water(12, 25);
	Require(Command<Commands::BuildShipDepot>::Post(depot, Axis::Y), "Ship depot");
	for (const Engine *engine : Engine::IterateType(VehicleType::Ship)) {
		if (!IsEngineBuildable(engine->index, VehicleType::Ship, _local_company)) continue;
		Require(Command<Commands::BuildVehicle>::Post(depot, engine->index, true, INVALID_CARGO, ClientID::Invalid), "Build ship");
		break;
	}
	Require(Ship::GetNumItems() > 0, "No ship");
	auto *ship = *Ship::Iterate().begin();
	for (auto tile : {water(12, 46), water(12, 27)}) {
		Require(Command<Commands::BuildBuoy>::Post(tile), "Buoy");
		Order order;
		order.MakeGoToWaypoint(GetStationIndex(tile));
		Require(Command<Commands::InsertOrder>::Post(depot, ship->index, ship->GetNumOrders(), order), "Ship order");
	}
	Require(Command<Commands::StartStopVehicle>::Post(depot, ship->index, true), "Start ship");
}

void CheckMainLine(const std::string &input, const std::string &output)
{
	LoadGame(input);
	if (!output.empty()) {
		Company::Get(_current_company)->money = 50000000;
		ScrollMainWindowToTile(TileXY(32, 18), true);
		_savegame_format = "none";
		SaveCopy(output + ".before.sav");
		Transitions();
		BuildDecks();
		Waterway();
		bool aqueduct = false;
		for (uint i = 0; i < 5000; ++i) {
			StateGameLoop();
			if ((*Ship::Iterate().begin())->state == Track::Wormhole) aqueduct = true;
			const auto &lift = _lift_bridges.begin()->second;
			if (lift.phase != LiftPhase::Opening || lift.ticks != 24) continue;
			Require(aqueduct, "Ship bypassed aqueduct");
			ScrollMainWindowToTile(TileXY(32, 18), true);
			_savegame_format = "none";
			SaveCopy(output);
			break;
		}
	}
	Require(_corridors.sections.size() == 5 && _lift_bridges.size() == 1, "Missing main line");
	const auto &lift = _lift_bridges.begin()->second;
	Require(lift.phase == LiftPhase::Opening && lift.ticks == 24, "Lost opening phase");
	bool crossed = false;
	for (uint i = 0; i < 1000; ++i) {
		for (auto end : {lift.north, lift.south}) {
			auto status = GetTileTrackStatus(end, TransportType::Rail, RoadTramType::Invalid);
			Require(status.signals.Any() == (lift.phase != LiftPhase::Closed), "Bridge approach signal");
		}
		if (lift.phase == LiftPhase::Closed) {
			Require(crossed && !LiftBlocksLand(lift.north), "Early release");
			fmt::print("T15 ship passed and bridge closed at +{}\n", i);
			return;
		}
		Require(LiftBlocksLand(lift.north) && LiftBlocksLand(lift.south), "Green approach");
		StateGameLoop();
		if ((*Ship::Iterate().begin())->tile == lift.tile) {
			Require(lift.phase == LiftPhase::Open, "Ship on closed span");
			crossed = true;
		}
	}
	Require(false, "Bridge stayed open");
}
