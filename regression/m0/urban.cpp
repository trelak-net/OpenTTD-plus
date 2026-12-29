/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file urban.cpp Underground platform, signals and metro acceptance tests. */

#include "stdafx.h"
#include "probe.h"
#include "urban_rail.h"
#include "alignment.h"
#include "cargotype.h"
#include "town.h"
#include "pathfinder/follow_track.hpp"
#include "command_func.h"
#include "company_base.h"
#include "openttd.h"
#include "order_cmd.h"
#include "rail_cmd.h"
#include "station_cmd.h"
#include "saveload/saveload_func.h"
#include "station_base.h"
#include "station_map.h"
#include "timer/timer_game_tick.h"
#include "train.h"
#include "vehicle_cmd.h"
#include "viewport_func.h"

#include "table/strings.h"
#include "safeguards.h"

static bool Change(uint32_t id, UrbanAction action, uint32_t value = 0, uint32_t option = 0, TileIndex tile = INVALID_TILE)
{
	if (tile == INVALID_TILE) tile = _underground_rail.Get(id)->first;
	return Command<Commands::ManageUrbanRail>::Post(tile, id, to_underlying(action), value, option);
}

static void CheckSignals()
{
	UrbanStation hub;
	auto &q = hub.requests;
	q.emplace(5, PlatformRequest{5, 120, true, 1, 1});
	q.emplace(4, PlatformRequest{4, 120, false, 2, 5});
	hub.Dispatch();
	Require(q.at(4).sectors == 3 && q.at(5).blocker == 4, "Priority");
	for (int tick = 0; tick < 400; ++tick) hub.Dispatch();
	Require(q.at(5).Rank() > 5 && q.at(4).sectors == 3, "Preempted reservation");
	q.erase(4);
	q.emplace(6, PlatformRequest{6, 24, true, 2, 5});
	hub.Dispatch();
	Require(q.at(5).sectors == 3 && q.at(6).blocker == 5, "Ageing");
	q.erase(5);
	hub.group = 1;
	hub.Dispatch();
	Require(q.at(6).aspect == UrbanAspect::Group && q.at(6).sectors == 0, "Group filter");
	hub.group = UINT32_MAX;
	q.clear();
	hub.terminal = true;
	q.emplace(1, PlatformRequest{1, 24, true, 1});
	q.emplace(2, PlatformRequest{2, 24, false, 1});
	hub.Dispatch();
	q.emplace(3, PlatformRequest{3, 112, true, 1, 5});
	hub.Dispatch();
	Require(q.at(1).sectors == 1 && q.at(2).sectors == 2 && q.at(3).aspect == UrbanAspect::Waiting, "Sector queue");
	q.erase(1);
	hub.Dispatch();
	Require(q.at(3).sectors == 0, "Long train entered occupied platform");
	q.erase(2);
	hub.Dispatch();
	Require(q.at(3).sectors == 3, "Long train did not lock both halves");
	q.clear();
	q.emplace(1, PlatformRequest{1, 20, true, 1});
	q.emplace(2, PlatformRequest{2, 20, true, 1});
	q.emplace(3, PlatformRequest{3, 20, true, 1});
	q.at(1).blocker = 2;
	q.at(2).blocker = 3;
	hub.CheckCycles();
	Require(q.at(1).aspect == UrbanAspect::Waiting, "False deadlock");
	q.at(3).blocker = 2;
	hub.CheckCycles();
	Require(q.at(1).aspect != UrbanAspect::Deadlock && q.at(2).aspect == UrbanAspect::Deadlock && q.at(3).aspect == UrbanAspect::Deadlock, "Wrong cycle");
}

static void CheckCoverage(const Station &st)
{
	uint count = 0;
	for (auto tile : st.catchment_tiles) {
		Require(DistanceMax(tile, TileXY(31, 33)) <= st.GetCatchmentRadius() || DistanceMax(tile, TileXY(33, 33)) <= st.GetCatchmentRadius(), "Unexpected catchment tile");
		++count;
	}
	const uint side = 2 * st.GetCatchmentRadius() + 1;
	Require(count == side * (side + 2), "Overlapping catchment counted twice");
}

static Train *Shuttle(bool east, uint cars = 3, StationID target = StationID::Invalid())
{
	auto depot = TileXY(east ? 57 : 6, 33);
	auto station = TileXY(east ? 50 : 10, 33);
	Require(Command<Commands::BuildRailDepot>::Post(depot, RAILTYPE_RAIL, east ? DiagDirection::NE : DiagDirection::SW), "Build shuttle depot");
	Require(Command<Commands::BuildRailStation>::Post(station, RAILTYPE_RAIL, Axis::X, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Surface terminal");
	auto *source = Station::Get(GetStationIndex(station));
	const auto cargo = GetCargoTypeByLabel(CT_PASSENGERS);
	Require(CargoPacket::CanAllocateItem(), "Passenger storage");
	source->goods[cargo].GetOrCreateData().cargo.Append(CargoPacket::Create(source->index, 12, Source{source->town->index, SourceType::Town}), StationID::Invalid());
	for (uint x = east ? 46 : 7; x < (east ? 57 : 19); ++x) {
		if (x >= TileX(station) && x < TileX(station) + 4) continue;
		Require(Command<Commands::BuildRail>::Post(TileXY(x, 33), RAILTYPE_RAIL, Track::X, false), "Shuttle approach");
	}
	for (uint i = 1; i <= cars; ++i) {
		const uint16_t engine = i == cars ? 8 : 27;
		Require(Command<Commands::BuildVehicle>::Post(depot, EngineID(engine), true, INVALID_CARGO, ClientID::Invalid), "Second train");
	}
	Train *train = nullptr;
	for (Train *t : Train::Iterate()) {
		if (t->IsFrontEngine() && t->tile == depot) train = t;
	}
	Require(train != nullptr && train->IsFrontEngine(), "Second engine");
	if (target == StationID::Invalid()) target = _urban_stations.at(1).station;
	for (auto id : {GetStationIndex(station), target}) {
		if (cars > 3 && id != target) continue;
		Order order;
		order.MakeGoToStation(id);
		if (id == target && id != _urban_stations.at(1).station) order.SetNonStopType(OrderNonStopFlag::NonStop);
		if (id == _urban_stations.at(1).station) {
			order.SetUnloadType(OrderUnloadType::Transfer);
			order.SetLoadType(OrderLoadType::NoLoad);
		}
		Require(Command<Commands::InsertOrder>::Post(depot, train->index, train->GetNumOrders(), order), "Second service");
	}
	Require(Command<Commands::StartStopVehicle>::Post(depot, train->index, true), "Start second train");
	return train;
}

/** Early M1.1 fixtures put the entire map at sea level. Give these copies the
 * same dry rim as m11-create before running a multi-year train simulation. */
static void LoadCityFixture(const std::string &input)
{
	LoadGame(input);
	Require(Map::SizeX() == 64 && Map::SizeY() == 64 && _urban_stations.empty(), "Expected the M1.1 test town");
	for (uint y = 0; y < 64; ++y) {
		for (uint x = 0; x < 64; ++x) {
			if (x < 5 || x >= 59 || y < 5 || y >= 59) SetTileHeight(TileXY(x, y), 1);
		}
	}
}

/** Use the sole route on the map. The same consists run from each end. */
static void CheckLength(const std::string &input, const std::string &output)
{
	for (uint cars : {25, 24}) {
		for (bool terminal : {false, true}) {
			for (bool stop : {true, false}) {
				for (bool east : {false, true}) {
					LoadCityFixture(input);
					_settings_game.vehicle.max_train_length = 30;
					Company::Get(_current_company)->money = 5000000;
					Require(Command<Commands::BuildUndergroundPortals>::Post(TileXY(20, 33), 1) && Change(1, UrbanAction::Station, 1, 1), "Length fixture");
					auto &hub = _urban_stations.at(1);
					if (terminal) Require(Change(1, UrbanAction::ShortTurn, 1), "Terminal fixture");
					for (uint x = 2; x <= 62; ++x) {
						for (uint y : {33, 34}) SetTileHeight(TileXY(x, y), 0);
					}
					const auto destination = TileXY(east ? 3 : 57, 33);
					Require(Command<Commands::BuildRailStation>::Post(destination, RAILTYPE_RAIL, Axis::X, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Through destination");
					for (uint x = east ? 7 : 46; x < (east ? 19 : 57); ++x) Require(Command<Commands::BuildRail>::Post(TileXY(x, 33), RAILTYPE_RAIL, Track::X, false), "Exit");
					auto *train = Shuttle(east, cars, stop ? hub.station : GetStationIndex(destination));
					const auto train_id = train->index;
					const bool denied = stop ? cars > 24 : terminal;
					fmt::print(stderr, "length={} terminal={} stop={} east={}\n", train->gcache.cached_total_length, terminal, stop, east);
					Require(train->gcache.cached_total_length == cars * 8, "Unexpected train length");
					bool inside = false, arrived = false, completed = false, saved = false;
					for (int tick = 0; tick < 6500; ++tick) {
						StateGameLoop();
						Require(Train::GetIfValid(train_id) == train, "Lost length test train");
						if (train->GetMovingFront()->track == Track::Wormhole) {
							Require(!denied, "Impossible order entered tunnel");
							if (cars > 24) {
								Require(hub.Occupant(3) && hub.Occupant(3)->sectors == 3, "Missing transit protection");
								if (!east && !inside) {
									/* Recreate the M6 wait just beyond the entry. */
									_savegame_format = "none";
									auto &booking = hub.requests.at(train->index.base());
									booking.sectors = 0;
									SaveCopy(output + ".waiting");
									Order current;
									current.AssignOrder(train->current_order);
									train->current_order.MakeGoToStation(hub.station);
									auto *order = train->GetOrder(train->cur_real_order_index);
									order->AssignOrder(train->current_order);
									SaveCopy(output + ".reverse");
									order->AssignOrder(current);
									train->current_order.AssignOrder(current);
									booking.sectors = 3;
								}
								if (!east && !saved && hub.Position(*train->GetMovingFront()) >= hub.Span() / 2) {
									SaveCopy(output + ".moving");
									saved = true;
								}
							}
							inside = true;
						}
						if (train->current_order.IsType(OT_LOADING) && train->last_station_visited == hub.station) arrived = true;
						if (inside && cars > 24) {
							for (const Train *part = train; part; part = part->Next()) {
								if (part->track == Track::Wormhole) Require(hub.Occupant(3) && hub.Occupant(3)->sectors == 3, "Tail lost protection");
							}
						}
						if (inside && hub.requests.empty() && (!stop || arrived)) {
							completed = true;
							break;
						}
						if (denied && tick > 2000 && train->cur_speed == 0 && train->tile == TileXY(east ? 46 : 18, 33)) {
							const auto portal = east ? hub.Section().Exit() : hub.Section().Entry();
							Require(hub.requests.empty() && UrbanEntryError(*train, portal) == (stop ? STR_URBAN_LENGTH : STR_URBAN_TERMINAL), "Denied request or reason");
							if (stop && !terminal) {
								train->current_order.MakeGoToStation(GetStationIndex(destination));
								train->current_order.SetNonStopType(OrderNonStopFlag::NonStop);
								Require(UrbanEntryError(*train, portal) == STR_NULL, "Order change did not release approach");
							}
							completed = true;
							break;
						}
					}
					if (!completed) fmt::print(stderr, "inside={} arrived={} requests={}\n", inside, arrived, hub.requests.size());
					Require(completed && (denied || (inside && arrived == stop)), "Admission or clearance");
				}
			}
		}
	}
}

static void BuildCity()
{
	CheckSignals();
	const auto tile = TileXY(20, 33);
	Require(Command<Commands::BuildUndergroundPortals>::Post(tile, 1), "Urban portals");

	Require(Change(1, UrbanAction::Station, 0, 1) && !_urban_stations.at(1).signals, "Throat without signal heads");
	Require(!Command<Commands::RemoveUndergroundRail>::Post(tile, 1), "Removed a station track");
	Require(Change(1, UrbanAction::Remove) && _urban_stations.empty(), "Station removal");
	const auto *manual = _alignments.Block(1);
	Require(manual != nullptr && Command<Commands::RemoveAlignment>::Post(tile, manual->id), "Remove empty turnout");
	Require(Change(1, UrbanAction::Station, 1, 1), "Universal throat");
	Require(Change(1, UrbanAction::Signals, 0) && !_urban_stations.at(1).signals, "Manual signals");
	Require(Change(1, UrbanAction::Signals, 1), "Automatic signals");
	const auto *piece = _alignments.Block(1);
	Require(piece != nullptr && piece->paths.size() == 3, "Throat routes");
	for (uint route : {0, 2, 1}) {
		Require(Command<Commands::SetAlignmentRoute>::Post(tile, piece->id, route), "Select platform route");
		Require(piece->Active().front().Tile() == tile && piece->Active().back().Tile() == TileXY(44, 33), "Unreachable platform");
	}
	Require(!Change(1, UrbanAction::Line, 1), "Metro on conventional rail");
	Require(Change(2, UrbanAction::Station, 1), "Metro platform");
	auto &a = _urban_stations.at(1);
	auto &b = _urban_stations.at(2);
	Require(a.station == b.station, "Interchange");
	auto *station = Station::Get(a.station);
	Require(station->catchment_tiles.IsEmpty() && station->catchment_tiles.begin() == station->catchment_tiles.end(), "Catchment without entrances");
	Require(Change(1, UrbanAction::Entrance, 0, 0, TileXY(31, 33)) && Change(2, UrbanAction::Entrance, 0, 0, TileXY(33, 33)), "Two entrances");
	CheckCoverage(*station);
	Require(Change(2, UrbanAction::Line, 0) && Change(2, UrbanAction::Line, 2), "Shared track");
	Require(!Change(2, UrbanAction::Line, 1) && !Change(2, UrbanAction::Fleet, 0) && !Change(2, UrbanAction::Fleet, 4), "Line or fleet bounds");
	Require(Change(2, UrbanAction::Fleet, 3) && Change(2, UrbanAction::Interval, 222) && Change(2, UrbanAction::MoveNode, 3, 1), "Edit metro");
	Require(!Change(2, UrbanAction::Vehicle, 3), "Incompatible vehicle");
	Require(Change(2, UrbanAction::ShortTurn, 1, 1), "Short turn");
	Require(Change(1, UrbanAction::ShortTurn, 1), "Split terminal");
	Shuttle(false);
	Shuttle(true);
	const auto *train = Train::GetIfValid(VehicleID(2));
	Require(train != nullptr, "Missing first shuttle");
	CFollowTrackRail follower(train);
	Require(!follower.Follow(TileXY(19, 33), Trackdir::X_SW), "Shortcut across terminal");
}

static void CheckTransfersWithoutEntrances()
{
	BuildCity();
	Require(Change(1, UrbanAction::Entrance, 0, 0, TileXY(31, 33)) && Change(2, UrbanAction::Entrance, 0, 0, TileXY(33, 33)), "Remove both entrances");
	const auto &hub = _urban_stations.at(2);
	const auto *st = Station::Get(hub.station);
	Require(st->catchment_tiles.IsEmpty(), "Local coverage without entrances");
	for (int tick = 0; tick < 3000 && hub.transfers == 0; ++tick) StateGameLoop();
	Require(hub.transfers == 24 && hub.onboard == 24 && st->catchment_tiles.IsEmpty(), "Transfer without entrances");
	const uint32_t trips = hub.lines[0].trips + hub.lines[1].trips;
	Require(!Change(1, UrbanAction::Hold, 1) && Change(2, UrbanAction::Hold, 1), "Hold metro departures");
	Require(!Change(2, UrbanAction::Remove), "Removed an active metro track");
	for (int tick = 0; tick < 3000 && hub.running != 0; ++tick) StateGameLoop();
	for (int tick = 0; tick < 500; ++tick) StateGameLoop();
	Require(hub.running == 0 && hub.lines[0].trips + hub.lines[1].trips == trips + 1, "Metro did not finish its last trip");
	Require(Change(2, UrbanAction::Remove) && st->facilities.Test(StationFacility::Train), "Removed both station levels");
}

void CheckUrban(const std::string &input, const std::string &output)
{
	if (!output.empty()) {
		CheckLength(input, output);
		LoadCityFixture(input);
		CheckTransfersWithoutEntrances();
		LoadCityFixture(input);
		BuildCity();
	} else {
		LoadGame(input);
	}
	if (_urban_stations.size() == 1) {
		auto &moving = _urban_stations.at(1);
		Require(moving.requests.size() == 1, "Missing long train");
		const auto &request = moving.requests.begin()->second;
		const auto train_id = VehicleID(request.id);
		const auto *train = Train::Get(train_id);
		const bool reverse = train->current_order.ShouldStopAtStation(train, moving.station);
		Require(request.length == 200 && (request.sectors == 3 || request.sectors == 0), "Lost transit");
		for (int tick = 0; tick < 4500 && !moving.requests.empty(); ++tick) StateGameLoop();
		Require(Train::GetIfValid(train_id) == train, "Lost transit train");
		fmt::print("Transit reverse={} front={} remaining={}\n", reverse, TileX(train->GetMovingFront()->tile), moving.requests.size());
		Require(moving.requests.empty() && (reverse ? TileX(train->GetMovingFront()->tile) < 19 : TileX(train->GetMovingFront()->tile) > 45), "Orphaned transit");
		return;
	}
	auto &hub = _urban_stations.at(1);
	auto &metro = _urban_stations.at(2);
	Require(metro.station == hub.station && metro.lines.size() == 2 && metro.lines.at(1).node == 3, "Lost interchange or diagram");
	CheckCoverage(*Station::Get(hub.station));
	bool saved = output.empty();
	bool approach = saved;
	bool cleared = false;
	uint arrivals = 0;
	for (int tick = 0; tick < 4900; ++tick) {
		const auto *a = hub.Occupant(1);
		const auto *b = hub.Occupant(2);
		for (const auto &[id, r] : hub.requests) {
			const auto *t = Train::Get(VehicleID(id));
			if (r.aspect == UrbanAspect::Approach) approach = true;
			if (r.arrived && !r.departed) {
				for (const Train *part = t; part != nullptr; part = part->Next()) {
					const int distance = static_cast<int>(hub.Position(*part)) - static_cast<int>(hub.Span() / 2);
					Require(std::abs(distance) <= 96 && (r.forward ? distance < 0 : distance > 0), "Overhang on turnout");
				}
			}
		}
		if (!saved && a && b && a->arrived && b->arrived && a->dwell && b->dwell) {
			Require(approach && !Change(1, UrbanAction::Remove) && !Change(1, UrbanAction::Signals, 0), "Approach or interlocking");
			ScrollMainWindowToTile(hub.Centre(), true);
			_savegame_format = "none";
			SaveCopy(output);
			saved = true;
		}
		if (saved && !cleared) {
			fmt::print("step {} {} {} {} {} {}", TimerGameTick::counter, metro.running, metro.progress, metro.pause, metro.transfers, metro.onboard);
			for (const Train *t : Train::Iterate()) {
				if (!t->IsFrontEngine()) continue;
				fmt::print(" {} {} {} {} {} {}", t->x_pos, t->y_pos, t->cur_speed, t->alignment_step, t->last_station_visited.base(), t->current_order.GetType());
			}
			for (const auto &[id, r] : hub.requests) fmt::print(" id{} s{} d{}", id, r.sectors, r.dwell);
			fmt::print("\n");
		}
		if (saved && hub.requests.empty()) cleared = true;
		if (cleared) {
			for (const Train *t : Train::Iterate()) {
				if (!t->IsFrontEngine()) continue;
				Require(!t->vehstatus.Test(VehState::Crashed), "Crash on return");
				if (t->current_order.IsType(OT_LOADING) && t->last_station_visited != hub.station) arrivals |= t->index.base() == 2 ? 1 : 2;
			}
			if (arrivals == 3 && metro.lines[0].trips > 0 && metro.lines[1].trips > 0) {
				fmt::print("M3 tick={} transferred={} trips={}/{}\n", TimerGameTick::counter, metro.transfers, metro.lines[0].trips, metro.lines[1].trips);
				Require(metro.transfers >= 24, "Missing metro passengers");
				return;
			}
		}
		StateGameLoop();
	}
	Require(false, "Both sectors did not clear");
}
