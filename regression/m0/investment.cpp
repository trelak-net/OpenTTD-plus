/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file investment.cpp Construction projects, permissions and financial boundaries. */

#include "stdafx.h"
#include "probe.h"
#include "investment.h"
#include "cheat_type.h"
#include "command_func.h"
#include "company_base.h"
#include "openttd.h"
#include "rail.h"
#include "rail_cmd.h"
#include "rail_map.h"
#include "saveload/saveload_func.h"
#include "town.h"
#include "town_cmd.h"
#include "viewport_func.h"
#include "safeguards.h"

using ProjectCommand = Command<Commands::ManageInvestment>;
using Action = ProjectAction;

static Investment &Active()
{
	return _investments.rbegin()->second;
}

static bool Post(Action action, uint value = 0, TileIndex tile = INVALID_TILE, const std::string &text = {})
{
	const auto *p = action == Action::New ? nullptr : &Active();
	return ProjectCommand::Post(tile == INVALID_TILE ? TileXY(10, 10) : tile, p == nullptr ? 0 : p->id, p == nullptr ? 0 : p->revision, to_underlying(action), value, text);
}

static void Calculate()
{
	Require(Post(Action::Calculate), "Request route");
	for (uint i = 0; i < RouteCalculation::OPTIONS; ++i) UpdateInvestments();
	Require(_calculations.empty() && !Active().failed && !Active().stages.empty(), "Missing route");
}

static void Points(uint y)
{
	Require(Post(Action::New), "New project");
	for (auto x : {12, 31, 50}) Require(Post(Action::Point, 0, TileXY(x, y)), "Point");
}

static void CheckPause()
{
	auto *company = Company::Get(_current_company);
	company->money = 1000000;
	_pause_mode.Set(PauseMode::Normal);
	Points(10);
	Require(Post(Action::Undo) && Post(Action::Redo), "Undo and redo");
	Calculate();
	Require(Active().stages.size() == 2 && Active().stages[0].spec.level == 0, "Ground route");
	Require(!Post(Action::All) && !Post(Action::Reserve) && Post(Action::Automatic), "Paused controls");
	StateGameLoop();
	Require(Active().done == 0 && company->money == 1000000 && _corridors.sections.empty(), "Work on pause");
	Require(!ProjectHasFunds(120, 30, 91) && ProjectHasFunds(120, 30, 90), "Reserve boundary");
	Require(Post(Action::Keep, 30), "Reserve setting");
	company->money = Active().stages.front().cost + 29;
	_cheats.build_project.value = true;
	UpdateInvestments();
	Require(Active().done == 0, "Reserve violated");
	company->money += 1;
	UpdateInvestments();
	Require(Active().done == 1 && company->money == 30 && IsPlainRailTile(TileXY(15, 10)), "Boundary not inclusive");
	company->money = 1000000;
	Require(Post(Action::All) && Active().done == 2, "Paused manual construction");
	_pause_mode = {};
	_cheats.build_project.value = false;
	Require(Post(Action::Delete) && IsPlainRailTile(TileXY(15, 10)), "Project deletion removed a track");
}

static void CheckChange()
{
	Points(13);
	Calculate();
	Require(Command<Commands::BuildRail>::Post(TileXY(39, 13), RAILTYPE_RAIL, Track::Y, false), "World change");
	Require(ProjectConflict(Active()) == TileXY(39, 13), "Missing conflict location");
	Require(!Post(Action::All) && IsTileType(TileXY(15, 13), TileType::Clear) && HasTrack(TileXY(39, 13), Track::Y), "Unapproved demolition");
	Require(Post(Action::Delete), "Delete draft");
	Points(16);
	Require(Post(Action::Level, 2), "Choose elevated level");
	Calculate();
	const auto &s = Active().stages.front();
	Require(s.spec.level == 3 && Post(Action::Reserve), "Reserve +3");
	Require(ReservedSpace(TileXY(13, 16), 48, 48) && AllowsHouseHeight(TileXY(13, 16), 2) && !AllowsHouseHeight(TileXY(13, 16), 3), "Height scope");
	Require(!Post(Action::Reserve) && !Post(Action::Level, 1), "Repeated payment");
	Require(Post(Action::Delete) && !ReservedSpace(TileXY(13, 16), 48, 48), "Leaked rights");
	Points(18);
	Require(Post(Action::Point, 0, TileXY(50, 22)), "Add bend");
	Calculate();
	Require(Active().stages.size() == 3 && Active().stages[1].corner == TileXY(50, 18), "Surface corner");
	auto *company = Company::Get(_current_company);
	const auto old = Active().Cost(false);
	_price[Price::BuildRail] += 10;
	Require(!Post(Action::All) && Post(Action::Quote) && Active().Cost(false) > old, "Price change");
	const auto &first = Active().stages.front();
	company->money = first.cost - first.credit;
	Require(Post(Action::Affordable) && Active().done == 1 && !IsPlainRailTile(TileXY(39, 18)), "Affordable prefix");
	company->money = 1000000;
	Require(Post(Action::Reserve) && !Command<Commands::BuildRail>::Post(TileXY(39, 18), RAILTYPE_RAIL, Track::Y, false), "Surface right");
	Require(Post(Action::Automatic), "Automatic continuation");
	UpdateInvestments();
	UpdateInvestments();
	Require(Active().done == 3 && !Active().automatic && IsPlainRailTile(TileXY(50, 18)), "Automatic corner");
	_price[Price::BuildRail] -= 10;
	Require(Post(Action::Delete), "Delete corner");
}

static void CheckRoute()
{
	Points(20);
	Require(Post(Action::Rename, 0, INVALID_TILE, "Regional 01"), "Project name");
	Require(Post(Action::Exclude, 0, TileXY(27, 20)), "Surface exclusion");
	Calculate();
	Require(Active().stages[0].spec.level != 0, "Ignored exclusion");
	Require(Post(Action::Strategy, to_underlying(RouteStrategy::Underground)), "Tunnel preference");
	for (uint i = 0; i < RouteCalculation::OPTIONS; ++i) UpdateInvestments();
	const auto original = Active().stages[0].spec.Pack();
	Require(Active().stages[0].spec.level == -1 && Post(Action::Lock, 0, TileXY(25, 20)), "Route lock");
	Require(Post(Action::Strategy, to_underlying(RouteStrategy::Fast)), "Change strategy");
	UpdateInvestments();
	Require(Post(Action::Cancel), "Cancel");
	for (int i = 0; i < 8; ++i) UpdateInvestments();
	Require(_calculations.empty() && Active().stages[0].spec.Pack() == original, "Stale result");
	const auto revision = Active().revision;
	Calculate();
	Require(Active().stages[0].spec.Pack() == original && Active().stages[0].locked, "Lock ignored");
	Require(!ProjectCommand::Post(TileXY(12, 20), Active().id, revision, to_underlying(Action::All), 0, ""), "Stale construction");
	Require(Post(Action::Copy) && _investments.size() == 2 && Post(Action::Delete), "Copy");
	const auto f = Active().Predict();
	Require(f.length == 39 && f.seconds > 0 && f.demand > 0 && f.speeds.size() == f.length, "Forecast");
	fmt::print("T19 towns={} demand={} time={} avg={} net={}\n", Town::GetNumItems(), f.demand, f.seconds, f.average, f.net.base());
}

void CheckInvestment(const std::string &input, const std::string &output)
{
	LoadGame(input);
	auto *company = Company::Get(_current_company);
	if (!output.empty()) {
		CheckPause();
		CheckChange();
		LoadGame(input);
		company = Company::Get(_current_company);
		_game_mode = GameMode::Editor;
		_settings_game.economy.town_min_distance = 10;
		company->money = 1000000000;
		for (uint x : {13, 50}) Require(Command<Commands::FoundTown>::Post(TileXY(x, 22), TownSize::Medium, false, TownLayout::Grid3x3, false, x, fmt::format("M{}", x)), "Found town");
		_game_mode = GameMode::Normal;
		company->money = 1000000;
		_savegame_format = "none";
		ScrollMainWindowToTile(TileXY(32, 23), true);
		SaveCopy(output + ".before.sav");
		CheckRoute();
		const auto total = Active().Cost(false);
		Require(Post(Action::Keep, 30000) && Post(Action::Reserve), "Pay reservation");
		Require(company->money == 1000000 - Active().Credit(), "Wrong reservation amount");
		SaveCopy(output + ".plan.sav");
		Require(Post(Action::Stage) && Active().done == 1, "First stage");
		Require(company->money == 1000000 - total + Active().Cost(true), "Duplicate credit");
		SaveCopy(output);
	}
	Require(Active().done == 1 && Active().keep == 30000 && Active().name == "Regional 01" && Active().stages[0].locked, "Progress");
	Require(!ReservedSpace(TileXY(18, 20), -16, -16) && ReservedSpace(TileXY(40, 20), -16, -16), "Remaining right");
	const Money cost = Active().Cost(false);
	Require(Post(Action::Affordable) && Active().done == 2 && !Post(Action::Stage), "Finish construction");
	Require(company->money == 1000000 - cost && !ReservedSpace(TileXY(40, 20), -16, -16), "Double charge after reload");
	fmt::print("M5 total={} paid={} balance={} stages={}\n", cost.base(), Active().Credit().base(), company->money.base(), Active().done);
}
