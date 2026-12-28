/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file portals.cpp End-to-end test of the two portal ramps and underground block. */

#include "stdafx.h"
#include "probe.h"
#include "command_func.h"
#include "company_base.h"
#include "landscape.h"
#include "landscape_cmd.h"
#include "openttd.h"
#include "pathfinder/follow_track.hpp"
#include "saveload/saveload_func.h"
#include "settings_type.h"
#include "timer/timer_game_tick.h"
#include "train.h"
#include "tunnelbridge_map.h"
#include "underground.h"
#include "underground_gui.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"

#include "safeguards.h"

using Portals = Command<Commands::BuildUndergroundPortals>;
using RemoveSection = Command<Commands::RemoveUndergroundRail>;

static TileIndex Line(uint x)
{
	return TileXY(x, 33);
}

static bool Inside(const Train *part)
{
	return part->track == Track::Wormhole && part->vehstatus.Test(VehState::Hidden);
}

/** Test the main camera with the construction window closed. */
void CheckFollow(const Train *train, int32_t z16)
{
	auto &vp = *GetMainWindow()->viewport;
	vp.follow_vehicle = train->index;
	auto check = [&](bool enabled, bool suspended) {
		_settings_client.gui.follow_train_tunnels = enabled;
		vp.suspend_tunnel_follow = suspended;
		UpdateUndergroundFollow(vp);
		const auto *overlay = GetUndergroundOverlay(vp);
		if (enabled && !suspended) {
			Require(overlay != nullptr && overlay->z16 == z16, "Wrong tunnel level");
		} else {
			Require(overlay == nullptr, "Automatic view still active");
		}
	};
	check(true, false);
	check(true, true);
	check(true, false);
	check(false, false);
	check(true, false);
}

void CheckSurfaceView()
{
	auto &vp = *GetMainWindow()->viewport;
	UpdateUndergroundFollow(vp);
	Require(GetUndergroundOverlay(vp) == nullptr, "Tunnel still visible after exit");
	vp.follow_vehicle = VehicleID::Invalid();
}

static void CheckReturn(const Train *train)
{
	bool inside = false;
	for (int tick = 0; tick < 2400; ++tick) {
		StateGameLoop();
		if (Inside(train) && Inside(train->Next()) && Inside(train->Last())) {
			inside = true;
			Require(train->tile == Line(45), "Returned through the wrong entrance");
		}
		if (train->current_order.IsType(OT_LOADING) && train->last_station_visited == StationID(0)) {
			Require(inside && !Inside(train) && !Inside(train->Next()) && !Inside(train->Last()), "Incomplete return");
			return;
		}
	}
	Require(false, "Return train did not arrive");
}

/** Build on the other axis and clear the pair with the ordinary surface tool. */
static void CheckVerticalPortals()
{
	const uint32_t id = _underground_rail.NextID();
	const TileIndex first = TileXY(14, 20);
	const TileIndex entry = TileXY(14, 19);
	const TileIndex exit = TileXY(14, 27);
	Require(Command<Commands::BuildUndergroundRail>::Post(first, TileXY(14, 26), -Z16_LEVEL, UndergroundMode::Build), "Build Y section");
	Require(Portals::Post(first, id) && GetOtherTunnelEnd(entry) == exit, "Wrong Y portals");
	for (int step = 0; step < static_cast<int>(TILE_SIZE); ++step) {
		const int z = -(step + 1) / 2;
		Require(GetSlopePixelZ(14 * TILE_SIZE + 8, 19 * TILE_SIZE + step, true) == z, "Wrong Y entry slope");
		Require(GetSlopePixelZ(14 * TILE_SIZE + 8, 28 * TILE_SIZE - 1 - step, true) == z, "Wrong Y exit slope");
	}
	Require(Command<Commands::LandscapeClear>::Post(exit), "Clear Y portal");
	Require(!IsTunnelTile(entry) && !IsTunnelTile(exit) && _underground_rail.Get(id) == nullptr, "Incomplete surface removal");
}

static const Train *BuildPortals(const std::string &filename)
{
	const Company *company = Company::Get(_local_company);
	const auto balance = company->money;
	Require(!Portals::Post(TileXY(32, 21), 2), "Built ramps to the lower track");
	auto estimate = Portals::Do({}, Line(20), 1);
	Require(estimate.Succeeded() && company->money == balance && !_underground_rail.HasPortals(), "Invalid portal preview");
	Require(Portals::Post(Line(20), 1), "Build portals");
	Require(company->money == balance - estimate.GetCost() && !Portals::Post(Line(20), 1), "Wrong cost or duplicate portals");
	using Build = Command<Commands::BuildUndergroundRail>;
	Require(!Build::Post(Line(17), Line(19), -16, UndergroundMode::Build), "Built through a ramp");
	Require(!Build::Post(TileXY(30, 31), TileXY(30, 35), -16, UndergroundMode::Cross), "Crossed a connected block");
	Require(!Build::Post(Line(44), Line(47), -16, UndergroundMode::Join), "Extended a connected block");

	const Train *train = BuildService(33, 19, 45);
	for (int tick = 0; tick < 1600 && !Inside(train->Next()); ++tick) StateGameLoop();
	Require(Inside(train) && Inside(train->Next()) && !Inside(train->Last()), "Did not enter in order");
	ScrollMainWindowToTile(Line(32), true);
	_savegame_format = "none";
	SaveCopy(filename);
	return train;
}

void CheckPortalPassage(const std::string &input, const std::string &output)
{
	LoadGame(input);
	const Train *train = output.empty() ? Train::GetIfValid(VehicleID(2)) : BuildPortals(output);
	Require(train != nullptr && train->GetNumOrders() == 2 && train->cur_real_order_index == 1, "Changed service");
	Require(Inside(train) && Inside(train->Next()) && !Inside(train->Last()), "Missing partial entry");
	Require(_underground_rail.AtPortal(Line(19)) == _underground_rail.Get(1) && GetOtherTunnelEnd(Line(45)) == Line(19), "Portal link changed");
	CheckFollow(train, -Z16_LEVEL);
	CFollowTrackRail follower(train);
	Require(follower.Follow(Line(19), Trackdir::X_SW) && follower.is_tunnel && follower.new_tile == Line(45) && follower.tiles_skipped == 25, "Wrong route length");
	Require(RemoveSection::Do({}, Line(20), 1).Failed() && Command<Commands::LandscapeClear>::Do({}, Line(45)).Failed(), "Removed an occupied section");

	std::array<bool, 3> inside{true, true, false};
	uint arrivals = 0;
	uint departures = 2;
	bool reached_station = false;
	bool cleared = false;
	for (int tick = 0; tick < 1800; ++tick) {
		Require(IsTileType(Line(50), TileType::Station), "Destination station lost");
		const Train *part = train;
		uint index = 0;
		fmt::print("trace {}", TimerGameTick::counter);
		for (uint id : {2, 0, 1}) {
			Require(part != nullptr && part->index == VehicleID(id) && part->y_pos == 33 * TILE_SIZE + 8, "Unexpected consist");
			bool hidden = Inside(part);
			Require(hidden == part->vehstatus.Test(VehState::Hidden), "Visibility disagrees with track");
			if (inside[index] != hidden) {
				if (hidden) {
					Require(index == departures++, "Repeated or out-of-order entry");
				} else {
					Require(index == arrivals++, "Repeated or out-of-order exit");
				}
				inside[index] = hidden;
			}
			const uint x = part->x_pos / TILE_SIZE;
			if (x >= 20 && x <= 44) Require(hidden && part->z_pos == -static_cast<int>(TILE_HEIGHT), "Train left the underground level");
			if (x > 45) Require(!hidden && part->z_pos == 0, "Train did not return to sea level");
			fmt::print(" {} {} {} {} {}", id, part->x_pos, part->z_pos, part->tile.base(), hidden);
			part = part->Next();
			++index;
		}
		Require(part == nullptr, "Extra vehicle");
		const bool reserved = HasTunnelBridgeReservation(Line(19)) || HasTunnelBridgeReservation(Line(45));
		fmt::print(" {} {} {}\n", reserved, train->cur_speed, train->cur_real_order_index);
		if (train->Last()->x_pos / TILE_SIZE <= 45) {
			Require(reserved && !cleared, "Early release");
		} else {
			Require(!reserved, "Reservation left after tail clearance");
			cleared = true;
		}
		if (train->current_order.IsType(OT_LOADING) && train->last_station_visited == StationID(1)) {
			reached_station = true;
			break;
		}
		StateGameLoop();
	}
	Require(departures == 3 && arrivals == 3 && reached_station && cleared, "Incomplete train passage");
	CheckSurfaceView();
	const auto arrival = TimerGameTick::counter;
	CheckReturn(train);
	Require(RemoveSection::Post(Line(20), 1), "Clear empty tunnel");
	Require(!IsTunnelTile(Line(19)) && !IsTunnelTile(Line(45)) && !_underground_rail.HasPortals(), "Orphan portal");
	Require(_underground_rail.Get(1) == nullptr && _underground_rail.Get(2) != nullptr && IsTileType(Line(32), TileType::Road), "Damaged lower track or road");
	CheckVerticalPortals();
	fmt::print("M1.2 passed. Arrival at tick {}, return at {}.\n", arrival, TimerGameTick::counter);
}
