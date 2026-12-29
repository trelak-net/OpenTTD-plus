/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_curve.cpp Run real construction commands and trains on a flat map. */

#include "stdafx.h"

#include "rail_curve.h"
#include "rail_curve_gui.h"
#include "rail_map.h"
#include "window_gui.h"
#include "engine_func.h"
#include "timer/timer_game_economy.h"
#include "command_func.h"
#include "company_base.h"
#include "core/random_func.hpp"
#include "landscape_cmd.h"
#include "openttd.h"
#include "order_cmd.h"
#include "rail_cmd.h"
#include "saveload/saveload_func.h"
#include "settings_type.h"
#include "station_cmd.h"
#include "station_map.h"
#include "timer/timer_game_tick.h"
#include "town.h"
#include "town_cmd.h"
#include "train.h"
#include "vehicle_cmd.h"
#include "video/null_v.h"
#include "viewport_func.h"
#include "window_func.h"

#include "safeguards.h"

extern void MakeNewgameSettingsLive();
extern Company *DoStartupNewCompany(bool is_ai, CompanyID company);

static void Require(bool ok, const char *message)
{
	if (!ok) throw std::runtime_error(fmt::format("Tick {}. {}", TimerGameTick::counter, message));
}

static void FlatWorld()
{
	constexpr uint8_t bits = 6;
	auto &creation = _settings_newgame.game_creation;
	creation.map_x = creation.map_y = bits;
	creation.se_flat_world_height = 1;
	creation.generation_seed = 42;
	MakeNewgameSettingsLive();
	SwitchToMode(SwitchMode::Editor);
	Require(Map::SizeX() == (1U << bits) && Map::SizeY() == (1U << bits), "Wrong map size");

	Require(Command<Commands::FoundTown>::Post(TileXY(47, 47), TownSize::Small, false, TownLayout::Grid3x3, false, 42, "Oak Hill"), "Found town");
	_game_mode = GameMode::Normal;
	auto *company = DoStartupNewCompany(false, CompanyID::Invalid());
	Require(company != nullptr, "Create company");
	SetLocalCompany(company->index, true);
	company->money = 3000000;
	const auto day = TimerGameCalendar::ConvertYMDToDate(TimerGameCalendar::Year{1985}, 0, 1);
	TimerGameCalendar::SetDate(day, 0);
	TimerGameEconomy::SetDate(TimerGameEconomy::Date{day.base()}, 0);
	StartupEngines();
}

static void CheckCurveGuides()
{
	const auto a = TileXY(1, 1), b = TileXY(3, 3);
	Viewport vp{};
	vp.virtual_left = -1024;
	vp.virtual_width = 2048;
	vp.virtual_height = 1024;
	const auto money = Company::Get(_current_company)->money;
	UpdateRailCurveTargets(b, RAILTYPE_ELECTRIC, vp);
	for (auto end : {a, TileXY(1, 5), TileXY(5, 1), TileXY(5, 5)}) {
		Require(IsRailCurveHighlighted(end), "Missing curve destination");
	}
	Require(!IsRailCurveHighlighted(TileXY(3, 2)), "Off-axis destination");
	const auto far = TileXY(10, 10);
	Require(!IsRailCurveHighlighted(far), "Searched beyond the viewport");
	vp.virtual_top += 512;
	UpdateRailCurveTargets(b, RAILTYPE_ELECTRIC, vp);
	Require(IsRailCurveHighlighted(far), "Missing destination after scrolling");
	ClearRailCurvePreview();
	Require(!IsRailCurveHighlighted(a) && !IsRailCurveHighlighted(b) && !IsRailCurveHighlighted(far), "Stale guides");
	Require(Company::Get(_current_company)->money == money && _rail_curves.empty(), "Preview built a curve");

	SetTileHeight(b, 2);
	UpdateRailCurveTargets(a, RAILTYPE_RAIL, vp);
	Require(!IsRailCurveHighlighted(b), "Highlighted a slope");
	ClearRailCurvePreview();
	SetTileHeight(b, 1);

	for (const auto tile : {TileXY(1, 2), TileXY(2, 1)}) {
		Require(Command<Commands::BuildRail>::Post(tile, RAILTYPE_RAIL, Track::X, false), "Block one side");
		UpdateRailCurveTargets(a, RAILTYPE_RAIL, vp);
		Require(IsRailCurveHighlighted(b) == (tile == TileXY(1, 2)), "Check both sides of the curve");
		ClearRailCurvePreview();
	}
	Require(Command<Commands::ClearArea>::Post(TileXY(1, 1), TileXY(2, 2), false), "Clear obstacles");
}

static void CheckConstruction()
{
	const auto a = TileXY(1, 1), b = TileXY(3, 3);
	auto build = [](TileIndex from, TileIndex to, bool side) {
		return Command<Commands::BuildRailCurve>::Post(to, from, RAILTYPE_RAIL, side);
	};
	Require(!build(a, a, false) && !build(a, TileXY(3, 2), true), "Invalid endpoints");
	Require(CurveStartsAlongX(a, b, {12, 4}) && !CurveStartsAlongX(a, b, {4, 12}), "Left and right");
	Require(CurveStartsAlongX(b, a, {12, 4}), "Reverse drag");
	Require(CurveStartsAlongX(TileXY(1, 3), TileXY(3, 1), {12, 12}) && !CurveStartsAlongX(TileXY(3, 1), TileXY(1, 3), {4, 4}), "Top and bottom");
	SetTileHeight(b, 2);
	Require(!build(a, b, true) && IsTileType(a, TileType::Clear), "Built on a slope");
	SetTileHeight(b, 1);
	const auto original = Company::Get(_current_company)->infrastructure.rail;
	for (bool side : {false, true}) {
		for (auto start : {TileXY(1, 1), TileXY(1, 5), TileXY(5, 1), TileXY(5, 5)}) {
			Require(build(start, b, side), "Build a two-tile radius");
			const auto steps = GetRailCurve(b)->steps;
			const auto middle = steps[steps.size() / 2].tile;
			Require(!build(start, b, !side), "Overlap");
			Require(!Command<Commands::BuildRail>::Post(middle, RAILTYPE_RAIL, Track::X, false), "Straight through curve");
			Require(Command<Commands::ClearArea>::Post(middle, middle, false), "Demolish one tile");
			for (const auto &step : steps) Require(IsTileType(step.tile, TileType::Clear) && !GetRailCurve(step.tile), "Partial demolition");
		}
	}
	Require(build(a, b, true), "Build for area clearance");
	Require(!Command<Commands::BuildRailStation>::Post(a, RAILTYPE_RAIL, Axis::X, 1, 1, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Station replaced curve");
	Require(Command<Commands::BuildRail>::Post(TileXY(1, 3), RAILTYPE_RAIL, Track::Y, false), "Inside the bend");
	Require(Command<Commands::ConvertRail>::Post(a, b, RAILTYPE_ELECTRIC, false), "Convert track");
	const auto one = Command<Commands::LandscapeClear>::Do({}, a);
	const auto adjacent = GetRailCurve(a)->steps[1].tile;
	const auto [all, extra] = Command<Commands::ClearArea>::Do({}, a, adjacent, false);
	Require(one.Succeeded() && all.Succeeded() && extra == 0 && one.GetCost() == all.GetCost(), "Charged more than once");
	const auto money = Company::Get(_current_company)->money;
	Require(Command<Commands::ClearArea>::Post(adjacent, a, false), "Clear area");
	Require(Company::Get(_current_company)->money == money - one.GetCost(), "Demolition cost differs from quote");
	Require(IsPlainRailTile(TileXY(1, 3)), "Cleared a track inside the bend");
	Require(Command<Commands::RemoveRail>::Post(TileXY(1, 3), Track::Y), "Remove separate track");
	Require(Company::Get(_current_company)->infrastructure.rail == original && _rail_curves.empty(), "Infrastructure after demolition");
}

/** Give each train one route between two stations. Both approaches end at the curve. */
static VehicleID BuildService(uint radius)
{
	const uint c = 18, d = c + radius;
	const auto depot = TileXY(5, d), a = TileXY(9, d), b = TileXY(d, 9);
	const auto type = radius == 6 ? RAILTYPE_RAIL : RAILTYPE_ELECTRIC;
	Require(Command<Commands::BuildRailCurve>::Post(TileXY(d, c), TileXY(c, d), type, true), "Curve");
	Require(Command<Commands::BuildRailDepot>::Post(depot, type, DiagDirection::SW), "Depot");
	Require(Command<Commands::BuildRailStation>::Post(a, type, Axis::X, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Station A");
	Require(Command<Commands::BuildRailStation>::Post(b, type, Axis::Y, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Station B");
	for (uint y = 13; y < c; ++y) Require(Command<Commands::BuildRail>::Post(TileXY(d, y), type, Track::Y, false), "Approach Y");
	for (uint x = 6; x < c; ++x) {
		if (x < 9 || x > 12) Require(Command<Commands::BuildRail>::Post(TileXY(x, d), type, Track::X, false), "Approach X");
	}
	for (uint16_t engine : {27, 27, type == RAILTYPE_ELECTRIC ? 23 : 15}) {
		Require(Command<Commands::BuildVehicle>::Post(depot, EngineID(engine), true, INVALID_CARGO, ClientID::Invalid), "Buy rolling stock");
	}
	auto id = VehicleID::Invalid();
	for (const Train *unit : Train::Iterate()) {
		if (unit->tile == depot && unit->IsFrontEngine()) id = unit->index;
	}
	Require(id != VehicleID::Invalid(), "Missing engine");
	const auto *train = Train::Get(id);
	for (auto station : {a, b}) {
		Order order;
		order.MakeGoToStation(GetStationIndex(station));
		Require(Command<Commands::InsertOrder>::Post(depot, id, train->GetNumOrders(), order), "Order");
	}
	return id;
}

static void CheckService(const std::string &filename)
{
	FlatWorld();
	CheckCurveGuides();
	CheckConstruction();
	const std::array trains{BuildService(3), BuildService(6), BuildService(9)};
	std::array<int, 3> stops{};
	std::array<StationID, 3> visited{StationID::Invalid(), StationID::Invalid(), StationID::Invalid()};
	bool saved = false;
	for (int tick = 0; tick < 3000; ++tick) {
		for (size_t i = 0; i < trains.size(); ++i) {
			if (tick == static_cast<int>(i) * 31) Require(Command<Commands::StartStopVehicle>::Post(Train::Get(trains[i])->tile, trains[i], true), "Depart");
		}
		StateGameLoop();
		uint on_curve = 0;
		for (size_t i = 0; i < trains.size(); ++i) {
			const auto *v = Train::Get(trains[i]);
			if (CurveTrainPoint(*v)) ++on_curve;
			if (v->current_order.IsType(OT_LOADING) && v->last_station_visited != visited[i]) {
				visited[i] = v->last_station_visited;
				++stops[i];
			}
		}
		if (!saved && on_curve > 0 && tick >= 412) {
			const auto tile = Train::Get(trains.front())->tile;
			if (!GetRailCurve(tile)) continue;
			const auto end = GetRailCurve(tile)->end;
			Require(!Command<Commands::ClearArea>::Post(end, end, false), "Removed an occupied curve");
			auto &vp = *GetMainWindow()->viewport;
			vp.zoom = ZoomLevel::In2x;
			vp.scrollpos_x = vp.dest_scrollpos_x = -1280;
			vp.scrollpos_y = vp.dest_scrollpos_y = 684 * 4 - 800;
			Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save");
			_file_to_saveload.SetMode(FIOS_TYPE_FILE);
			_file_to_saveload.name = filename;
			SwitchToMode(SwitchMode::LoadGame);
			Require(_rail_curves.size() == 3 && CurveTrainPoint(*Train::Get(trains.front())), "Restore train on curve");
			saved = true;
		}
		if (std::ranges::all_of(stops, [](int n) { return n >= 3; })) break;
	}
	Require(saved && std::ranges::all_of(stops, [](int n) { return n >= 3; }), "Return trip");
}

struct CurveDriver : VideoDriver_Null {
	static inline std::string path;
	static inline bool passed = false;

	void MainLoop() override
	{
		::GameLoop();
		try {
			CheckService(path);
			passed = true;
		} catch (const std::exception &error) {
			fmt::print(stderr, "Rail curve regression failed. {}\n", error.what());
		}
	}
};

struct CurveFactory : DriverFactoryBase {
	CurveFactory() : DriverFactoryBase(Driver::Type::Video, 0, "curves", "Rail curve regression") {}
	std::unique_ptr<Driver> CreateInstance() const override { return std::make_unique<CurveDriver>(); }
};

int main(int argc, char **argv)
{
	if (argc != 2) return 2;
	CurveDriver::path = argv[1];
	CurveFactory factory;
	SetRandomSeed(42);
	std::string_view args[] = {argv[0], "-X", "-x", "-c", "regression/openttd.cfg", "-v", "curves", "-s", "null", "-m", "null",
		"-r", "1280x800", "-I", "OpenGFX", "-t", "1985"};
	return openttd_main(args) == 0 && CurveDriver::passed ? 0 : 1;
}
