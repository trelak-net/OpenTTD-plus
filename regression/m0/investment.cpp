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
#include "rail_design.h"
#include "road_cmd.h"
#include "road_map.h"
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
#include "window_func.h"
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

/** Fail a nested operation in execution only, after the cost query has passed. */
extern TileIndex _corridor_failure_tile;

static void CheckRollback(const std::string &input)
{
	for (int which : {0, 1, 2}) {
		LoadGame(input);
		Points(13);
		if (which == 1) Require(Post(Action::Point, 0, TileXY(50, 20)), "Rollback bend");
		Require(Post(Action::Level, which == 2 ? 3 : 1), "Rollback level");
		Calculate();
		Require(Post(Action::Reserve), "Rollback rights");
		const auto &p = Active();
		auto *company = Company::Get(p.owner);
		const auto cash = company->money;
		const auto infra = company->infrastructure;
		const auto limit = company->clear_limit;
		const auto next = _corridors.next;
		const auto tunnel = _underground_rail.NextID();
		const auto credit = p.Credit();
		const auto revision = p.revision;
		const int z = which == 2 ? -16 : 0;
		_corridor_failure_tile = which == 0 ? TileXY(13, 13) : which == 1 ? TileXY(50, 13)
																		  : TileXY(32, 13);
		const bool result = Post(Action::All);
		_corridor_failure_tile = INVALID_TILE;
		fmt::print(stderr, "CR-005 fault={} accepted={} done={} debit={} sections={}\n", which, result, p.done, (cash - company->money).base(), _corridors.sections.size());
		Require(!result && company->money == cash && company->clear_limit == limit && company->infrastructure == infra, "Partial charge or limit");
		Require(p.done == 0 && p.Credit() == credit && p.revision == revision && _corridors.next == next && _corridors.sections.empty() && _corridors.cells == 0 && _corridors.by_tile.empty() && _underground_rail.NextID() == tunnel, "Partial project");
		for (const auto &stage : p.stages) {
			Require(!stage.built && stage.credit > 0, "Lost credit");
			stage.ForEachSite([&](TileIndex t) {
				Require(IsTileType(t, TileType::Clear) && _underground_rail.At(t).empty() && ReservedSpace(t, z, z), "Partial geometry or rights");
			});
		}
		Require(Post(Action::All) && company->money == cash - p.Cost(false) + credit && p.done == p.stages.size(), "Retry after failure");
	}
}

static void CheckBudget()
{
	Points(13);
	Calculate();
	auto *company = Company::Get(_current_company);
	const auto original = company->clear_limit;
	company->clear_limit = Active().stages.front().Length() << 16;
	const auto cash = company->money;
	Require(!Post(Action::All) && company->money == cash && Active().done == 0, "Whole project exceeded limit");
	const bool prefix = Post(Action::Affordable);
	fmt::print(stderr, "CR-005 legal prefix={} done={}\n", prefix, Active().done);
	Require(prefix && Active().done == 1 && company->money == cash - Active().stages.front().cost, "Affordable prefix at clearing limit");
	company->clear_limit = original;
	Require(Post(Action::Delete), "Remove budget test");
}

static void CheckSupports()
{
	Require(Post(Action::New), "New deck reservation");
	for (uint y : {11, 19}) Require(Post(Action::Point, 0, TileXY(17, y)), "Deck point");
	Require(Post(Action::Level, 2), "Deck level");
	Calculate();
	Require(Post(Action::Reserve), "Reserve deck");
	CorridorSpec spec{TileXY(12, 15), TileXY(42, 15)};
	spec.level = 5;
	spec.in = spec.out = 1;
	auto *company = Company::Get(_current_company);
	const auto cash = company->money;
	Corridor deck{spec, _current_company, _corridors.next};
	TileIndex conflict;
	Require(PlanCorridor(deck, conflict).Succeeded(), "Choose alternative pier");
	fmt::print(stderr, "CR-006 pier intersects +3 right={}\n", deck.PierAt(spec.At(5)));
	Require(!deck.PierAt(spec.At(5)) && company->money == cash, "Pier crossed a reservation");
	const auto id = _corridors.next;
	using Main = Command<Commands::ManageCorridor>;
	Require(Main::Post(spec.first, spec.last, spec.Pack(), 0, to_underlying(CorridorAction::Build), 0), "Build around reserved space");
	auto move = [&]() { return Main::Post(spec.first, spec.last, 4, id, to_underlying(CorridorAction::MovePier), 5); };
	Require(!move() && Post(Action::Delete) && move(), "Pier movement and release");
	RailLayout lower{TileXY(17, 11), 48, 2};
	lower.legs = {{AlignmentShape::Line, 8}};
	auto crossing = PlanRailDesign(lower, _current_company);
	Require(!crossing.valid && crossing.conflict == spec.At(5), "Design crossed pier");
	Require(!ProjectCommand::Post(lower.anchor, 0, 0, to_underlying(Action::DesignQuote), 0, lower.Encode()), "Reserved through an existing pier");
	lower.anchor = TileXY(18, 11);
	Require(PlanRailDesign(lower, _current_company).valid, "Space between piers");
	Require(Main::Post(spec.first, spec.last, spec.Pack(), id, to_underlying(CorridorAction::Remove), 0), "Remove upper deck");
	auto plan = PlanRailDesign(lower, _current_company);
	Require(ProjectCommand::Post(lower.anchor, 0, 0, to_underlying(Action::DesignBuild), plan.cost.base(), lower.Encode()), "Build lower alignment");
	spec.first = TileXY(18, 15);
	Corridor blocked{spec, _current_company, _corridors.next};
	const auto before = company->money;
	Require(PlanCorridor(blocked, conflict).Failed() && conflict == spec.first && !Main::Post(spec.first, spec.last, spec.Pack(), 0, to_underlying(CorridorAction::Build), 0) && _corridors.sections.empty() && company->money == before, "Pier on alignment at mandatory abutment");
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

/** TEST-001. Each transition loads the previous save in a new process. */
void CheckPlateau(const std::string &input, const std::string &output)
{
	LoadGame(input);
	const bool start = _investments.empty();
	const auto centre = TileXY(18, 16);
	auto *company = Company::Get(_current_company);
	if (start) {
		company->money = 1000000;
		for (int x = 11; x <= 26; ++x) {
			for (int y = 6; y <= 37; ++y) SetTileHeight(TileXY(x, y), std::min({3, x - 11, 26 - x, y - 6, 37 - y}));
		}
		Require(Post(Action::New) && Post(Action::Width, 2) && Post(Action::Level, 1) && Post(Action::Keep, 30000), "Plateau settings");
		for (uint y : {10, 22, 32}) Require(Post(Action::Point, 0, TileXY(18, y)), "Plateau control point");
		Calculate();
		const auto &source = Active();
		const auto revision = source.revision;
		const auto cost = source.Cost(false);
		auto copy = RailLayout::FromInvestment(source);
		Require(copy && copy->z == 48 && copy->heading == 2, "Plateau import");
		auto preview = PlanRailDesign(*copy, _current_company);
		Require(preview.valid && preview.lanes.size() == 2, "Plateau preview");
		for (uint lane = 0; lane < 2; ++lane) {
			for (const auto &point : preview.lanes[lane]) Require(point.tile == TileXY(18 + lane, 10 + point.distance / TILE_SIZE) && point.z == 48, "Plateau moved");
		}
		Require(ProjectCommand::Do(DoCommandFlag::QueryCost, copy->anchor, 0, 0, to_underlying(Action::DesignQuote), 0, copy->Encode()).Succeeded(), "Plateau export");
		Require(Active().revision == revision && Active().Cost(false) == cost && Post(Action::Reserve) && Post(Action::Stage), "Source changed or stage failed");
		DoZoomInOutWindow(ZOOM_IN, GetMainWindow());
		DoZoomInOutWindow(ZOOM_IN, GetMainWindow());
	}
	const auto &p = Active();
	Require(p.done == 1 && p.keep == 30000 && p.width == 2 && p.stages.size() == 2 && p.stages[0].spec.level == 0 && p.stages[1].built == 0, "Stage or reserve changed");
	Require(!ReservedSpace(centre, 48, 48) && ReservedSpace(TileXY(19, 30), 48, 48) && ProjectConflict(p) == INVALID_TILE, "Project and map disagree");
	const auto *built = _corridors.Get(p.stages.front().built);
	Require(built && built->tracks.size() == 26 && built->signals.empty(), "Lost tracks");
	for (const auto &[tile, bits] : built->tracks) {
		Require(GetTileMaxZ(tile) == 3 && bits == TrackBits{Track::Y} && MatchesSurfaceTrack(tile, p.owner, bits) && _corridors.At(tile).size() == 1, "Missing plateau rail");
	}
	const Money balance = 1000000 - p.Cost(false) + p.Cost(true);
	if (!output.empty()) {
		Require(company->money == balance && !IsLevelCrossingTile(centre), "Incorrect stage debit");
		if (!start) {
			for (uint x = 15; x <= 22; ++x) {
				const auto cash = company->money;
				const auto t = TileXY(x, 16);
				const auto quote = Command<Commands::BuildRoad>::Do(DoCommandFlag::QueryCost, t, AxisToRoadBits(Axis::X), ROADTYPE_ROAD, DisallowedRoadDirections{}, TownID::Invalid());
				Require(quote.Succeeded() && Command<Commands::BuildRoad>::Post(t, AxisToRoadBits(Axis::X), ROADTYPE_ROAD, DisallowedRoadDirections{}, TownID::Invalid()) && company->money == cash - quote.GetCost(), "Road price or crossing");
			}
		}
		ScrollMainWindowToTile(centre, true);
		_savegame_format = "none";
		SaveCopy(output);
	} else {
		Require(IsLevelCrossingTile(centre) && IsLevelCrossingTile(TileXY(19, 16)) && company->money < balance, "Lost road");
		const Money cash = company->money, due = p.Cost(true);
		Require(Post(Action::All) && p.done == 2 && company->money == cash - due && ProjectConflict(p) == INVALID_TILE, "Crossing prevented completion");
	}
	fmt::print("TEST-001 cost={} credit={} cash={} stages={}\n", p.Cost(false).base(), p.Credit().base(), company->money.base(), p.done);
}

void CheckInvestment(const std::string &input, const std::string &output)
{
	LoadGame(input);
	auto *company = Company::Get(_current_company);
	if (!output.empty()) {
		CheckRollback(input);
		LoadGame(input);
		CheckSupports();
		LoadGame(input);
		CheckBudget();
		LoadGame(input);
		company = Company::Get(_current_company);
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
