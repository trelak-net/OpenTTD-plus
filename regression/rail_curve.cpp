/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_curve.cpp Run real construction commands and trains on a flat map. */

#include "stdafx.h"

#include "blitter/factory.hpp"
#include "core/backup_type.hpp"
#include "gfx_func.h"
#include "palette_func.h"
#include "rail.h"
#include "spritecache.h"
#include "transparency.h"
#include "rail_curve.h"
#include "rail_ramp.h"
#include "bridge_signal.h"
#include "landscape.h"
#include "pbs.h"
#include "road_cmd.h"
#include "tunnelbridge_map.h"
#include "tunnelbridge_cmd.h"
#include "terraform_cmd.h"
#include "water_cmd.h"
#include "rail_curve_gui.h"
#include "rail_gui.h"
#include "rail_map.h"
#include "tilehighlight_func.h"
#include "widgets/rail_widget.h"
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
#include "zoom_func.h"

#include "safeguards.h"

extern void MakeNewgameSettingsLive();
extern Company *DoStartupNewCompany(bool is_ai, CompanyID company);

static void Require(bool ok, const char *message)
{
	if (!ok) throw std::runtime_error(fmt::format("Tick {}. {}", TimerGameTick::counter, message));
}

static void FlatWorld(int year = 1985)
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
	const auto day = TimerGameCalendar::ConvertYMDToDate(TimerGameCalendar::Year{year}, 0, 1);
	TimerGameCalendar::SetDate(day, 0);
	TimerGameEconomy::SetDate(TimerGameEconomy::Date{day.base()}, 0);
	StartupEngines();
}

/** Drive the toolbar and the picker through the same callbacks as a mouse drag. */
static void CheckCurvePicker()
{
	FlatWorld(2024);
	auto *toolbar = ShowBuildRailToolbar(RAILTYPE_RAIL);
	Require(toolbar != nullptr, "Open rail toolbar");
	auto picker = []() { return FindWindowById(WindowClass::BuildRailCurve, TransportType::Rail); };
	toolbar->OnClick({}, WID_RAT_CURVE, 1);
	Require(picker() != nullptr && picker()->IsWidgetLowered(WID_BRC_90), "Default curve selection");
	UpdateTileSelection();

	const auto start = TileXY(30, 30);
	constexpr std::pair<WidgetID, RailCurveShape> shapes[] = {
		{WID_BRC_45, RailCurveShape::Arc45},
		{WID_BRC_90, RailCurveShape::Arc90},
		{WID_BRC_135, RailCurveShape::Arc135},
		{WID_BRC_180, RailCurveShape::Arc180},
		{WID_BRC_S, RailCurveShape::S},
	};
	for (const auto &[id, shape] : shapes) {
		toolbar->OnClick({}, WID_RAT_REMOVE, 1);
		picker()->OnClick({}, id, 1);
		Require(!toolbar->IsWidgetLowered(WID_RAT_REMOVE) && toolbar->IsWidgetLowered(WID_RAT_CURVE), "Curve picker left removal active");
		for (const auto &button : shapes) Require(picker()->IsWidgetLowered(button.first) == (button.first == id), "Wrong curve button selected");
		const auto end = TileXY(37, 30 + RailCurveOffset(shape, 7));
		const Point pt{static_cast<int>(TileX(end) * TILE_SIZE) + 4, static_cast<int>(TileY(end) * TILE_SIZE) + 8};
		toolbar->OnPlaceObject({}, start);
		toolbar->OnPlaceDrag(VPM_X_AND_Y, DDSP_BUILD_RAIL_CURVE, pt);
		toolbar->OnPlaceMouseUp(VPM_X_AND_Y, DDSP_BUILD_RAIL_CURVE, pt, start, end);
		const auto *curve = GetRailCurve(start);
		Require(curve != nullptr && curve->shape == shape && picker() != nullptr, "Build selected curve");
		Require(Command<Commands::ClearArea>::Post(start, start, false), "Clear selected curve");
	}

	picker()->Close();
	Require(!toolbar->IsWidgetLowered(WID_RAT_CURVE) && picker() == nullptr, "Closing picker left tool active");
	toolbar->OnClick({}, WID_RAT_CURVE, 1);
	Require(picker() != nullptr && picker()->IsWidgetLowered(WID_BRC_S), "Forgot curve shape");
	for (auto type : {RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		Require(ShowBuildRailToolbar(type) == toolbar && picker() != nullptr && picker()->IsWidgetLowered(WID_BRC_S), "Changing rail type lost the selection");
	}
	toolbar->OnPlaceObject({}, start);
	Require(IsRailCurveHighlighted(start), "Missing start tile");
	ResetObjectToPlace();
	Require(picker() == nullptr && !IsRailCurveHighlighted(start), "Cancelling a drag left the picker or guides active");
	toolbar->OnClick({}, WID_RAT_CURVE, 1);
	toolbar->OnClick({}, WID_RAT_BUILD_DEPOT, 1);
	Require(picker() == nullptr && toolbar->IsWidgetLowered(WID_RAT_BUILD_DEPOT), "Depot tool left curve picker open");
	toolbar->OnClick({}, WID_RAT_CURVE, 1);
	toolbar->Close();
	Require(picker() == nullptr, "Closing toolbar left curve picker open");
}

static void CheckCurveGuides()
{
	const auto a = TileXY(1, 1), b = TileXY(3, 3);
	Viewport vp{};
	vp.virtual_left = -1024;
	vp.virtual_width = 2048;
	vp.virtual_height = 1024;
	const auto money = Company::Get(_current_company)->money;
	UpdateRailCurveTargets(b, RAILTYPE_ELECTRIC, vp, RailCurveShape::Arc90);
	for (auto end : {a, TileXY(1, 5), TileXY(5, 1), TileXY(5, 5)}) {
		Require(IsRailCurveHighlighted(end), "Missing curve destination");
	}
	Require(!IsRailCurveHighlighted(TileXY(3, 2)), "Off-axis destination");
	const auto far = TileXY(10, 10);
	Require(!IsRailCurveHighlighted(far), "Searched beyond the viewport");
	vp.virtual_top += 512;
	UpdateRailCurveTargets(b, RAILTYPE_ELECTRIC, vp, RailCurveShape::Arc90);
	Require(IsRailCurveHighlighted(far), "Missing destination after scrolling");
	ClearRailCurvePreview();
	Require(!IsRailCurveHighlighted(a) && !IsRailCurveHighlighted(b) && !IsRailCurveHighlighted(far), "Stale guides");
	Require(Company::Get(_current_company)->money == money && _rail_curves.empty(), "Preview built a curve");

	SetTileHeight(b, 2);
	UpdateRailCurveTargets(a, RAILTYPE_RAIL, vp, RailCurveShape::Arc90);
	Require(!IsRailCurveHighlighted(b), "Highlighted a slope");
	ClearRailCurvePreview();
	SetTileHeight(b, 1);

	for (const auto tile : {TileXY(1, 2), TileXY(2, 1)}) {
		Require(Command<Commands::BuildRail>::Post(tile, RAILTYPE_RAIL, Track::X, false), "Block one side");
		UpdateRailCurveTargets(a, RAILTYPE_RAIL, vp, RailCurveShape::Arc90);
		Require(IsRailCurveHighlighted(b) == (tile == TileXY(1, 2)), "Check both sides of the curve");
		ClearRailCurvePreview();
	}
	Require(Command<Commands::ClearArea>::Post(TileXY(1, 1), TileXY(2, 2), false), "Clear obstacles");
}

static void CheckTangents(TileIndex start, TileIndex end, RailCurveShape shape, int angle)
{
	constexpr int half = CurvePoint::TILE / 2;
	for (bool side : {false, true}) {
		const auto curve = MakeRailCurve(start, end, side, shape);
		const auto reverse = MakeRailCurve(end, start, side, shape);
		Require(curve && reverse && curve->start == reverse->start && curve->end == reverse->end, "Reversed drag");
		const auto &a = curve->path.front(), &b = curve->path.back();
		const int turn = std::abs(a.angle - b.angle);
		Require(std::min(turn, 1024 - turn) == angle, "Wrong tangent angle");
		for (const auto *p : {&a, &b}) {
			Require(p->x % (2 * half) + p->y % (2 * half) == half && p->x % half == 0, "Missed edge midpoint");
		}
		std::set<TileIndex> tiles;
		for (const auto &step : curve->steps) Require(tiles.insert(step.tile).second, "Repeated curve tile");
		Require(IsDiagonalTrack(curve->steps.front().track), "Entry track");
		Require(IsDiagonalTrack(curve->steps.back().track) == (angle % 256 == 0), "Exit track");
	}
}

static void CheckBends()
{
	using Shape = RailCurveShape;
	const auto start = TileXY(30, 30);
	Require(!MakeRailCurve(start, TileXY(32, 31), false, static_cast<Shape>(255)), "Invalid curve shape");
	Require(!MakeRailCurve(TileXY(1, 1), TileXY(9, 1), false, Shape::Arc180), "Bend outside map");
	constexpr std::pair<Shape, int> angles[] = {{Shape::Arc45, 128}, {Shape::Arc135, 384}, {Shape::Arc180, 512}, {Shape::S, 0}};
	for (const auto &[shape, angle] : angles) {
		const auto target = TileXY(37, shape == Shape::Arc180 ? 30 : 33);
		Viewport vp{};
		vp.virtual_left = -1024;
		vp.virtual_top = 3000;
		vp.virtual_width = vp.virtual_height = 2048;
		UpdateRailCurveTargets(start, RAILTYPE_RAIL, vp, shape);
		Require(IsRailCurveHighlighted(target) && !IsRailCurveHighlighted(TileXY(37, 37)), "Shape-specific guides");
		ClearRailCurvePreview();

		for (int run = 2; run <= 20; ++run) {
			const int offset = RailCurveOffset(shape, run);
			for (int dx : {-run, run}) {
				for (int dy : {-offset, offset}) {
					CheckTangents(start, TileAddWrap(start, dx, dy), shape, angle);
					CheckTangents(start, TileAddWrap(start, dy, dx), shape, angle);
				}
			}
		}

		for (bool side : {false, true}) {
			Require(Command<Commands::BuildRailCurve>::Post(target, start, RAILTYPE_ELECTRIC, side, shape), "Build electric bend");
			const auto *curve = GetRailCurve(start);
			Require(curve && curve->shape == shape && curve->supports.size() > 1, "Missing curve or supports");
			const auto middle = curve->steps[curve->steps.size() / 2].tile;
			Require(Command<Commands::ClearArea>::Post(middle, middle, false) && _rail_curves.empty(), "Clear bend");
		}
	}
}

static void CheckConstruction()
{
	const auto a = TileXY(1, 1), b = TileXY(3, 3);
	auto build = [](TileIndex from, TileIndex to, bool side) {
		return Command<Commands::BuildRailCurve>::Post(to, from, RAILTYPE_RAIL, side, RailCurveShape::Arc90);
	};
	Require(!build(a, a, false) && !build(a, TileXY(3, 2), true), "Invalid endpoints");
	/* This same drag gives the shortest 45 degree curve near the map edge. */
	CheckTangents(a, TileXY(3, 2), RailCurveShape::Arc45, 128);
	Require(RailCurveSide(a, TileXY(9, 1), {8, 12}) && !RailCurveSide(a, TileXY(9, 1), {8, 4}), "Half turn along X");
	Require(RailCurveSide(a, TileXY(1, 9), {12, 8}) && !RailCurveSide(a, TileXY(1, 9), {4, 8}), "Half turn along Y");
	Require(RailCurveSide(a, b, {12, 4}) && !RailCurveSide(a, b, {4, 12}), "Left and right");
	Require(RailCurveSide(b, a, {12, 4}), "Reverse drag");
	Require(RailCurveSide(TileXY(1, 3), TileXY(3, 1), {12, 12}) && !RailCurveSide(TileXY(3, 1), TileXY(1, 3), {4, 4}), "Top and bottom");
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

static bool BuildSignal(TileIndex tile, Track track, SignalType type, SignalVariant variant, bool convert = false)
{
	return Command<Commands::BuildSignal>::Post(tile, track, type, variant, convert, false, false, SignalType::Block, SignalType::PathOneWay, 0, 0);
}

/** Use the same shared tile for Ctrl, the Remove button and Demolition. */
static void CheckCurveRemoval()
{
	FlatWorld(2024);
	const auto a = TileXY(24, 24), b = TileXY(24, 25);
	auto build = [](TileIndex start) {
		Require(Command<Commands::BuildRailCurve>::Post(TileAddWrap(start, 7, 3), start, RAILTYPE_RAIL, true, RailCurveShape::S), "Build S-curve");
	};
	build(a);
	build(b);
	const auto &steps = GetRailCurve(a)->steps;
	const auto shared = std::ranges::find_if(steps, [](const auto &step) { return GetRailCurveLocations(step.tile).size() == 2; });
	Require(shared != steps.end(), "Missing shared S-curve tile");
	const auto tile = shared->tile;
	const std::set<RailCurveID> both{GetRailCurve(a)->ID(), GetRailCurve(b)->ID()};
	for (const auto &route : GetRailCurveLocations(tile)) {
		Require(!IsRailDragRemovalTarget(tile, route.step->track), "Drag targeted a parallel curve");
	}
	auto *toolbar = ShowBuildRailToolbar(RAILTYPE_RAIL);
	toolbar->OnClick({}, WID_RAT_CURVE, 1);
	auto *picker = FindWindowById(WindowClass::BuildRailCurve, TransportType::Rail);
	Require(picker != nullptr, "Open curve picker for removal");
	picker->OnClick({}, WID_BRC_45, 1);
	auto &vp = *GetMainWindow()->viewport;
	AutoRestoreBackup left(vp.virtual_left);
	AutoRestoreBackup top(vp.virtual_top);
	AutoRestoreBackup cursor(_cursor.pos, Point{320, 400});
	AutoRestoreBackup input(_input_pressed, ControlInputs{});
	auto hover = [&](TileIndex start) {
		const auto &path = GetRailCurve(start)->path;
		auto p = std::ranges::find_if(path, [tile](const auto &point) { return point.Tile() == tile; });
		Require(p != path.end(), "Missing centre line on shared tile");
		const auto pos = RemapCoords(p->X(), p->Y(), p->Z());
		vp.virtual_left = pos.x - ScaleByZoom(_cursor.pos.x - vp.left, vp.zoom);
		vp.virtual_top = pos.y - ScaleByZoom(_cursor.pos.y - vp.top, vp.zoom);
		UpdateTileSelection();
	};
	auto ctrl = [](bool down) {
		_input_pressed.Set(ControlInput::Ctrl, down);
		HandleCtrlChanged();
		UpdateTileSelection();
	};
	hover(a);
	Require(_thd.removal_curves.empty(), "Removal preview in build mode");
	ctrl(true);
	Require(_thd.removal_curves == std::set{GetRailCurve(a)->ID()}, "Ctrl missed the first curve");
	hover(b);
	Require(_thd.removal_curves == std::set{GetRailCurve(b)->ID()}, "Ctrl did not switch within the same tile");
	ctrl(false);
	Require(_thd.removal_curves.empty() && picker->IsWidgetLowered(WID_BRC_45), "Ctrl release lost the original shape");
	toolbar->OnClick({}, WID_RAT_REMOVE, 1);
	UpdateTileSelection();
	Require(_thd.removal_curves == std::set{GetRailCurve(b)->ID()}, "Remove button selected another curve");
	toolbar->OnClick({}, WID_RAT_REMOVE, 1);
	ctrl(true);
	picker->OnClick({}, WID_BRC_S, 1);
	Require(toolbar->IsWidgetLowered(WID_RAT_REMOVE), "Changing the shape cancelled Ctrl");
	HandleViewportClicked(vp, _cursor.pos.x, _cursor.pos.y);
	ctrl(false);
	Require(GetRailCurve(a) && !GetRailCurve(b) && ValidateRailCurveTracks(), "Ctrl removed the wrong curve");
	build(b);

	toolbar->OnClick({}, WID_RAT_DEMOLISH, 1);
	hover(a);
	Require(_thd.removal_curves == both, "Demolition missed a curve");
	toolbar->OnPlaceObject({}, a);
	UpdateTileSelection();
	Require(_thd.removal_curves == std::set{GetRailCurve(a)->ID()}, "Demolition reached outside the selection");
	/* The rectangle contains both starts. Its diagonal runs from a to
	 * empty ground at (23, 25), away from the rest of the two curves. */
	const Point end{23 * TILE_SIZE, 25 * TILE_SIZE};
	toolbar->OnPlaceDrag(VPM_X_AND_Y, DDSP_DEMOLISH_AREA, end);
	UpdateTileSelection();
	Require(_thd.removal_curves == both, "Drag missed a curve");
	_input_pressed.Set(ControlInput::Left);
	ctrl(true);
	Require(_thd.diagonal && _thd.removal_curves == std::set{GetRailCurve(a)->ID()}, "Diagonal drag selected an adjacent curve");
	ctrl(false);
	_input_pressed.Reset(ControlInput::Left);
	ResetObjectToPlace();
	Require(_thd.removal_curves.empty() && _rail_curves.size() == 2, "Cancelled demolition");

	const auto track = GetRailCurve(b)->steps.front().track;
	Require(TryReserveTrack(b, track), "Reserve remote end of second curve");
	const auto money = Company::Get(_current_company)->money;
	Require(!Command<Commands::ClearArea>::Post(tile, tile, false), "Demolished a reserved curve");
	Require(GetRailCurveLocations(tile).size() == 2 && Company::Get(_current_company)->money == money, "Partial demolition of shared tile");
	UnreserveTrack(b, track);
	toolbar->OnClick({}, WID_RAT_DEMOLISH, 1);
	toolbar->OnPlaceMouseUp(VPM_X_AND_Y, DDSP_DEMOLISH_AREA, GetTileBelowCursor(), tile, tile);
	UpdateTileSelection();
	Require(_rail_curves.empty() && IsTileType(tile, TileType::Clear) && _thd.removal_curves.empty(), "Demolition left a curve behind");
	toolbar->Close();
}

/** The two routes must stay independent on every shared tile. */
static void CheckParallelCurves()
{
	using Shape = RailCurveShape;
	const auto start = TileXY(24, 24);
	const auto original = Company::Get(_current_company)->infrastructure.rail;
	struct Pair {
		Shape shape;
		int run, dx, dy, other_run;
	};
	constexpr Pair pairs[] = {
		{Shape::S, 7, 0, 1, 7},
		{Shape::S, 7, 0, -1, 8},
		{Shape::Arc45, 7, 0, 1, 7},
		{Shape::Arc45, 7, 0, -1, 8},
		{Shape::Arc90, 6, 0, -1, 7},
		{Shape::Arc135, 7, -1, 0, 9},
		{Shape::Arc180, 7, -1, 0, 9},
	};
	for (const auto &[shape, run, dx, dy, other_run] : pairs) {
		const auto end = TileAddWrap(start, run, RailCurveOffset(shape, run));
		const auto other = TileAddWrap(start, dx, dy);
		const auto target = TileAddWrap(other, other_run, RailCurveOffset(shape, other_run));
		const bool side = shape != Shape::Arc135;
		auto build = [&](TileIndex from, TileIndex to) {
			return Command<Commands::BuildRailCurve>::Post(to, from, RAILTYPE_ELECTRIC, side, shape);
		};
		Require(build(start, end), "First parallel curve");
		Require(!build(start, end), "Duplicate curve");
		Require(Command<Commands::BuildRailCurve>::Do({}, target, other, RAILTYPE_RAIL, side, shape).Failed(), "Mixed rail types on one tile");
		Viewport vp{};
		vp.virtual_left = -2048;
		vp.virtual_top = 2048;
		vp.virtual_width = vp.virtual_height = 4096;
		UpdateRailCurveTargets(other, RAILTYPE_ELECTRIC, vp, shape);
		Require(IsRailCurveHighlighted(target), "Missing parallel destination");
		ClearRailCurvePreview();
		Require(build(target, other), "Second curve in reverse drag direction");

		const auto &steps = GetRailCurve(start)->steps;
		const auto shared = std::ranges::find_if(steps, [](const auto &step) { return GetRailCurveLocations(step.tile).size() == 2; });
		Require(shared != steps.end() && ValidateRailCurveTracks(), "Missing shared tile");
		const auto tile = shared->tile;
		const auto adjacent = std::prev(shared)->tile;
		const auto first = shared->track;
		auto remaining = GetTrackBits(tile);
		remaining.Reset(first);
		const auto second = TrackBitsToTrack(remaining);
		Require(GetRailCurve(tile, first) == GetRailCurve(start) && GetRailCurve(tile, second) == GetRailCurve(other), "Wrong route on shared tile");
		if (shape == Shape::S && other_run == run) {
			for (const auto &location : GetRailCurveLocations(tile)) {
				const auto &path = location.curve->path;
				const auto p = std::ranges::find_if(path, [tile](const auto &sample) { return sample.Tile() == tile; });
				Require(p != path.end() && PickRailCurveTrack(tile, {p->X() & int(TILE_UNIT_MASK), p->Y() & int(TILE_UNIT_MASK)}) == location.step->track, "Picked the other curve");
			}
		}

		const auto signals = Company::Get(_current_company)->infrastructure.signal;
		Require(BuildSignal(tile, first, SignalType::Block, SignalVariant::Electric), "Block signals on a curve");
		Require(BuildSignal(tile, second, SignalType::Path, SignalVariant::Semaphore), "Path signal on the other curve");
		Require(Company::Get(_current_company)->infrastructure.signal == signals + 3, "Shared signal count");
		Require(BuildSignal(tile, second, SignalType::PathOneWay, SignalVariant::Electric, true), "Convert a curve signal");
		Require(GetSignalType(tile, first) == SignalType::Block && GetSignalType(tile, second) == SignalType::PathOneWay, "Changed adjacent signal");
		Require(Command<Commands::RemoveSignal>::Post(tile, second) && HasSignalOnTrack(tile, first), "Remove one signal");
		Require(BuildSignal(tile, second, SignalType::Path, SignalVariant::Semaphore), "Restore path signal");
		Require(TryReserveTrack(tile, first) && TryReserveTrack(tile, second), "Independent reservations");
		Require(Command<Commands::RemoveRail>::Do({}, tile, first).Failed(), "Removed reserved curve");
		UnreserveTrack(tile, first);
		Require(Command<Commands::LandscapeClear>::Do({}, tile).Failed(), "Cleared reserved second track");
		Require(Command<Commands::RemoveRail>::Post(tile, first), "Remove one curve");
		Require(!GetRailCurve(start) && GetRailCurve(tile) == GetRailCurve(other) && GetRailReservationTrackBits(tile) == second, "Damaged neighbouring curve");
		UnreserveTrack(tile, second);

		/* Restore from the saved tracks after removing the curve that
		 * determined which side of the corner the second track took. */
		ClearRailCurves();
		Require(RestoreRailCurve(other, target, side, shape) && ValidateRailCurveTracks(), "Restore single remaining route");
		Require(GetRailCurve(tile, second) == GetRailCurve(other), "Lost the saved half track");
		Require(HasSignalOnTrack(tile, second) && GetSignalVariant(tile, second) == SignalVariant::Semaphore, "Lost signal on the surviving curve");
		Require(build(start, end), "Rebuild next to preserved curve");
		const auto one = Command<Commands::LandscapeClear>::Do({}, start);
		const auto two = Command<Commands::LandscapeClear>::Do({}, other);
		const auto [cost, extra] = Command<Commands::ClearArea>::Do({}, adjacent, tile, false);
		Require(one.Succeeded() && two.Succeeded() && cost.Succeeded() && extra == 0 && cost.GetCost() == one.GetCost() + two.GetCost(), "Parallel demolition quote");
		const auto money = Company::Get(_current_company)->money;
		Require(Command<Commands::ClearArea>::Post(adjacent, tile, false), "Clear both curves");
		Require(_rail_curves.empty() && Company::Get(_current_company)->money == money - cost.GetCost(), "Parallel demolition cost");
		Require(Company::Get(_current_company)->infrastructure.rail == original, "Parallel infrastructure count");
		Require(Company::Get(_current_company)->infrastructure.signal == signals, "Signals left after demolition");
	}

	/* The native tracks are separate, but the beds overlap near the exit. */
	Require(Command<Commands::BuildRailCurve>::Post(TileXY(29, 26), start, RAILTYPE_RAIL, true, Shape::Arc45), "Build clearance test");
	Require(!Command<Commands::BuildRailCurve>::Post(TileXY(33, 29), TileXY(25, 26), RAILTYPE_RAIL, true, Shape::Arc45), "Overlapping track beds");
	Require(Command<Commands::ClearArea>::Post(start, start, false) && _rail_curves.empty(), "Clear test curve");
}

/** Replay the clearance maps in both construction orders. All track types
 * use the same gap, including the space for a future electric mast. */
static void CheckClearance()
{
	using Shape = RailCurveShape;
	const auto start = TileXY(24, 24);
	const auto original = Company::Get(_current_company)->infrastructure.rail;
	constexpr RailType types[] = {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV};
	struct Layout {
		Shape shape;
		int run, x, y;
		Track track;
		bool clear;
	};
	constexpr Layout layouts[] = {
		{Shape::Arc45, 7, 27, 25, Track::Y, false},
		{Shape::Arc90, 7, 26, 25, Track::Y, false},
		{Shape::Arc135, 7, 28, 28, Track::Y, false},
		{Shape::Arc180, 7, 27, 28, Track::Y, false},
		{Shape::Arc180, 7, 27, 28, Track::X, false},
		{Shape::S, 7, 27, 26, Track::Y, false},
		{Shape::S, 15, 28, 24, Track::Y, false},
		/* These half tracks stop just short of ten units from the turn. */
		{Shape::Arc180, 7, 23, 25, Track::Lower, false},
		{Shape::Arc180, 7, 23, 25, Track::Left, false},
		{Shape::Arc180, 7, 32, 25, Track::Upper, false},
		{Shape::Arc180, 7, 32, 25, Track::Right, false},
		{Shape::Arc180, 7, 26, 26, Track::X, true},
		{Shape::Arc180, 7, 26, 26, Track::Upper, true},
		{Shape::Arc90, 7, 23, 24, Track::X, true},
	};
	auto remove = [](TileIndex tile) { Require(Command<Commands::ClearArea>::Post(tile, tile, false), "Clear test track"); };
	for (auto type : types) {
		for (const auto &[shape, run, x, y, track, clear] : layouts) {
			const auto end = TileAddWrap(start, run, RailCurveOffset(shape, run));
			const auto tile = TileXY(x, y);
			auto bend = [&]() { return Command<Commands::BuildRailCurve>::Post(end, start, type, shape != Shape::Arc135, shape); };
			auto straight = [&]() { return Command<Commands::BuildRail>::Post(tile, type, track, false); };
			Require(bend(), "Build before straight");
			Require(straight() == clear, "Straight clearance");
			if (clear) remove(tile);
			remove(start);
			Require(straight(), "Build before curve");
			Require(bend() == clear, "Curve clearance");
			if (clear) remove(start);
			remove(tile);
		}
		const auto end = TileXY(31, 24);
		Require(Command<Commands::BuildRailCurve>::Post(end, start, type, true, Shape::Arc180), "First half turn");
		for (auto other : types) {
			auto opposing = [&](int row) {
				return Command<Commands::BuildRailCurve>::Do({}, TileXY(31, row), TileXY(24, row), other, false, Shape::Arc180).Succeeded();
			};
			Require(!opposing(31) && opposing(32), "Opposing turns on separate tiles");
			Require(!Command<Commands::BuildRail>::Post(TileXY(23, 25), other, Track::X, false), "Mixed track clearance");
		}
		Require(Command<Commands::BuildRailCurve>::Post(TileXY(31, 23), TileXY(24, 23), type, false, Shape::Arc180), "Join two half turns");
		remove(TileXY(24, 23));
		remove(start);
	}

	Require(Command<Commands::BuildRailCurve>::Post(TileXY(30, 30), TileXY(23, 23), RAILTYPE_RAIL, true, Shape::Arc90), "Build quarter turn");
	Require(!Command<Commands::BuildRailCurve>::Post(TileXY(28, 31), TileXY(25, 24), RAILTYPE_RAIL, false, Shape::Arc45), "False junction between turns");
	remove(TileXY(23, 23));

	/* A drag stops before the conflict. The curve tool must check the
	 * neighbouring track even after the last curve has been removed. */
	auto bend = [&]() { return Command<Commands::BuildRailCurve>::Post(TileXY(31, 27), start, RAILTYPE_RAIL, true, Shape::S); };
	Require(bend(), "S-curve before drag");
	Require(Command<Commands::BuildRailLong>::Post(TileXY(27, 26), TileXY(27, 29), RAILTYPE_RAIL, Track::Y, false, false), "Drag straight towards S");
	Require(IsPlainRailTile(TileXY(27, 27)) && IsTileType(TileXY(27, 26), TileType::Clear), "Drag crossed clearance limit");
	remove(start);
	Require(Command<Commands::BuildRail>::Post(TileXY(27, 26), RAILTYPE_RAIL, Track::Y, false), "Stale clearance after removal");
	Viewport vp{};
	vp.virtual_left = -2048;
	vp.virtual_top = 2048;
	vp.virtual_width = vp.virtual_height = 4096;
	UpdateRailCurveTargets(start, RAILTYPE_RAIL, vp, Shape::S);
	Require(!IsRailCurveHighlighted(TileXY(31, 27)), "Offered obstructed S-curve");
	ClearRailCurvePreview();
	Require(Command<Commands::ClearArea>::Post(TileXY(27, 26), TileXY(27, 29), false), "Clear dragged track");
	Require(_rail_curves.empty() && Company::Get(_current_company)->infrastructure.rail == original, "Clearance accounting");
}

/** Switch rail tools without moving the pointer off the shared approach. */
static void CheckTurnoutRemovalPreview()
{
	FlatWorld(2024);
	const auto first = TileXY(24, 24), last = TileXY(33, 24);
	Require(Command<Commands::BuildRailLong>::Post(last, first, RAILTYPE_RAIL, Track::X, false, true), "Turnout preview straight");
	Require(Command<Commands::BuildRailCurve>::Post(TileXY(30, 30), first, RAILTYPE_RAIL, true, RailCurveShape::Arc90), "Turnout preview curve");
	auto *toolbar = ShowBuildRailToolbar(RAILTYPE_RAIL);
	auto &vp = *GetMainWindow()->viewport;
	AutoRestoreBackup left(vp.virtual_left);
	AutoRestoreBackup top(vp.virtual_top);
	AutoRestoreBackup cursor(_cursor.pos, Point{320, 400});
	AutoRestoreBackup input(_input_pressed, ControlInputs{});
	const auto fork = GetRailCurve(first)->TurnoutAt(first)->fork;
	std::set<TileIndex> straight;
	for (const auto tile : TileArea(first, fork)) straight.insert(tile);
	auto hover = [&](TileIndex tile, int y = 8) {
		const auto pos = RemapCoords(TileX(tile) * TILE_SIZE + 4, TileY(tile) * TILE_SIZE + y, GetTilePixelZ(tile));
		vp.virtual_left = pos.x - ScaleByZoom(_cursor.pos.x - vp.left, vp.zoom);
		vp.virtual_top = pos.y - ScaleByZoom(_cursor.pos.y - vp.top, vp.zoom);
		UpdateTileSelection();
	};
	toolbar->OnClick({}, WID_RAT_AUTORAIL, 1);
	hover(first);
	Require(_thd.removal_curves.empty() && _thd.removal_straights.empty(), "Autorail selected a branch in construction mode");
	auto ctrl = [](bool down) {
		_input_pressed.Set(ControlInput::Ctrl, down);
		HandleCtrlChanged();
		UpdateTileSelection();
	};
	ctrl(true);
	auto straight_selected = [&] {
		return _thd.removal_curves.empty() && _thd.removal_straights == straight && (_thd.drawstyle & HT_DIR_MASK) == HT_DIR_X;
	};
	Require(straight_selected(), "Ctrl missed the straight on the shared approach");
	for (const auto tile : straight) {
		hover(tile);
		Require(straight_selected(), "Only part of the straight was highlighted");
	}
	hover(fork, 15);
	Require(_thd.removal_curves == std::set{GetRailCurve(first)->ID()} && _thd.removal_straights.empty(), "Autorail missed the diverging branch");
	hover(fork);
	Require(straight_selected(), "Autorail did not switch within the same tile");
	hover(last);
	Require(_thd.removal_curves.empty() && _thd.removal_straights.empty(), "Preview followed the straight past the turnout");
	hover(first);
	toolbar->OnPlaceObject(GetTileBelowCursor(), first);
	toolbar->OnPlaceDrag(VPM_RAILDIRS, DDSP_PLACE_RAIL, {25 * TILE_SIZE + 4, 24 * TILE_SIZE + 8});
	UpdateTileSelection();
	Require(_thd.removal_straights.empty() && _thd.removal_curves.empty(), "A drag short of the points selected the straight");
	toolbar->OnPlaceDrag(VPM_RAILDIRS, DDSP_PLACE_RAIL, GetTileBelowCursor());
	UpdateTileSelection();
	Require(straight_selected(), "Returning to the first tile lost the straight preview");
	toolbar->OnPlaceMouseUp(VPM_RAILDIRS, DDSP_PLACE_RAIL, GetTileBelowCursor(), first, first);
	Require(GetRailCurve(first) && GetStraightOnCurve(first) == Track::Invalid, "Autorail did not remove the selected straight");
	Require(Command<Commands::BuildRail>::Post(fork, RAILTYPE_RAIL, Track::X, false), "Restore preview straight");
	ResetObjectToPlace();
	toolbar->OnClick({}, WID_RAT_BUILD_X, 1);
	hover(first);
	Require(straight_selected(), "Straight tool missed the shared approach");
	ctrl(false);
	Require(_thd.removal_straights.empty(), "Ctrl release left a red straight");
	ctrl(true);
	hover(fork, 15);
	Require(_thd.removal_curves == std::set{GetRailCurve(first)->ID()}, "Straight tool missed the diverging branch");
	ctrl(false);
	Require(_thd.removal_curves.empty(), "Ctrl release left a red curve");
	ctrl(true);
	toolbar->OnPlaceObject(GetTileBelowCursor(), fork);
	const auto method = VPM_FIX_Y | VPM_RAILDIRS;
	toolbar->OnPlaceDrag(method, DDSP_PLACE_RAIL, {33 * TILE_SIZE, 24 * TILE_SIZE});
	UpdateTileSelection();
	Require(straight_selected(), "Drag away from the points missed the shared approach");
	toolbar->OnPlaceDrag(method, DDSP_PLACE_RAIL, {24 * TILE_SIZE, 24 * TILE_SIZE});
	UpdateTileSelection();
	Require(straight_selected(), "Reverse drag missed the straight");
	toolbar->OnPlaceDrag(method, DDSP_PLACE_RAIL, GetTileBelowCursor());
	UpdateTileSelection();
	Require(_thd.removal_curves == std::set{GetRailCurve(first)->ID()} && _thd.removal_straights.empty(), "Returning to one tile lost the branch under the pointer");
	toolbar->OnPlaceMouseUp(method, DDSP_PLACE_RAIL, _thd.selend, fork, fork);
	Require(!GetRailCurve(first) && GetTrackBits(fork) == Track::X, "Single click did not remove the selected curve");
	ResetObjectToPlace();
	toolbar->Close();

	/* A perpendicular track interrupts the line. A second tile carries both tracks. */
	const auto gap = TileXY(28, 24), crossing = TileXY(30, 24);
	Require(Command<Commands::RemoveRail>::Post(gap, Track::X), "Open a gap");
	for (const auto t : {gap, crossing}) Require(Command<Commands::BuildRail>::Post(t, RAILTYPE_RAIL, Track::Y, false), "Build a perpendicular track");
	Require(Command<Commands::RemoveRailLong>::Post(last, first, Track::X), "Remove a line across other tracks");
	for (auto t : TileArea(first, last)) {
		if (t == gap || t == crossing) {
			Require(IsPlainRailTile(t) && GetTrackBits(t) == Track::Y, "Removed the perpendicular track");
		} else {
			Require(IsTileType(t, TileType::Clear), "Skipped a matching straight");
		}
	}
}

/** Check the separation from the other branch in both construction orders. */
static void CheckTurnoutExit()
{
	FlatWorld(2024);
	const auto original = Company::Get(_current_company)->infrastructure.rail;
	const auto a = TileXY(24, 27);
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		for (int side : {-1, 1}) {
			const auto b = TileXY(26, 27 + 2 * side);
			const auto fork = TileXY(25, 27), next = TileXY(26, 27);
			const auto away = side > 0 ? Track::Upper : Track::Right;
			const auto inward = side > 0 ? Track::Right : Track::Upper;
			auto bend = [&] { return Command<Commands::BuildRailCurve>::Post(b, a, type, true, RailCurveShape::Arc90); };
			auto build = [&](TileIndex tile, Track track) { return Command<Commands::BuildRail>::Post(tile, type, track, false); };
			Require(bend(), "Build tight curve");
			Require(!build(next, away), "Disconnected half track too close to curve");
			Require(build(fork, Track::X), "Open the through route");
			Require(!build(next, inward) && !build(next, Track::Y), "Track towards the curve bypassed clearance");
			Require(!build(next, TrackToOppositeTrack(away)), "Unconnected track used the turnout exit");
			Require(HasRailCurveClearance(next, away) && build(next, away), "Turn away immediately after the points");
			Require(Command<Commands::RemoveRail>::Post(fork, inward), "Remove the curved branch");
			Require(GetTrackBits(next) == away && GetTrackBits(fork) == Track::X, "Lost the exit track");
			Require(bend() && ValidateRailCurveTracks(), "Build the same turnout with the curve last");
			Require(Command<Commands::RemoveRail>::Post(next, away), "Remove the exit");

			/* The diagonal entrance to a 45 degree curve can approach the
			 * other branch, even when the rest of the curve clears it. */
			using Shape = RailCurveShape;
			auto turn = [&](Shape shape, int dx, int dy, bool tangent = true) {
				return Command<Commands::BuildRailCurve>::Post(TileXY(26 + dx, 27 + side * dy), next, type, tangent, shape);
			};
			Require(!turn(Shape::Arc45, 2, 1, false), "Diagonal entrance too close to the other branch");
			Require(!turn(Shape::Arc180, 0, 3), "Return curve crossed the other branch");
			Require(turn(Shape::Arc180, 0, 4) && ValidateRailCurveTracks(), "Clear return curve");
			Require(Command<Commands::ClearArea>::Post(next, next, false), "Remove return curve");
			Require(turn(Shape::Arc90, 1, 1), "Tight turn towards the same side");
			Require(Command<Commands::ClearArea>::Post(next, next, false), "Remove tight turn");
			Require(Command<Commands::RemoveRail>::Post(fork, Track::X) && !build(next, away), "Exit remained open without a through route");
			Require(!turn(Shape::Arc90, 1, -1) && !turn(Shape::S, 2, 1), "Disconnected curve used the turnout exit");
			Require(Command<Commands::ClearArea>::Post(a, next, false), "Clear turnout and exit");
		}
	}
	Require(_rail_curves.empty() && Company::Get(_current_company)->infrastructure.rail == original, "Turnout exit accounting");
}

/** Pair every two-tile bend with every exit shape on both sides of the
 * through route. Two of the short return curves cross the first branch. */
static void CheckTurnoutCurvePairs()
{
	using Shape = RailCurveShape;
	struct Bend {
		Shape shape;
		int x, y;
	};
	constexpr Bend bends[] = {{Shape::Arc45, 2, 1}, {Shape::Arc90, 2, 2}, {Shape::Arc135, 1, 2}, {Shape::Arc180, 0, 2}, {Shape::S, 2, 1}};
	const auto a = TileXY(24, 27);
	const auto original = Company::Get(_current_company)->infrastructure.rail;
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		for (const auto &first : bends) {
			const auto b = TileAddWrap(a, first.x, first.y);
			auto build = [&] { return Command<Commands::BuildRailCurve>::Post(b, a, type, true, first.shape); };
			Require(build(), "First curve");
			const auto turnout = GetRailCurve(a)->TurnoutAt(a).value();
			const auto next = TileAddByDiagDir(turnout.fork, turnout.direction);
			Require(Command<Commands::BuildRail>::Post(turnout.fork, type, turnout.straight, false), "Open the through route");
			for (const auto &second : bends) {
				for (int side : {-1, 1}) {
					const auto end = TileAddWrap(next, second.x, side * second.y);
					const bool clear = !(side > 0 && second.shape == Shape::Arc180 && (first.shape == Shape::Arc90 || first.shape == Shape::S));
					auto extend = [&] { return Command<Commands::BuildRailCurve>::Post(end, next, type, true, second.shape); };
					Require(extend() == clear, "Clearance after the points");
					if (clear) {
						Require(ValidateRailCurveTracks(), "Invalid turnout exit");
						Require(Command<Commands::ClearArea>::Post(next, next, false) && GetRailCurve(a), "Cleared both branches");
					}
					Require(Command<Commands::RemoveRail>::Post(turnout.fork, turnout.bend), "Remove first branch");
					Require(extend(), "Build the exit curve first");
					Require(build() == clear, "Clearance in reverse construction order");
					Require(ValidateRailCurveTracks(), "Invalid exit after reverse construction");
					Require(Command<Commands::ClearArea>::Post(next, next, false), "Clear second curve");
					if (!clear) Require(build(), "Restore first branch");
				}
			}
			Require(Command<Commands::ClearArea>::Post(a, turnout.fork, false), "Clear turnout");
		}
	}
	Require(_rail_curves.empty() && Company::Get(_current_company)->infrastructure.rail == original, "Turnout pair accounting");
}

static std::optional<CurvedTurnout> GetCurvedTurnout(TileIndex tile)
{
	const auto routes = GetRailCurveLocations(tile);
	if (routes.size() != 2) return std::nullopt;
	return FindCurvedTurnout(*routes[0].curve, *routes[1].curve);
}

/** Build each pair from a common tangent. Test both drag directions and
 * the cost of clearing the same piece of track through either branch. */
static void CheckCurvedTurnouts()
{
	FlatWorld(2024);
	using Shape = RailCurveShape;
	constexpr Shape shapes[] = {Shape::Arc45, Shape::Arc90, Shape::Arc135, Shape::Arc180, Shape::S};
	const auto a = TileXY(24, 27);
	auto end = [a](Shape shape, int side) {
		constexpr int run = 6;
		const int offset = RailCurveOffset(shape, run);
		const bool transverse = shape == Shape::Arc135 || shape == Shape::Arc180;
		return TileAddWrap(a, transverse ? offset : run, side * (transverse ? run : offset));
	};
	const auto original = Company::Get(_current_company)->infrastructure.rail;
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		for (auto first : shapes) {
			const auto b = end(first, -1);
			for (auto second : shapes) {
				const auto c = end(second, 1);
				auto build = [&] { return Command<Commands::BuildRailCurve>::Post(a, b, type, true, first); };
				auto extend = [&] { return Command<Commands::BuildRailCurve>::Post(c, a, type, true, second); };
				Require(build() && extend() && ValidateRailCurveTracks(), "Two curves on one approach");
				const auto junction = GetCurvedTurnout(a).value();
				Require(IsSharedCurveTile(junction.fork) && GetStraightOnCurve(a) == Track::Invalid, "Wrong turnout type");
				Require(!BuildSignal(a, Track::X, SignalType::Path, SignalVariant::Electric), "Signal on common track");
				Require(!BuildSignal(junction.fork, junction.branches[0], SignalType::Block, SignalVariant::Electric), "Signal on points");
				Require(TryReserveTrack(junction.fork, junction.branches[0]), "Reserve first branch");
				Require(!TryReserveTrack(junction.fork, junction.branches[1]), "Conflicting reservation on second branch");
				Require(!Command<Commands::ClearArea>::Post(a, a, false), "Removed occupied points");
				UnreserveTrack(junction.fork, junction.branches[0]);

				const auto &branch = *GetRailCurve(b);
				const auto track = GetRailCurveLocations(a)[0].curve == &branch ? junction.branches[0] : junction.branches[1];
				Require(Command<Commands::RemoveRail>::Post(junction.fork, track), "Remove one branch at the points");
				Require(!GetRailCurve(b) && GetRailCurve(c) == GetRailCurve(a) && ValidateRailCurveTracks(), "Damaged surviving curve");
				Require(build() && ValidateRailCurveTracks(), "Reverse construction order");
				const auto money = Company::Get(_current_company)->money;
				const auto quote = Command<Commands::LandscapeClear>::Do({}, a);
				Require(quote.Succeeded() && Command<Commands::ClearArea>::Post(a, a, false), "Demolish shared tile");
				Require(_rail_curves.empty() && IsTileType(a, TileType::Clear) && Company::Get(_current_company)->money == money - quote.GetCost(), "Shared approach charged twice");
			}
		}
	}
	Require(Company::Get(_current_company)->infrastructure.rail == original, "Two-curve turnout accounting");

	const auto b = TileXY(30, 33), c = TileXY(34, 37);
	auto bend = [a](TileIndex destination, RailType type = RAILTYPE_RAIL) {
		return Command<Commands::BuildRailCurve>::Post(destination, a, type, true, Shape::Arc90);
	};
	Require(bend(b), "Inner curve");
	Require(BuildSignal(a, Track::X, SignalType::Block, SignalVariant::Electric) && !bend(c), "Built over a signal");
	Require(Command<Commands::RemoveSignal>::Post(a, Track::X), "Clear approach signal");
	Require(TryReserveTrack(a, Track::X) && !bend(c), "Built over a reservation");
	UnreserveTrack(a, Track::X);
	Require(!bend(c, RAILTYPE_ELECTRIC) && !bend(b), "Mixed or duplicate branch");
	const auto d = TileXY(30, 21);
	Require(bend(c) && bend(d) && ValidateRailCurveTracks(), "Third curve on a shared approach");
	Require(GetRailCurveLocations(a).size() == 3 && !BuildSignal(a, Track::X, SignalType::Path, SignalVariant::Electric), "Signal on three shared routes");
	Require(Command<Commands::RemoveRail>::Post(d, Track::Y) && ValidateRailCurveTracks(), "Remove third branch");
	const auto split = GetCurvedTurnout(a).value();
	for (const auto &location : GetRailCurveLocations(split.fork)) {
		const auto &path = location.curve->path;
		const auto p = std::ranges::find_if(path.rbegin(), path.rend(), [&](const CurvePoint &point) { return point.Tile() == split.fork; });
		Require(p != path.rend(), "No sample at fork");
		const auto target = PickRailRemovalTarget(split.fork, Track::Invalid, {p->X(), p->Y()});
		Require(target.first == split.fork && target.second == location.step->track, "Ctrl selected the wrong curve");
	}
	const auto [cost, extra] = Command<Commands::ClearArea>::Do({}, c, a, false);
	const auto money = Company::Get(_current_company)->money;
	Require(cost.Succeeded() && extra == 0 && Command<Commands::ClearArea>::Post(c, a, false), "Clear both curves by area");
	Require(_rail_curves.empty() && money - cost.GetCost() == Company::Get(_current_company)->money, "Area charged shared tiles twice");
	Require(Company::Get(_current_company)->infrastructure.rail == original, "Area left track behind");
}

/** Four curves and a through track share two sets of points. Build
 * all five routes in every order, then clear the track in a single drag. */
static void CheckMultiBranchConstruction()
{
	FlatWorld(2024);
	const auto entry = TileXY(18, 27), end = TileXY(33, 27);
	auto build = [&](RailType type, int radius) {
		if (radius == 0) return Command<Commands::BuildRailLong>::Post(end, entry, type, Track::X, false, true);
		return Command<Commands::BuildRailCurve>::Post(TileXY(18 + std::abs(radius), 27 + radius), entry, type, true, RailCurveShape::Arc90);
	};
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		/* Each batch clears 1920 tiles within the same game tick. */
		if (type != RAILTYPE_RAIL) FlatWorld(2024);
		const auto original = Company::Get(_current_company)->infrastructure.rail;
		std::array order{-9, -4, 0, 4, 9};
		do {
			const auto money = Company::Get(_current_company)->money;
			for (int radius : order) Require(build(type, radius), "Construction order blocked a branch");
			Require(ValidateRailCurveTracks() && GetRailCurveLocations(entry).size() == 4 && GetStraightOnCurve(entry) == Track::X, "Incomplete five-way turnout");
			const auto [cost, extra] = Command<Commands::ClearArea>::Do({}, entry, end, false);
			const auto before = Company::Get(_current_company)->money;
			Require(cost.Succeeded() && extra == 0 && Command<Commands::ClearArea>::Post(entry, end, false), "Clear five-way turnout");
			Require(_rail_curves.empty() && Company::Get(_current_company)->money == before - cost.GetCost(), "Shared rail charged twice");
			Require(Company::Get(_current_company)->infrastructure.rail == original, "Five-way turnout accounting");
			Company::Get(_current_company)->money = money;
		} while (std::next_permutation(order.begin(), order.end()));
	}

	for (int radius : {9, -9, 4, -4, 0}) Require(build(RAILTYPE_RAIL, radius), "Build two sets of points");
	const auto first = GetRailCurve(TileXY(22, 31))->TurnoutAt(entry).value();
	const auto last = GetStraightTurnout(entry).value();
	Require(first.fork != last.fork && GetRailCurveLocations(last.fork).size() == 2, "Missing intermediate exit");
	for (const auto &route : GetRailCurveLocations(first.fork)) {
		const auto &curve = *route.curve;
		const auto fork = curve.TurnoutAt(entry).value();
		const auto point = std::ranges::find_if(curve.path.rbegin(), curve.path.rend(), [&](const CurvePoint &p) { return p.Tile() == first.fork; });
		Require(point != curve.path.rend(), "Missing sample at the shared points");
		const auto [tile, track] = PickRailRemovalTarget(first.fork, Track::Invalid, {point->X(), point->Y()});
		Require(tile == fork.fork && track == fork.bend, "Ctrl chose the wrong exit at shared points");
	}
	for (const auto tile : TileArea(entry, last.fork)) {
		for (const auto track : GetTrackBits(tile)) {
			Require(!BuildSignal(tile, track, SignalType::Path, SignalVariant::Electric), "Placed a signal on a shared section");
			Require(TryReserveTrack(tile, track), "Reserve turnout track");
			for (const auto other : GetTrackBits(tile)) {
				if (other != track) Require(!TryReserveTrack(tile, other), "Conflicting exit reservation");
			}
			Require(!Command<Commands::ClearArea>::Post(entry, entry, false), "Demolished reserved approach");
			UnreserveTrack(tile, track);
		}
	}
	Require(Command<Commands::RemoveRailLong>::Post(end, entry, Track::X), "Remove only the straight through two forks");
	Require(_rail_curves.size() == 4 && GetStraightOnCurve(entry) == Track::Invalid && ValidateRailCurveTracks(), "Straight drag removed a curve");
	Require(build(RAILTYPE_RAIL, 0), "Restore through track");
	Require(Command<Commands::ClearArea>::Post(last.fork, last.fork, false), "Demolish second fork");
	Require(_rail_curves.size() == 2 && GetRailCurve(TileXY(22, 31)) && GetRailCurve(TileXY(22, 23)) && ValidateRailCurveTracks(), "Demolition followed an earlier branch");
	Require(IsTileType(last.fork, TileType::Clear), "Second fork still occupied");
	Require(Command<Commands::ClearArea>::Post(entry, entry, false) && _rail_curves.empty() && IsTileType(entry, TileType::Clear), "Clear all branches at the entrance");
}

/** Two identical quarter turns start one tile apart. The first set of
 * points lies on the entrance to the second curve. */
static void CheckOffsetTurnouts()
{
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		FlatWorld(2024);
		const auto original = Company::Get(_current_company)->infrastructure.rail;
		for (bool along_x : {false, true}) {
			for (int sign : {-1, 1}) {
				const auto track = along_x ? Track::X : Track::Y;
				auto tile = [&](int run, int offset = 0) {
					return TileXY(24 + (along_x ? sign * run : offset), 24 + (along_x ? offset : sign * run));
				};
				auto curve = [&](int start, int radius) {
					const auto side = along_x && sign > 0;
					return Command<Commands::BuildRailCurve>::Post(tile(start + radius, radius), tile(start), type, side, RailCurveShape::Arc90);
				};
				auto straight = [&]() { return Command<Commands::BuildRailLong>::Post(tile(8), tile(0), type, track, false, true); };
				std::array order{0, 1, 2};
				do {
					for (int part : order) Require(part == 2 ? straight() : curve(part, 2), "Build offset turnout");
					const auto span = GetStraightTurnout(tile(0));
					Require(span && span->approach == tile(0) && span->fork == tile(2) && ValidateRailCurveTracks(), "Incomplete offset turnout");
					Require(IsSharedCurveTile(tile(1)) && !BuildSignal(tile(1), track, SignalType::Path, SignalVariant::Electric), "Signal at offset fork");
					const int branch = order[0] == 1 ? 1 : 0;
					const auto *line = GetRailCurve(tile(branch + 2, 2));
					Require(line != nullptr, "Missing offset branch");
					const auto fork = line->TurnoutAt(tile(branch)).value();
					Require(std::ranges::any_of(line->path, [&](const CurvePoint &p) {
						return p.Tile() == tile(1) && PickRailRemovalTarget(tile(1), Track::Invalid, {p.X(), p.Y()}) == std::pair{fork.fork, fork.bend};
					}),
							"Ctrl could not select the branch at the shared points");
					Require(Command<Commands::RemoveRail>::Post(fork.fork, fork.bend), "Remove offset branch");
					Require(_rail_curves.size() == 1 && GetRailCurve(tile(3 - branch, 2)) && GetStraightOnCurve(tile(1)) == track && ValidateRailCurveTracks(), "Lost adjacent branch");
					Require(curve(branch, 2), "Rebuild offset branch");
					Require(Command<Commands::RemoveRailLong>::Post(tile(8), tile(0), track), "Remove offset through track");
					Require(_rail_curves.size() == 2 && ValidateRailCurveTracks() && GetStraightOnCurve(tile(0)) == Track::Invalid, "Lost offset curve during drag");
					Require(straight(), "Restore offset through track");
					Require(curve(2, 2) && ValidateRailCurveTracks(), "Add a third consecutive turnout");
					const auto third = GetRailCurve(tile(4, 2))->TurnoutAt(tile(2)).value();
					Require(Command<Commands::RemoveRail>::Post(third.fork, third.bend), "Remove the last of three curves");
					Require(Command<Commands::ClearArea>::Post(tile(1), tile(1), false) && _rail_curves.empty() && IsTileType(tile(1), TileType::Clear), "Clear both offset branches");
					Require(Command<Commands::ClearArea>::Post(tile(0), tile(8), false) && Company::Get(_current_company)->infrastructure.rail == original, "Offset turnout accounting");
				} while (std::next_permutation(order.begin(), order.end()));

				Require(straight() && curve(0, 10), "Long branch for clearance check");
				Require(!curve(1, 2) && _rail_curves.size() == 1 && ValidateRailCurveTracks(), "Short branch crossed long curve");
				Require(Command<Commands::ClearArea>::Post(tile(0), tile(8), false), "Clear crossing test");
			}
		}
	}
}

/** Build from either end. The common approach is charged once and is
 * retained by the curve tool. Demolition also clears the selected tile. */
static void CheckTurnoutConstruction()
{
	FlatWorld(2024);
	const auto original = Company::Get(_current_company)->infrastructure.rail;
	const auto a = TileXY(24, 24);
	using Shape = RailCurveShape;
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		for (auto shape : {Shape::Arc45, Shape::Arc90, Shape::Arc135, Shape::Arc180, Shape::S}) {
			const auto b = TileAddWrap(a, 7, RailCurveOffset(shape, 7));
			const auto curve = MakeRailCurve(a, b, true, shape);
			Require(curve.has_value(), "Turnout geometry");
			for (const auto end : {curve->start, curve->end}) {
				const auto branch = curve->TurnoutAt(end);
				if (!branch) {
					Require(end == curve->end && (shape == Shape::Arc45 || shape == Shape::Arc135), "Missing turnout tangent");
					continue;
				}
				const auto [first, fork, track, bend, dir] = *branch;
				const auto last = TileAddByDiagDir(TileAddByDiagDir(fork, dir), dir);
				auto straight = [&](bool reverse) {
					return Command<Commands::BuildRailLong>::Post(reverse ? first : last, reverse ? last : first, type, track, false, true);
				};
				auto build = [&] { return Command<Commands::BuildRailCurve>::Post(a, b, type, true, shape); };
				Require(straight(false), "Build straight for turnout");
				Require(BuildSignal(first, track, SignalType::Block, SignalVariant::Electric), "Signal on existing straight");
				Require(!build() && HasSignalOnTrack(first, track), "Turnout replaced a signal");
				Require(Command<Commands::RemoveSignal>::Post(first, track), "Clear signal before turnout");
				Require(TryReserveTrack(first, track) && !build(), "Turnout on reserved straight");
				UnreserveTrack(first, track);
				Require(build(), "Add curve to straight");
				Require(GetTrackBits(fork) == (TrackBits{track} | bend), "Missing native switch");
				const Point centre(TileX(first) * TILE_SIZE + TILE_SIZE / 2, TileY(first) * TILE_SIZE + TILE_SIZE / 2);
				const auto [target, piece] = PickRailRemovalTarget(first, track, centre);
				Require(target == fork && piece == track, "Straight did not take priority on the approach");
				Require(!IsRailDragRemovalTarget(first, track) && IsRailDragRemovalTarget(fork, track) && !IsRailDragRemovalTarget(fork, bend), "Drag selected the wrong turnout pieces");
				for (auto t : TileArea(first, fork)) {
					Require(GetStraightOnCurve(t) == track && !BuildSignal(t, track, SignalType::Path, SignalVariant::Electric), "Signal on shared approach");
				}
				Require(!BuildSignal(fork, bend, SignalType::Block, SignalVariant::Semaphore), "Signal on diverging track");
				Require(Command<Commands::BuildSignalLong>::Post(first, last, track, SignalType::Block, SignalVariant::Electric, false, false, false, 1), "Drag signals across turnout");
				for (auto t : TileArea(first, fork)) Require(!HasSignals(t), "Drag placed a signal on a shared tile");
				Require(TryReserveTrack(fork, track) && !TryReserveTrack(fork, bend), "Conflicting turnout reservations");
				Require(!Command<Commands::RemoveRail>::Post(first, track), "Remove a reserved turnout");
				UnreserveTrack(fork, track);
				Require(Command<Commands::RemoveRail>::Post(first, track), "Remove the straight on a shared tile");
				Require(GetRailCurve(first) && GetTrackBits(fork) == bend && ValidateRailCurveTracks(), "Single click damaged the curve");
				Require(HasSignalOnTrack(last, track), "Single click removed a separate straight");
				Require(Command<Commands::BuildRail>::Post(fork, type, track, false), "Restore the switch");
				const auto [points, branch_track] = PickRailRemovalTarget(first, Track::Invalid, centre);
				Require(points == fork && branch_track == bend, "Curve tool selected the straight");
				Require(Command<Commands::RemoveRail>::Post(points, branch_track) && _rail_curves.empty(), "Selective removal from stem");
				for (auto t : TileArea(first, last)) Require(IsPlainRailTile(t) && GetTrackBits(t) == track, "Lost straight track");
				Require(HasSignalOnTrack(last, track), "Lost independent signal");
				Require(Command<Commands::ClearArea>::Post(first, last, false), "Clear through line");
				Require(build(), "Build curve before turnout");
				Require(BuildSignal(first, track, SignalType::Block, SignalVariant::Electric), "Signal on existing curve");
				Require(!Command<Commands::BuildRail>::Post(fork, type, track, true), "Auto-removal bypassed turnout protection");
				Require(!Command<Commands::BuildRailLong>::Post(first, last, type, track, true, false) && IsTileType(last, TileType::Clear), "Partial drag towards blocked turnout");
				Require(Command<Commands::RemoveSignal>::Post(first, track), "Clear curve signal");
				Require(!Command<Commands::BuildRail>::Post(fork, type == RAILTYPE_RAIL ? RAILTYPE_ELECTRIC : RAILTYPE_RAIL, track, false), "Incompatible turnout type");
				Require(straight(true) && GetStraightOnCurve(first) == track, "Add straight to curve");
				Require(Command<Commands::RemoveRailLong>::Post(first, last, track), "Remove straight towards curve");
				Require(GetRailCurve(first) && GetStraightOnCurve(first) == Track::Invalid && IsTileType(last, TileType::Clear), "Removing straight damaged curve");
				Require(!Command<Commands::RemoveRailLong>::Post(last, first, track) && !Command<Commands::RemoveRailLong>::Post(first, last, track), "Repeat drag removed a curve");
				Require(Command<Commands::BuildRail>::Post(last, type, track, false), "Build separate straight");
				Require(Command<Commands::RemoveRailLong>::Post(last, first, track), "Drag from a curve to a separate straight");
				Require(GetRailCurve(first) && ValidateRailCurveTracks() && IsTileType(last, TileType::Clear), "Drag followed a curve or skipped a straight");
				Require(straight(false), "Rebuild straight from curve");
				const auto [quote, extra] = Command<Commands::ClearArea>::Do({}, first, fork, false);
				const auto money = Company::Get(_current_company)->money;
				Require(quote.Succeeded() && extra == 0 && Command<Commands::ClearArea>::Post(first, fork, false), "Demolish shared area");
				Require(Company::Get(_current_company)->money == money - quote.GetCost(), "Turnout demolition cost");
				for (auto t : TileArea(first, fork)) Require(IsTileType(t, TileType::Clear), "Shared track survived demolition");
				Require(_rail_curves.empty() && IsPlainRailTile(last), "Demolition affected the wrong route");
				Require(Command<Commands::ClearArea>::Post(TileAddByDiagDir(fork, dir), last, false), "Clear remaining approach");
				Require(Company::Get(_current_company)->infrastructure.rail == original, "Turnout accounting");
			}
		}
	}

	/* Both ends of the shortest quarter turn use the same half track. */
	const auto b = TileXY(25, 25), fork = TileXY(25, 24);
	Require(Command<Commands::BuildRailCurve>::Post(b, a, RAILTYPE_RAIL, true, Shape::Arc90), "Tight quarter turn");
	Require(Command<Commands::BuildRailLong>::Post(TileXY(25, 20), b, RAILTYPE_RAIL, Track::Y, false, false), "Short turnout from other end");
	Require(GetStraightOnCurve(fork) == Track::Y && ValidateRailCurveTracks(), "Wrong short turnout axis");
	Require(Command<Commands::ClearArea>::Post(fork, fork, false), "Demolish switch tile");
	Require(IsTileType(fork, TileType::Clear) && IsPlainRailTile(b) && !GetRailCurve(b), "Demolition cleared neighbouring straight");
}

static VehicleID BuyTrain(TileIndex depot, TileIndex a, TileIndex b, RailType type)
{
	/* Engine and passenger carriage IDs in the original vehicle set. */
	static constexpr std::pair<int, int> stock[] = {{15, 27}, {23, 27}, {55, 57}, {84, 89}};
	Require(SupportsRailCurves(type), "Unknown rolling stock");
	const auto [locomotive, carriage] = stock[type];
	for (int engine : {carriage, carriage, locomotive}) {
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

/** Give each train one route between two stations. Both approaches end at the curve. */
static VehicleID BuildService(uint radius, RailType type = RAILTYPE_ELECTRIC)
{
	const uint c = 18, d = c + radius;
	const auto depot = TileXY(5, d), a = TileXY(9, d), b = TileXY(d, 9);
	Require(Command<Commands::BuildRailCurve>::Post(TileXY(d, c), TileXY(c, d), type, true, RailCurveShape::Arc90), "Curve");
	Require(Command<Commands::BuildRailDepot>::Post(depot, type, DiagDirection::SW), "Depot");
	Require(Command<Commands::BuildRailStation>::Post(a, type, Axis::X, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Station A");
	Require(Command<Commands::BuildRailStation>::Post(b, type, Axis::Y, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Station B");
	for (uint y = 13; y < c; ++y) Require(Command<Commands::BuildRail>::Post(TileXY(d, y), type, Track::Y, false), "Approach Y");
	for (uint x = 6; x < c; ++x) {
		if (x < 9 || x > 12) Require(Command<Commands::BuildRail>::Post(TileXY(x, d), type, Track::X, false), "Approach X");
	}
	return BuyTrain(depot, a, b, type);
}

/** Run one train to both destinations, then send another one to the
 * other platform while the first train occupies the turnout. */
static VehicleID BuildTurnoutService(bool curved, int offset = 0)
{
	const auto id = BuildService(9, RAILTYPE_RAIL);
	const auto a = TileXY(9, 27), c = curved ? TileXY(27 + offset, 39) : TileXY(34, 27);
	if (curved) {
		Require(Command<Commands::BuildRailCurve>::Post(TileXY(27 + offset, 36), TileXY(18 + offset, 27), RAILTYPE_RAIL, true, RailCurveShape::Arc90), "Second curve");
		Require(Command<Commands::BuildRailLong>::Post(TileXY(27 + offset, 38), TileXY(27 + offset, 37), RAILTYPE_RAIL, Track::Y, false, true), "Second approach");
	} else {
		Require(Command<Commands::BuildRailLong>::Post(TileXY(33, 27), TileXY(18, 27), RAILTYPE_RAIL, Track::X, false, true), "Through track");
	}
	Require(Command<Commands::BuildRailStation>::Post(c, RAILTYPE_RAIL, curved ? Axis::Y : Axis::X, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Second platform");
	for (const auto station : {a, c}) {
		Order order;
		order.MakeGoToStation(GetStationIndex(station));
		Require(Command<Commands::InsertOrder>::Post(TileXY(5, 27), id, Train::Get(id)->GetNumOrders(), order), "Turnout orders");
	}
	return id;
}

/** After removing one curve, the train must still reach the original platform. */
static void CheckSurvivingCurve()
{
	FlatWorld();
	const auto id = BuildService(9, RAILTYPE_RAIL);
	const auto approach = TileXY(18, 27), end = TileXY(27, 36);
	Require(Command<Commands::BuildRailCurve>::Post(end, approach, RAILTYPE_RAIL, true, RailCurveShape::Arc90), "Add second curve");
	const auto split = GetCurvedTurnout(approach).value();
	Require(Command<Commands::RemoveRail>::Post(split.fork, split.branches[1]), "Remove second curve");
	Require(!GetRailCurve(end) && !IsSharedCurveTile(approach) && ValidateRailCurveTracks(), "Incomplete turnout removal");
	const auto *train = Train::Get(id);
	Require(Command<Commands::StartStopVehicle>::Post(train->tile, id, true), "Start train after removal");
	const auto destination = GetStationIndex(TileXY(27, 9));
	for (int tick = 0; tick < 2000; ++tick) {
		StateGameLoop();
		if (train->current_order.IsType(OT_LOADING) && train->last_station_visited == destination) return;
	}
	Require(false, "Train failed to reach the original station after branch removal");
}

static void TurnoutSignal(SignalType type, TileIndex tile, Track track, DiagDirection dir)
{
	Require(BuildSignal(tile, track, type, SignalVariant::Electric), "Turnout signal");
	if (!HasSignalOnTrackdir(tile, TrackEnterdirToTrackdir(track, dir))) {
		Require(BuildSignal(tile, track, type, SignalVariant::Electric), "Reverse turnout signal");
	}
}

/** Stop the leader at the points. The next train must wait for the last wagon. */
static void CheckTurnoutQueue(VehicleID id, const RailTurnout &turnout, TileIndex destination, Track alternate)
{
	const auto approach = TileXY(16, 27);
	auto toggle = [](VehicleID train) { Require(Command<Commands::StartStopVehicle>::Post(Train::Get(train)->tile, train, true), "Start or stop turnout train"); };
	auto run = [](auto condition) {
		for (int tick = 0; tick < 2000; ++tick) {
			StateGameLoop();
			if (condition()) return true;
		}
		return false;
	};
	Require(run([&] { return Train::Get(id)->tile == turnout.fork; }), "Leader missed turnout");
	toggle(id);
	const auto follower = BuyTrain(TileXY(5, 27), TileXY(9, 27), destination, RAILTYPE_RAIL);
	toggle(follower);
	Require(run([&] { return Train::Get(follower)->tile == approach && Train::Get(follower)->cur_speed == 0; }), "Follower failed to wait");
	Require(GetRailReservationTrackBits(turnout.fork).Test(turnout.bend), "Leader released points too soon");
	toggle(id);
	Require(run([&] {
		if (!GetRailReservationTrackBits(turnout.fork).Test(turnout.bend)) return true;
		Require(Train::Get(follower)->tile == approach, "Follower entered occupied points");
		return false;
	}),
			"Points remained locked");
	Require(run([&] { return Train::Get(follower)->tile == turnout.fork; }) && Train::Get(follower)->track == alternate, "Follower missed second route");
}

static void CheckTurnoutTrips(const std::string &filename, SignalType type, bool curved, int offset = 0)
{
	FlatWorld();
	const auto id = BuildTurnoutService(curved, offset);
	const auto shared = TileXY(18 + offset, 27);
	const auto destination = curved ? TileXY(27 + offset, 39) : TileXY(34, 27);
	const auto start = TileXY(18, 27);
	const auto turnout = *GetRailCurve(start)->TurnoutAt(start);
	const auto entry = TileXY(17, 27);
	TurnoutSignal(type, entry, Track::X, DiagDirection::SW);
	const auto exit = GetRailCurve(start)->steps.at(8);
	TurnoutSignal(type, exit.tile, exit.track, exit.entry);
	const auto alternate = curved ? GetCurvedTurnout(shared).value().branches[1] : Track::X;
	if (curved) {
		const auto other = GetRailCurveLocations(shared)[1].curve->steps.at(8);
		TurnoutSignal(type, other.tile, other.track, other.entry);
	} else {
		TurnoutSignal(type, TileXY(26, 27), Track::X, DiagDirection::SW);
	}
	Require(Command<Commands::StartStopVehicle>::Post(Train::Get(id)->tile, id, true), "Start turnout service");
	bool saved = false;
	uint stops = 0;
	StationID previous = StationID::Invalid();
	const TileIndex stations[] = {TileXY(9, 27), TileXY(27, 9), TileXY(9, 27), destination, TileXY(9, 27)};
	for (int tick = 0; tick < 6000 && stops < std::size(stations); ++tick) {
		StateGameLoop();
		const auto *train = Train::Get(id);
		if (train->current_order.IsType(OT_LOADING) && previous != train->last_station_visited) {
			previous = train->last_station_visited;
			Require(previous == GetStationIndex(stations[stops]), "Train reached the wrong platform");
			++stops;
		}
		const bool second = stops >= 3;
		for (const Train *unit = train; unit != nullptr; unit = unit->Next()) {
			if (!turnout.Contains(unit->tile)) continue;
			if (curved && !(second && offset != 0 && unit->tile == start)) {
				const auto *point = CurveTrainPoint(*unit);
				const auto &path = GetRailCurveLocations(shared)[second ? 1 : 0].curve->movement;
				Require(std::ranges::any_of(path, [point](const auto &p) { return &p == point; }), "Wagon switched curve on the approach");
			} else {
				Require((CurveTrainPoint(*unit) == nullptr) == second, "Wagon switched route on shared tiles");
			}
			if (unit->tile == turnout.fork) Require(unit->track.Test(second ? alternate : turnout.bend), "Wrong points setting");
		}
		if (saved || !second || train->tile != start) continue;
		Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save occupied turnout");
		_file_to_saveload.SetMode(FIOS_TYPE_FILE);
		_file_to_saveload.name = filename;
		SwitchToMode(SwitchMode::LoadGame);
		if (curved) {
			Require(GetCurvedTurnout(shared) && (CurveTrainPoint(*Train::Get(id)) == nullptr) == (offset != 0), "Lost second curve on reload");
		} else {
			Require(GetStraightOnCurve(start) == Track::X && !CurveTrainPoint(*Train::Get(id)), "Lost turnout route on reload");
		}
		saved = true;
	}
	Require(saved && stops == std::size(stations), "Turnout return trips");

	CheckTurnoutQueue(id, turnout, destination, alternate);
}

/** A short curve leaves first. Both long curves share the next fork
 * with the straight. Give each exit a station and its own signal. */
static VehicleID BuildMultiBranchService(SignalType type, int offset)
{
	const auto id = BuildTurnoutService(true, offset);
	const auto entry = TileXY(18, 27);
	Require(Command<Commands::BuildRailLong>::Post(TileXY(33, 27), entry, RAILTYPE_RAIL, Track::X, false, true), "Through track between two curves");
	Require(Command<Commands::BuildRailCurve>::Post(TileXY(22, 31), entry, RAILTYPE_RAIL, true, RailCurveShape::Arc90), "Short curve before main fork");
	Require(Command<Commands::BuildRailLong>::Post(TileXY(22, 38), TileXY(22, 32), RAILTYPE_RAIL, Track::Y, false, true), "Short curve exit");
	const auto home = TileXY(9, 27);
	for (const auto platform : {TileXY(34, 27), TileXY(22, 39)}) {
		const auto axis = TileY(platform) == 27 ? Axis::X : Axis::Y;
		Require(Command<Commands::BuildRailStation>::Post(platform, RAILTYPE_RAIL, axis, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Extra platform");
		for (const auto station : {home, platform}) {
			Order order;
			order.MakeGoToStation(GetStationIndex(station));
			Require(Command<Commands::InsertOrder>::Post(TileXY(5, 27), id, Train::Get(id)->GetNumOrders(), order), "Multi-branch order");
		}
	}
	TurnoutSignal(type, TileXY(17, 27), Track::X, DiagDirection::SW);
	TurnoutSignal(type, TileXY(26, 27), Track::X, DiagDirection::SW);
	for (const auto &location : GetRailCurveLocations(TileXY(18 + offset, 27))) {
		const auto &exit = location.curve->steps.at(location.curve->steps.size() - 3);
		TurnoutSignal(type, exit.tile, exit.track, exit.entry);
	}
	return id;
}

static void CheckMultiBranchTrips(const std::string &filename, SignalType type, int offset)
{
	FlatWorld();
	const auto id = BuildMultiBranchService(type, offset);
	const auto entry = TileXY(18, 27), home = TileXY(9, 27);
	const TileIndex platforms[] = {TileXY(27, 9), TileXY(27 + offset, 39), TileXY(34, 27), TileXY(22, 39)};
	const TileIndex ends[] = {TileXY(27, 18), TileXY(27 + offset, 36), INVALID_TILE, TileXY(22, 31)};
	Require(Command<Commands::StartStopVehicle>::Post(Train::Get(id)->tile, id, true), "Start multi-branch service");
	uint stops = 0;
	StationID previous = StationID::Invalid();
	bool saved = false;
	for (int tick = 0; tick < 12000 && stops < 9; ++tick) {
		StateGameLoop();
		const auto *train = Train::Get(id);
		if (train->current_order.IsType(OT_LOADING) && previous != train->last_station_visited) {
			previous = train->last_station_visited;
			Require(previous == GetStationIndex(stops % 2 == 0 ? home : platforms[stops / 2]), "Train took the wrong branch");
			++stops;
		}
		if (stops == 0 || stops == 9) continue;
		const auto end = ends[(stops - 1) / 2];
		const auto *expected = end == INVALID_TILE ? nullptr : GetRailCurve(end);
		for (const Train *unit = train; unit != nullptr; unit = unit->Next()) {
			if (!IsSharedCurveTile(unit->tile)) continue;
			const auto *location = GetTrainCurveLocation(*unit);
			const bool before_entry = offset != 0 && end == ends[1] && unit->tile == entry;
			Require((location ? location->curve : nullptr) == (before_entry ? nullptr : expected), "Wagon changed route between forks");
		}
		if (saved || train->tile != TileXY(18 + offset, 27) || end != ends[1]) continue;
		Require(train->turnout_branch > 1, "Expected third curve");
		Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save multi-branch route");
		_file_to_saveload.SetMode(FIOS_TYPE_FILE);
		_file_to_saveload.name = filename;
		SwitchToMode(SwitchMode::LoadGame);
		const auto *location = GetTrainCurveLocation(*Train::Get(id));
		Require(location && location->curve == GetRailCurve(end), "Lost third curve on reload");
		saved = true;
	}
	Require(saved && stops == 9, "Incomplete multi-branch service");
	const auto fork = GetRailCurve(ends[0])->TurnoutAt(entry).value();
	CheckTurnoutQueue(id, fork, platforms[2], Track::X);
}

/** Keep the first train in the middle block of a turn. Save while the
 * second train waits, then release the block with the last wagon. */
static void CheckCurveSignals(const std::string &filename, SignalType type)
{
	FlatWorld();
	const auto leader = BuildService(9, RAILTYPE_RAIL);
	const auto &steps = GetRailCurve(TileXY(18, 27))->steps;
	const auto approach = steps.at(3).tile, stop = steps.at(9).tile, clear = steps.at(15).tile;
	const auto entry = steps.at(4), exit = steps.at(14);
	const auto td = TrackEnterdirToTrackdir(entry.track, entry.entry);
	for (const auto &step : {entry, exit}) {
		Require(BuildSignal(step.tile, step.track, type, SignalVariant::Electric), "Signal on bend");
		if (!HasSignalOnTrackdir(step.tile, TrackEnterdirToTrackdir(step.track, step.entry))) {
			Require(BuildSignal(step.tile, step.track, type, SignalVariant::Electric), "Reverse path signal");
		}
	}
	auto toggle = [](VehicleID id) { Require(Command<Commands::StartStopVehicle>::Post(Train::Get(id)->tile, id, true), "Start or stop train"); };
	auto run_until = [](auto condition) {
		for (int tick = 0; tick < 1500; ++tick) {
			StateGameLoop();
			if (condition()) return true;
		}
		return false;
	};
	toggle(leader);
	Require(run_until([&] { return Train::Get(leader)->tile == stop; }), "Leader did not enter the curve block");
	toggle(leader);
	const auto follower = BuyTrain(TileXY(5, 27), TileXY(9, 27), TileXY(27, 9), RAILTYPE_RAIL);
	toggle(follower);
	auto waiting = [&] {
		const auto *train = Train::Get(follower);
		return train->tile == approach && train->cur_speed == 0;
	};
	Require(run_until(waiting), "Follower did not stop at the signal");
	Require(GetSignalStateByTrackdir(entry.tile, td) == SignalState::Red, "Train stopped at green");
	Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save occupied curve");
	_file_to_saveload.SetMode(FIOS_TYPE_FILE);
	_file_to_saveload.name = filename;
	SwitchToMode(SwitchMode::LoadGame);
	Require(GetRailCurve(entry.tile, entry.track) && HasSignalOnTrackdir(entry.tile, td) && GetSignalType(entry.tile, entry.track) == type, "Lost signal on reload");
	Require(waiting() && GetSignalStateByTrackdir(entry.tile, td) == SignalState::Red, "Reload occupied block");
	toggle(leader);
	/* Both trains can move in the same tick. The entry signal is red again
	 * when the follower enters the block. Check the last wagon instead. */
	auto block_clear = [&] {
		if (Train::Get(leader)->Last()->tile == clear) return true;
		Require(Train::Get(follower)->tile == approach, "Follower entered an occupied block");
		return false;
	};
	Require(run_until(block_clear), "Last wagon did not clear the block");
	Require(run_until([&] { return Train::Get(follower)->tile == entry.tile; }), "Follower did not restart");
}

/** Continue both half tracks with standard pieces before the station approach. */
static VehicleID BuildBendService(TileIndex start, RailCurveShape shape, RailType type, int run = 7)
{
	const bool along_y = shape == RailCurveShape::Arc135 || shape == RailCurveShape::Arc180;
	const auto end = TileAddWrap(start, run, RailCurveOffset(shape, run));
	Require(Command<Commands::BuildRailCurve>::Post(end, start, type, shape != RailCurveShape::Arc135, shape), "Bend service");
	const auto *curve = GetRailCurve(start);
	Require(curve && curve->start == start, "Bend direction");
	const auto approach = along_y ? DiagDirection::SE : DiagDirection::SW;
	const auto depot = TileAddWrap(start, along_y ? 0 : -10, along_y ? -10 : 0);
	Require(Command<Commands::BuildRailDepot>::Post(depot, type, approach), "Bend depot");
	auto station = [&](TileIndex tile, Axis axis) {
		Require(Command<Commands::BuildRailStation>::Post(tile, type, axis, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Bend station");
	};
	const auto a = TileAddWrap(depot, along_y ? 0 : 3, along_y ? 3 : 0);
	station(a, along_y ? Axis::Y : Axis::X);
	for (int i : {1, 2, 7, 8, 9}) {
		Require(Command<Commands::BuildRail>::Post(TileAddWrap(depot, along_y ? 0 : i, along_y ? i : 0), type, along_y ? Track::Y : Track::X, false), "Bend entry");
	}
	const auto &last = curve->steps.back();
	auto td = TrackEnterdirToTrackdir(last.track, last.entry);
	auto tile = end;
	for (int i = 0; i < 4; ++i) {
		tile = TileAddByDiagDir(tile, TrackdirToExitdir(td));
		td = NextTrackdir(td);
		Require(Command<Commands::BuildRail>::Post(tile, type, TrackdirToTrack(td), false), "Continue bend");
	}
	const auto exit = TrackdirToExitdir(td);
	const auto b = exit == DiagDirection::NW ? TileAddWrap(tile, 0, -4) : TileAddByDiagDir(tile, exit);
	station(b, DiagDirToAxis(exit));
	return BuyTrain(depot, a, b, type);
}

template <size_t N>
static void CheckTrips(const std::array<VehicleID, N> &trains, const std::string &filename, ZoomLevel zoom, int centre, bool parallel = false)
{
	std::array<int, N> stops{};
	std::array<StationID, N> visited;
	visited.fill(StationID::Invalid());
	std::array<bool, N> crossed{};
	bool saved = false;
	for (int tick = 0; tick < 3000; ++tick) {
		for (size_t i = 0; i < trains.size(); ++i) {
			if (tick == static_cast<int>(parallel ? i / 2 : i) * 31) Require(Command<Commands::StartStopVehicle>::Post(Train::Get(trains[i])->tile, trains[i], true), "Depart");
		}
		StateGameLoop();
		uint on_curve = 0;
		for (size_t i = 0; i < trains.size(); ++i) {
			const auto *v = Train::Get(trains[i]);
			if (const auto *point = CurveTrainPoint(*v); point && (!parallel || GetRailCurveLocations(v->tile).size() == 2)) {
				const auto *route = GetRailCurve(v->tile, FindFirstTrack(v->track));
				Require(route && std::ranges::any_of(route->movement, [point](const auto &p) { return &p == point; }), "Train followed wrong curve");
				Require(v->z_pos == point->Z(), "Train followed the height of the other track");
				++on_curve;
				crossed[i] = true;
			}
			if (v->current_order.IsType(OT_LOADING) && v->last_station_visited != visited[i]) {
				visited[i] = v->last_station_visited;
				++stops[i];
			}
		}
		if (!saved && on_curve > 0 && tick >= 412) {
			const auto *first = Train::Get(trains.front());
			if (!CurveTrainPoint(*first) || (parallel && GetRailCurveLocations(first->tile).size() != 2)) continue;
			const auto end = GetRailCurve(first->tile, FindFirstTrack(first->track))->end;
			Require(!Command<Commands::ClearArea>::Post(end, end, false), "Removed an occupied curve");
			auto &vp = *GetMainWindow()->viewport;
			vp.zoom = zoom;
			vp.scrollpos_x = vp.dest_scrollpos_x = -ScaleByZoom(640, zoom);
			vp.scrollpos_y = vp.dest_scrollpos_y = centre * 4 - ScaleByZoom(400, zoom);
			Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save");
			_file_to_saveload.SetMode(FIOS_TYPE_FILE);
			_file_to_saveload.name = filename;
			SwitchToMode(SwitchMode::LoadGame);
			Require(_rail_curves.size() == N && CurveTrainPoint(*Train::Get(trains.front())), "Restore train on curve");
			saved = true;
		}
		if (std::ranges::all_of(stops, [](int n) { return n >= 3; })) break;
	}
	Require(std::ranges::all_of(crossed, [](bool hit) { return hit; }), "Train missed bend");
	Require(saved && std::ranges::all_of(stops, [](int n) { return n >= 3; }), "Return trip");
}

/** Compare the full width of a straight tangent with the native track
 * sprite in an off-screen palette buffer, including the tile boundary. */
static void CheckTrackPixels(TileIndex start, TileIndex tile, RailType type)
{
	constexpr int width = 64, height = 32, base = ZOOM_BASE;
	const auto track = TrackBitsToTrack(GetTrackBits(tile));
	constexpr TrackIndexArray<uint> sprite = {1, 0, 2, 3, 5, 4};
	const auto origin = RemapCoords(TileX(tile) * TILE_SIZE, TileY(tile) * TILE_SIZE, GetTilePixelZ(tile));
	Viewport vp{};
	for (auto zoom : {ZoomLevel::Normal, ZoomLevel::In2x, ZoomLevel::In4x}) {
		const int scale = UnScaleByZoom(base, zoom);
		const int stride = width * scale;
		std::vector<uint8_t> reference(static_cast<size_t>(stride) * height * scale), pixels(reference.size());
		AutoRestoreBackup pitch(_screen.pitch, stride);
		DrawPixelInfo dpi{reference.data(), 0, 0, stride, height * scale, stride, ZoomLevel::Min};
		AutoRestoreBackup current(_cur_dpi, &dpi);
		DrawSprite(GetRailTypeInfo(type)->base_sprites.track_y + sprite[track], PAL_NONE, 31 * scale, 0, nullptr, zoom);
		dpi = {pixels.data(), origin.x - 31 * base, origin.y, width * base, height * base, stride, zoom};
		AutoRestoreBackup wires(_settings_game.vehicle.disable_elrails, true);
		DrawRailCurves({GetRailCurve(start)->ID()}, vp);
		auto expected = pixels;
		dpi.dst_ptr = expected.data();
		DrawSpriteViewport(GetFlatAutorailSprite(track), PALETTE_SEL_TILE_RED, origin.x, origin.y - SELECTION_Z * base, nullptr);
		AutoRestoreBackup removal(_thd.removal_curves, std::set{GetRailCurve(start)->ID()});
		std::vector<uint8_t> preview(pixels.size());
		dpi.dst_ptr = preview.data();
		DrawRailCurves({GetRailCurve(start)->ID()}, vp);
		int compared = 0;
		int selected = 0;
		for (int i = 0; i < stride * height * scale; ++i) {
			const int x = (i % stride) / scale - 31, y = (i / stride) / scale;
			/* Inverse isometric coordinates in quarters of a movement unit. */
			const int u = 2 * y - x + 2, v = 2 * y + x + 1;
			if (u < 0 || u >= 64 || v < 0 || v >= 64) continue;
			if (IsDiagonalTrack(track)) {
				const int along = track == Track::X ? u : v, across = track == Track::X ? v : u;
				if ((along < 32) != (tile == start) || std::abs(across - 32) > 14) continue;
			} else if (track == Track::Left) {
				if (y < 18 || std::abs(x + 16) > 7) continue;
			} else {
				Require(track == Track::Lower, "Unexpected half track");
				if (x > -4 || std::abs(y - 23) > 4) continue;
			}
			Require(reference[i] != 0 && pixels[i] == reference[i], "Tangent differs from straight sprite");
			Require(preview[i] == expected[i], "Removal tangent differs from the autorail sprite");
			if (expected[i] != pixels[i]) ++selected;
			++compared;
		}
		Require(compared > 40 * scale * scale, "Missing tangent pixels");
		Require(selected > 10 * scale * scale, "Missing autorail selection at the curve end");
		Require(std::ranges::equal(pixels, preview, [](uint8_t a, uint8_t b) { return a != 0 || b == 0; }), "Removal changed the track footprint");
	}
}

/** The retained straight must never cover a red running surface. */
static void CheckTurnoutPixels(TileIndex start)
{
	const auto origin = RemapCoords(TileX(start) * TILE_SIZE, TileY(start) * TILE_SIZE, GetTilePixelZ(start));
	Viewport vp{};
	AutoRestoreBackup wires(_settings_game.vehicle.disable_elrails, true);
	AutoRestoreBackup removal(_thd.removal_curves, std::set{GetRailCurve(start)->ID()});
	AutoRestoreBackup mode(_thd.place_mode);
	for (auto zoom = ZoomLevel::Min; zoom <= ZoomLevel::Max; ++zoom) {
		constexpr int width = 288 * ZOOM_BASE, height = 272 * ZOOM_BASE, top = 16 * ZOOM_BASE;
		const int stride = UnScaleByZoom(width, zoom);
		std::vector<uint8_t> rails(static_cast<size_t>(stride) * UnScaleByZoom(height, zoom)), curve(rails.size()), baseline(rails.size());
		AutoRestoreBackup pitch(_screen.pitch, stride);
		DrawPixelInfo dpi{rails.data(), origin.x - width / 2, origin.y - top, width, height, stride, zoom};
		AutoRestoreBackup current(_cur_dpi, &dpi);
		_thd.place_mode = HT_RAIL;
		{
			AutoRestoreBackup normal(_thd.removal_curves, std::set<RailCurveID>{});
			dpi.dst_ptr = baseline.data();
			DrawRailCurves({GetRailCurve(start)->ID()}, vp);
		}
		dpi.dst_ptr = rails.data();
		DrawRailCurves({GetRailCurve(start)->ID()}, vp);
		_thd.place_mode = HT_RECT | HT_CURVE;
		dpi.dst_ptr = curve.data();
		DrawRailCurves({GetRailCurve(start)->ID()}, vp);
		std::set<uint8_t> shades;
		int selected = 0;
		for (size_t i = 0; i < rails.size(); ++i) {
			if (rails[i] == baseline[i]) continue;
			Require(rails[i] == curve[i], "Straight obscured the red curve");
			shades.insert(rails[i]);
			++selected;
		}
		const int minimum = UnScaleByZoom(10 * ZOOM_BASE, zoom);
		Require(selected > minimum * minimum && shades.size() >= 2 && !shades.contains(PC_RED.p), "Missing shaded turnout preview");
		if (zoom <= ZoomLevel::Detail) Require(std::ranges::count(curve, PC_LIGHT_YELLOW.p) > 0, "Missing retained straight");
	}

	/* Draw a small viewport over each tile to check partial redraws at all zoom levels. */
	_thd.place_mode = HT_RAIL;
	_thd.removal_curves.clear();
	AutoRestoreBackup straights(_thd.removal_straights, std::set<TileIndex>{});
	const auto turnout = GetRailCurve(start)->TurnoutAt(start);
	for (const auto tile : TileArea(start, turnout->fork)) _thd.removal_straights.insert(tile);
	for (auto zoom = ZoomLevel::Min; zoom <= ZoomLevel::Max; ++zoom) {
		constexpr int width = 16 * ZOOM_BASE;
		const int stride = UnScaleByZoom(width, zoom);
		AutoRestoreBackup pitch(_screen.pitch, stride);
		auto red = [&](TileIndex tile) {
			const auto centre = RemapCoords(TileX(tile) * TILE_SIZE + TILE_SIZE / 2, TileY(tile) * TILE_SIZE + TILE_SIZE / 2, GetTilePixelZ(tile));
			std::vector<uint8_t> pixels(static_cast<size_t>(stride) * stride), baseline(pixels.size());
			DrawPixelInfo dpi{pixels.data(), centre.x - width / 2, centre.y - width / 2, width, width, stride, zoom};
			AutoRestoreBackup current(_cur_dpi, &dpi);
			DrawRailCurves({GetRailCurve(start)->ID()}, vp);
			dpi.dst_ptr = baseline.data();
			{
				AutoRestoreBackup normal(_thd.removal_straights, std::set<TileIndex>{});
				DrawRailCurves({GetRailCurve(start)->ID()}, vp);
			}
			if (pixels == baseline) return false;
			const auto origin = RemapCoords(TileX(tile) * TILE_SIZE, TileY(tile) * TILE_SIZE, GetTilePixelZ(tile) + SELECTION_Z);
			DrawSpriteViewport(GetFlatAutorailSprite(turnout->straight), PALETTE_SEL_TILE_RED, origin.x, origin.y, nullptr);
			Require(pixels == baseline, "Straight branch differs from native removal");
			return true;
		};
		for (const auto tile : _thd.removal_straights) Require(red(tile), "Missing red rails on the straight branch");
		Require(!red(TileAddByDiagDir(turnout->fork, turnout->direction)), "Straight preview reached past the points");
		Require(!red(GetRailCurve(start)->end), "Straight preview followed the curve");
	}
}

/** Trace fence pixels between the branches, including mirrored turnouts. */
static void CheckTurnoutFences()
{
	const auto start = TileXY(24, 24);
	constexpr int width = 1024, height = 512, base = ZOOM_BASE;
	AutoRestoreBackup pitch(_screen.pitch, width);
	using Shape = RailCurveShape;
	struct Layout {
		Shape shape;
		int run;
		std::optional<Shape> exit;
	};
	constexpr Layout layouts[] = {{Shape::Arc90, 9, {}}, {Shape::S, 6, {}}, {Shape::Arc90, 2, Shape::Arc90}, {Shape::Arc90, 2, Shape::S}};
	for (const auto &[shape, run, next_shape] : layouts) {
		for (int side : {-1, 1}) {
			const bool quarter = shape == RailCurveShape::Arc90;
			const auto last = TileXY(next_shape ? 25 : 33, 24);
			const auto end = TileAddWrap(start, run, side * RailCurveOffset(shape, run));
			Require(Command<Commands::BuildRailLong>::Post(last, start, RAILTYPE_RAIL, Track::X, false, true), "Fence straight");
			Require(Command<Commands::BuildRailCurve>::Post(end, start, RAILTYPE_RAIL, true, shape), "Fence curve");

			/* Start at the last native post or at the far end of the next bend. */
			auto origin = RemapCoords((quarter ? 30 : 29) * TILE_SIZE, 24 * TILE_SIZE + 8 + side * 7, GetTilePixelZ(start));
			std::set<RailCurveID> curves{GetRailCurve(start)->ID()};
			auto draw = [&](bool detail) {
				std::vector<uint8_t> pixels(width * height);
				DrawPixelInfo dpi{pixels.data(), origin.x - width * base / 2, origin.y - height * base / 2, width * base, height * base, width, ZoomLevel::Normal};
				AutoRestoreBackup current(_cur_dpi, &dpi);
				AutoRestoreBackup options(_display_opt, detail ? DisplayOptions{DisplayOption::FullDetail} : DisplayOptions{});
				DrawRailCurves(curves, Viewport{});
				return pixels;
			};
			const auto small = TileXY(28, 24 - side), large = TileXY(32, 24 - 2 * side);
			const auto next = TileXY(26, 24);
			if (next_shape) {
				const bool s = next_shape == Shape::S;
				const auto end_tile = s ? TileXY(28, 24 + side) : TileXY(27, 24 - side);
				Require(Command<Commands::BuildRailCurve>::Post(end_tile, next, RAILTYPE_RAIL, true, *next_shape), "Add second bend");
				curves.insert(GetRailCurve(next)->ID());
				const auto &tip = GetRailCurve(next)->path.back();
				origin = RemapCoords(tip.X() + (s ? 0 : 7), tip.Y() + (s ? side * 7 : 0), tip.Z());
			} else if (quarter) {
				/* Two short branches face each other opposite the long curve's fence. */
				Require(Command<Commands::BuildRailCurve>::Post(large, TileXY(30, 24), RAILTYPE_RAIL, true, shape), "Add two-tile branch");
				Require(Command<Commands::BuildRailCurve>::Post(small, TileXY(29, 24), RAILTYPE_RAIL, false, shape), "Add one-tile branch");
				curves.insert(GetRailCurve(small)->ID());
				curves.insert(GetRailCurve(TileXY(30, 24))->ID());
				const auto edge = side < 0 ? RailFenceOffset::FlatXSE : RailFenceOffset::FlatXNW;
				Require(CurveCrossesFence(TileXY(30, 24), edge), "Duplicate fence on the shared approach");
			}
			const auto plain = draw(false);
			auto fenced = draw(true);
			const auto &exit = GetRailCurve(start)->path.back();
			const auto far = RemapCoords(exit.X() + (quarter ? 7 : 0), exit.Y() - (quarter ? 0 : side * 7), exit.Z());
			const int post = (height / 2 - 2) * width + width / 2 + 1;
			const int target = post + (far.y - origin.y) / base * width + (far.x - origin.x) / base;
			std::vector<int> pending{post};
			bool connected = false;
			while (!pending.empty() && !connected) {
				const int i = pending.back();
				pending.pop_back();
				if (i < 0 || i >= width * height || fenced[i] == plain[i]) continue;
				Require(i % width != 0 && i % width != width - 1, "Fence reached the edge of the test viewport");
				fenced[i] = plain[i];
				connected = i == target;
				for (int offset : {-width - 1, -width, -width + 1, -1, 1, width - 1, width, width + 1}) pending.push_back(i + offset);
			}
			Require(connected, "Gap between the turnout fences");
			if (next_shape) {
				curves.erase(GetRailCurve(next)->ID());
				Require(Command<Commands::ClearArea>::Post(next, next, false), "Clear second bend");
			} else if (quarter) {
				for (auto tile : {small, large}) {
					curves.erase(GetRailCurve(tile)->ID());
					Require(Command<Commands::ClearArea>::Post(tile, tile, false), "Clear opposite branch");
					Require(draw(true)[post] != plain[post], "Opposite branch removal broke the fence");
				}
			}
			Require(Command<Commands::RemoveRailLong>::Post(start, last, Track::X), "Remove fence straight");
			Require(draw(true)[post] == plain[post], "Turnout fence remained after straight removal");
			Require(Command<Commands::ClearArea>::Post(start, start, false), "Clear fence curve");
		}
	}
}

/** The short branch starts at the points of the long one. The straight
 * leading up to it must stay visible with or without a through track. */
static void CheckOffsetApproachPixels(RailType type)
{
	const auto start = TileXY(27, 29), fork = TileXY(27, 26), last = TileXY(27, 25);
	const auto tile = TileXY(27, 27);
	const auto centre = RemapCoords(TileX(tile) * TILE_SIZE + TILE_SIZE / 2, TileY(tile) * TILE_SIZE + TILE_SIZE / 2, GetTilePixelZ(tile));
	AutoRestoreBackup wires(_settings_game.vehicle.disable_elrails, true);
	auto draw = [&]() {
		std::vector<uint8_t> pixels;
		for (auto zoom : {ZoomLevel::Normal, ZoomLevel::In2x, ZoomLevel::In4x}) {
			constexpr int width = 24 * ZOOM_BASE, height = 16 * ZOOM_BASE;
			auto &vp = *GetMainWindow()->viewport;
			AutoRestoreBackup level(vp.zoom, zoom);
			AutoRestoreBackup left(vp.virtual_left, centre.x - width / 2);
			AutoRestoreBackup top(vp.virtual_top, centre.y - height / 2);
			const int stride = UnScaleByZoom(width, zoom);
			const int rows = UnScaleByZoom(height, zoom);
			const size_t offset = pixels.size();
			pixels.resize(offset + static_cast<size_t>(stride) * rows);
			DrawPixelInfo dpi{pixels.data() + offset, vp.left, vp.top, stride, rows, stride, ZoomLevel::Min};
			AutoRestoreBackup pitch(_screen.pitch, stride);
			AutoRestoreBackup current(_cur_dpi, &dpi);
			ViewportDoDraw(vp, vp.virtual_left, vp.virtual_top, vp.virtual_left + width, vp.virtual_top + height);
		}
		return pixels;
	};
	Require(Command<Commands::BuildRailCurve>::Post(TileXY(20, 22), start, type, true, RailCurveShape::Arc90), "Long approach");
	const auto single = draw();
	const auto branch = MakeRailCurve(fork, TileXY(29, 24), false, RailCurveShape::Arc90);
	Require(branch.has_value(), "Short branch geometry");
	SetRailCurvePreview(&*branch, type, true);
	Require(std::ranges::count(draw(), PC_LIGHT_YELLOW.p) > std::ranges::count(single, PC_LIGHT_YELLOW.p), "Missing approach in the preview");
	ClearRailCurvePreview();
	Require(draw() == single, "Preview left a stray approach");
	Require(Command<Commands::BuildRailCurve>::Post(TileXY(29, 24), fork, type, false, RailCurveShape::Arc90), "Short branch at the points");
	const auto shared = draw();
	Require(single != shared, "Missing rails to the short branch");
	for (const auto t : TileArea(start, tile)) {
		Require(GetStraightOnCurve(t) == Track::Invalid && GetTurnoutSurfaceTrack(t) == Track::Y, "Missing common approach");
	}
	Require(GetTurnoutSurfaceTrack(fork) == Track::Invalid, "Straight extended past the entrance");
	Require(Command<Commands::BuildRail>::Post(last, type, Track::Y, false), "Extend straight beyond both branches");
	Require(draw() == shared, "Through track changed the common approach");
	Require(Command<Commands::RemoveRail>::Post(last, Track::Y), "Remove through track");
	Require(draw() == shared, "Through track removal hid the shared approach");
	Require(Command<Commands::ClearArea>::Post(TileXY(29, 24), TileXY(29, 24), false) && draw() == single, "Short branch left a stray straight");
	Require(Command<Commands::ClearArea>::Post(start, start, false), "Clear long approach");
}

static void CheckTangentPixels()
{
	GfxClearSpriteCache();
	Require(BlitterFactory::SelectBlitter("8bpp-simple") != nullptr, "Palette blitter");
	CheckTurnoutFences();
	const auto start = TileXY(24, 24), end = TileXY(30, 30);
	AutoRestoreBackup detail(_display_opt, DisplayOptions{});
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		CheckOffsetApproachPixels(type);
		for (bool side : {false, true}) {
			Require(Command<Commands::BuildRailCurve>::Post(end, start, type, side, RailCurveShape::Arc90), "Tangent curve");
			CheckTrackPixels(start, start, type);
			CheckTrackPixels(start, end, type);
			const auto last = side ? TileXY(30, 24) : TileXY(24, 30);
			Require(Command<Commands::BuildRailLong>::Post(last, start, type, side ? Track::X : Track::Y, false, true), "Build turnout for pixel comparison");
			CheckTurnoutPixels(start);
			Require(Command<Commands::ClearArea>::Post(start, last, false), "Clear tangent curve and straight");
		}
		for (auto exit : {TileXY(31, 27), TileXY(31, 21)}) {
			Require(Command<Commands::BuildRailCurve>::Post(exit, start, type, true, RailCurveShape::Arc45), "Half track tangent");
			CheckTrackPixels(start, exit, type);
			Require(Command<Commands::ClearArea>::Post(start, start, false), "Clear half track tangent");
		}
	}
	GfxClearSpriteCache();
	BlitterFactory::SelectBlitter("null");
}

static void CheckGuideways()
{
	using Shape = RailCurveShape;
	const auto start = TileXY(24, 24);
	const auto original = Company::Get(_current_company)->infrastructure.rail;
	for (auto type : {RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		for (auto shape : {Shape::Arc45, Shape::Arc90, Shape::Arc135, Shape::Arc180, Shape::S}) {
			const auto end = TileAddWrap(start, 7, RailCurveOffset(shape, 7));
			Viewport vp{};
			vp.virtual_left = -1024;
			vp.virtual_top = 2048;
			vp.virtual_width = vp.virtual_height = 2048;
			UpdateRailCurveTargets(start, type, vp, shape);
			Require(IsRailCurveHighlighted(end), "Guideway destination");
			ClearRailCurvePreview();
			for (bool side : {false, true}) {
				Require(Command<Commands::BuildRailCurve>::Post(end, start, type, side, shape), "Build guideway");
				const auto *curve = GetRailCurve(start);
				Require(curve && curve->shape == shape, "Guideway shape");
				for (const auto &step : curve->steps) Require(GetRailType(step.tile) == type, "Wrong rail type");
				const auto &piece = curve->steps[curve->steps.size() / 2];
				Require(BuildSignal(piece.tile, piece.track, SignalType::Path, SignalVariant::Electric), "Guideway signal");
				const auto other = type == RAILTYPE_MONO ? RAILTYPE_MAGLEV : RAILTYPE_MONO;
				Require(Command<Commands::ConvertRail>::Post(piece.tile, piece.tile, other, false), "Partial conversion");
				Require(GetRailType(piece.tile) == other && GetRailType(start) == type, "Conversion outside selection");
				Require(Command<Commands::ClearArea>::Post(piece.tile, piece.tile, false), "Remove guideway");
				Require(_rail_curves.empty() && Company::Get(_current_company)->infrastructure.rail == original, "Guideway accounting");
			}
		}
	}
}

static void CheckService(const std::string &filename)
{
	FlatWorld();
	CheckCurveGuides();
	CheckConstruction();
	CheckBends();
	CheckParallelCurves();
	const std::array trains{BuildService(3), BuildService(6, RAILTYPE_RAIL), BuildService(9)};
	CheckTrips(trains, filename, ZoomLevel::In2x, 684);

	FlatWorld();
	const std::array bends{
		BuildBendService(TileXY(16, 18), RailCurveShape::Arc45, RAILTYPE_RAIL),
		BuildBendService(TileXY(19, 32), RailCurveShape::Arc135, RAILTYPE_ELECTRIC),
		BuildBendService(TileXY(30, 21), RailCurveShape::Arc180, RAILTYPE_RAIL),
		BuildBendService(TileXY(34, 31), RailCurveShape::S, RAILTYPE_ELECTRIC),
	};
	CheckTrips(bends, filename + ".bends.sav", ZoomLevel::Normal, 865);

	FlatWorld();
	const std::array parallel{
		BuildBendService(TileXY(26, 30), RailCurveShape::S, RAILTYPE_RAIL, 8),
		BuildBendService(TileXY(26, 31), RailCurveShape::S, RAILTYPE_RAIL),
		BuildService(7),
		BuildService(8),
	};
	CheckTrips(parallel, filename + ".parallel.sav", ZoomLevel::Normal, 850);

	FlatWorld(2024);
	CheckClearance();
	CheckGuideways();
	CheckTangentPixels();

	for (auto type : {RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		FlatWorld(2024);
		const std::array guideways{
			BuildBendService(TileXY(16, 18), RailCurveShape::Arc45, type),
			BuildBendService(TileXY(19, 32), RailCurveShape::Arc135, type),
			BuildBendService(TileXY(30, 21), RailCurveShape::Arc180, type),
		};
		CheckTrips(guideways, filename + (type == RAILTYPE_MONO ? ".mono.sav" : ".maglev.sav"), ZoomLevel::Normal, 865);
	}

	FlatWorld(2024);
	const std::array modern{
		BuildService(8, RAILTYPE_MAGLEV),
		BuildService(4, RAILTYPE_MONO),
		BuildBendService(TileXY(25, 29), RailCurveShape::S, RAILTYPE_MONO),
		BuildBendService(TileXY(25, 32), RailCurveShape::S, RAILTYPE_MAGLEV),
	};
	CheckTrips(modern, filename + ".modern.sav", ZoomLevel::Normal, 850);
}

/** Form a plateau with full-width steps and a flat approach on each side. */
static void RampTerrain(bool along_y, bool reverse, int levels = 2)
{
	FlatWorld(2024);
	_settings_game.vehicle.never_expire_vehicles = true;
	StartupEngines();
	for (int y = 4; y <= 38; ++y) {
		for (int x = 4; x <= 54; ++x) {
			const auto tile = along_y ? TileXY(y, x) : TileXY(x, y);
			const int distance = reverse ? 52 - x : x;
			const int rise = std::clamp(std::min({distance - (35 - levels), 54 - x, x - 4, y - 4, 38 - y}), 0, levels);
			SetTileHeight(tile, 1 + rise);
		}
	}
}

/** A ramp and a bridge can share an edge with just one raised corner. */
static void CheckRampFoundations()
{
	for (auto dir : {DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW}) {
		const auto step = TileOffsByDiagDir(dir);
		const auto across = TileOffsByAxis(OtherAxis(DiagDirToAxis(dir)));
		const auto high = TileXY(30, 30), low = high - 3 * step;
		const auto bridge = high + step, far = bridge + 3 * step;
		const auto edge = std::max(high, bridge);
		for (auto corner : {edge, edge + across}) {
			FlatWorld(2024);
			SetTileHeight(edge, 2);
			SetTileHeight(edge + across, 2);
			const auto full = Command<Commands::BuildRailRamp>::Do(DoCommandFlag::Auto, high, low, RAILTYPE_RAIL);
			SetTileHeight(corner, 1);
			const auto partial = Command<Commands::BuildRailRamp>::Do(DoCommandFlag::Auto, high, low, RAILTYPE_RAIL);
			Require(full.Succeeded() && partial.Succeeded() && full.GetCost() == partial.GetCost(), "Ramp foundation cost");
			const auto slope = GetTileSlope(high);
			Require(!Command<Commands::BuildRailRamp>::Post(high, high + 3 * step, RAILTYPE_RAIL), "Ramp faces the wrong side of a slope");
			Require(Command<Commands::BuildBridge>::Post(bridge, far, TransportType::Rail, 0, RAILTYPE_RAIL, INVALID_ROADTYPE), "Bridge on one raised corner");
			{
				AutoRestoreBackup disable(_settings_game.construction.build_on_slopes, false);
				Require(!SetRailRampPreview(low, high, RAILTYPE_RAIL), "Ramp foundation with slope construction disabled");
			}
			for (auto start : {low, high}) {
				const auto end = start == low ? high : low;
				UpdateRailRampTargets(start, RAILTYPE_RAIL);
				Require(IsRailRampHighlighted(end) && SetRailRampPreview(start, end, RAILTYPE_RAIL), "Missing ramp preview at bridge");
				ClearRailRampPreview();
				Require(Command<Commands::BuildRailRamp>::Post(end, start, RAILTYPE_RAIL), "Build ramp next to bridge");
				/* Two pixels of rise per tile, including the end tiles. */
				auto centre = [](TileIndex tile) { return GetSlopePixelZ(TileX(tile) * TILE_SIZE + 8, TileY(tile) * TILE_SIZE + 8, true); };
				Require(centre(low) == 9 && centre(high) == 15 && centre(bridge) == 16, "Ramp ends at bridge");
				const RailRamp ramp(low, high);
				Require(ramp.VehicleZ(TileX(edge) * TILE_SIZE, TileY(edge) * TILE_SIZE) == 16, "Height mismatch at bridge");
				Require(Command<Commands::ClearArea>::Post(high, high, false), "Clear ramp next to bridge");
				Require(GetTileSlope(high) == slope && IsBridgeTile(bridge) && GetOtherBridgeEnd(bridge) == far, "Ramp removal changed terrain or bridge");
			}
		}
	}
}

/** The two centre lines project onto different points of the same ground tile. */
static void CheckSignalLevels(TileIndex tile, Axis axis, int height)
{
	const int x = TileX(tile) * TILE_SIZE + TILE_SIZE / 2;
	const int y = TileY(tile) * TILE_SIZE + TILE_SIZE / 2;
	const auto upper_point = RemapCoords(x, y, height);
	const auto lower_point = RemapCoords2(x, y);
	const auto upper = InverseRemapCoords2(upper_point.x, upper_point.y);
	const auto lower = InverseRemapCoords2(lower_point.x, lower_point.y);
	Require(TileVirtXY(upper.x, upper.y) == tile && TileVirtXY(lower.x, lower.y) == tile, "Expected one ground tile");
	const auto deck = PickRailSignalTarget(upper);
	const auto ground = PickRailSignalTarget(lower);
	Require(deck && deck->elevated && deck->tile == tile && deck->axis == axis, "Missed upper track");
	Require(ground && !ground->elevated && ground->tile == tile && ground->axis == OtherAxis(axis), "Missed lower track");
	Require((deck->start_z != deck->end_z) == (GetRailRampHead(tile) != INVALID_TILE), "Wrong signal preview grade");
	{
		AutoRestoreBackup transparent(_transparency_opt, TransparencyOptions{TransparencyOption::Bridges});
		AutoRestoreBackup invisible(_invisibility_opt, TransparencyOptions{TransparencyOption::Bridges});
		Require(PickRailSignalTarget(upper) == ground, "Selected a hidden deck");
	}

	/* Build on the deck, then edit the track directly below it. */
	auto *toolbar = ShowBuildRailToolbar(RAILTYPE_RAIL);
	toolbar->OnClick({}, WID_RAT_BUILD_SIGNALS, 1);
	toolbar->OnPlaceObject(upper, tile);
	toolbar->OnPlaceDrag(VPM_SIGNALDIRS, DDSP_BUILD_SIGNALS, upper);
	toolbar->OnPlaceMouseUp(VPM_SIGNALDIRS, DDSP_BUILD_SIGNALS, upper, tile, tile);
	const auto *span = GetBridgeSignals(deck->head);
	Require(span && span->signals.contains(tile) && !HasSignals(tile), "Deck click reached the lower track");
	Require(BuildSignal(tile, AxisToTrack(ground->axis), SignalType::Block, SignalVariant::Electric), "Build signal underneath");
	Require(Command<Commands::BridgeSignals>::Post(tile, tile, deck->head, SignalType::Block, SignalVariant::Electric, 1, true, false, false, SignalType::Block, SignalType::PathOneWay), "Remove upper signal");
	Require(GetBridgeSignals(deck->head) == nullptr && HasSignals(tile), "Removed the lower signal");
	Require(Command<Commands::RemoveSignal>::Post(tile, AxisToTrack(ground->axis)), "Remove lower signal");
	toolbar->OnPlaceObject(upper, tile);
	toolbar->OnPlaceMouseUp(VPM_SIGNALDIRS, DDSP_BUILD_SIGNALS, upper, tile, tile);
	Require(GetBridgeSignals(deck->head) != nullptr, "Rebuild upper signal");
	toolbar->OnPlaceObject(lower, tile);
	Require((_thd.place_mode & HT_DRAG_MASK) == HT_SPECIAL && _thd.select_proc == DDSP_BUILD_SIGNALS, "Lower track lost signal dragging");
	ResetObjectToPlace();
	toolbar->Close();
}

static void CheckRampConstruction()
{
	for (bool along_y : {false, true}) {
		for (bool reverse : {false, true}) {
			RampTerrain(along_y, reverse);
			auto at = [&](int x) {
				if (reverse) x = 51 - x;
				return along_y ? TileXY(20, x) : TileXY(x, 20);
			};
			const auto a = at(25), b = at(34);
			const auto fill = at(29), span = at(30);
			const auto track = along_y ? Track::X : Track::Y;
			auto rail = [&](TileIndex t) { return Command<Commands::BuildRail>::Post(t, RAILTYPE_RAIL, track, false); };
			auto road = [&](TileIndex t) { return Command<Commands::BuildRoad>::Post(t, along_y ? ROAD_X : ROAD_Y, ROADTYPE_ROAD, {}, TownID::Invalid()); };
			auto canal = [](TileIndex t) { return Command<Commands::BuildCanal>::Post(t, t, WaterClass::Canal, false); };
			auto build = [](TileIndex from, TileIndex to) { return Command<Commands::BuildRailRamp>::Post(to, from, RAILTYPE_RAIL); };
			auto clear = [](TileIndex t) { return Command<Commands::ClearArea>::Post(t, t, false); };

			/* The original bridge stays level. Its middle does not select a ramp. */
			Require(Command<Commands::BuildBridge>::Post(at(21), a, TransportType::Rail, 0, RAILTYPE_RAIL, INVALID_ROADTYPE), "Build normal bridge");
			Require(GetRailRampHead(at(23)) == INVALID_TILE && GetBridgeHeightAbove(at(23)) == 2, "Changed normal bridge");
			Require(rail(at(23)), "Build under a bridge");
			CheckSignalLevels(at(23), GetBridgeAxis(at(23)), 2 * TILE_HEIGHT);
			Require(clear(a) && _bridge_signals.empty() && Company::Get(_current_company)->infrastructure.signal == 0, "Remove normal bridge and signals");
			Require(!PickRailSignalTarget({int(TileX(at(23)) * TILE_SIZE + 8), int(TileY(at(23)) * TILE_SIZE + 8)}) && clear(at(23)), "Stale bridge selection");
			Require(!build(a, a) && !build(a, span) && !build(at(31), b), "Invalid ramp geometry");
			Require(build(at(26), at(35)) && clear(at(35)), "Flat upper approach");
			Require(build(at(29), b) && clear(b), "Steepest allowed grade");
			Require(build(at(26), b) && GetBridgeHeightAbove(at(30)) == 1 && GetBridgeHeightAbove(at(31)) == 2 && clear(at(28)), "Fractional clearance rounded up");
			Require(!build(a, b + TileDiffXY(1, 1)), "Off-axis ramp");
			Require(rail(fill) && !build(a, b) && !IsBridgeTile(a) && IsPlainRailTile(fill), "Ramp through track");
			Require(clear(fill), "Clear blocked ramp");
			const auto before = Company::Get(_current_company)->money;
			UpdateRailRampTargets(a, RAILTYPE_RAIL);
			Require(IsRailRampHighlighted(b) && !IsRailRampHighlighted(span), "Ramp guides");
			Require(!IsRailRampHighlighted(at(35)) && !SetRailRampPreview(a, at(35), RAILTYPE_RAIL), "Long ramp offered");
			Require(!build(a, at(35)) && !build(at(35), a), "Built a nine-tile incline");
			Require(SetRailRampPreview(a, b, RAILTYPE_RAIL), "Valid ramp preview");
			ClearRailRampPreview();
			Require(!IsRailRampHighlighted(b) && Company::Get(_current_company)->money == before && !IsBridgeTile(a), "Ramp preview side effects");
			Require(build(b, a), "Build downhill");
			Require(IsRailRampHead(a) && IsRailRampHead(b) && GetOtherBridgeEnd(a) == b, "Ramp heads");
			Require(GetBridgeHeightAbove(fill) == 1 && GetBridgeHeightAbove(span) == 2, "Wrong clearance");
			const auto upper = at(31);
			const int x = TileX(upper) * TILE_SIZE + 8, y = TileY(upper) * TILE_SIZE + 8;
			const int shift = (RailRamp(a, b).VehicleZ(x, y) - 8) / 2;
			const auto cursor = TileVirtXY(x - shift, y - shift);
			Require(PickRailRamp(cursor, {8 - shift, 8 - shift}) == upper, "Missed elevated deck");
			Require(!Command<Commands::TerraformLand>::Post(fill, SLOPE_N, true), "Raised land inside ramp");
			Require(!rail(fill) && !road(fill) && !canal(fill), "Built inside embankment");
			Require(rail(span) && road(at(31)) && canal(at(32)), "Build below deck");
			CheckSignalLevels(span, GetBridgeAxis(span), RailRamp(a, b).VehicleZ(TileX(span) * TILE_SIZE + 8, TileY(span) * TILE_SIZE + 8));
			Require(clear(span) && IsPlainRailTile(span) && IsNormalRoadTile(at(31)) && IsCanal(at(32)), "Demolition damaged lower route");
			Require(!IsBridgeAbove(fill) && !IsBridgeTile(b) && !IsBridgeTile(a) && _bridge_signals.empty() && Company::Get(_current_company)->infrastructure.signal == 0, "Incomplete removal");
			const auto original = Company::Get(_current_company)->infrastructure.rail;
			Require(build(a, b) && Command<Commands::ClearArea>::Post(at(32), fill, false), "Drag across lower routes");
			Require(build(a, b) && clear(fill), "Build uphill over existing routes");
			Require(Company::Get(_current_company)->infrastructure.rail == original && IsPlainRailTile(span) && IsNormalRoadTile(at(31)) && IsCanal(at(32)), "Ramp accounting");
		}
	}
}

/** Check both OpenGFX rails across the entire incline, including the ends. */
static void CheckRampRails(const RailRamp &ramp, RailType type, ZoomLevel zoom)
{
	const int scale = UnScaleByZoom(ZOOM_BASE, zoom);
	const int sign = ramp.axis == Axis::X ? -1 : 1;
	const int width = (ramp.length + 2) * 32, height = width / 2 + 32;
	const int x0 = sign < 0 ? width - 32 : 32;
	const int stride = width * scale;
	const auto origin = RemapCoords(TileX(ramp.north) * TILE_SIZE, TileY(ramp.north) * TILE_SIZE, ramp.start * TILE_HEIGHT);
	std::vector<uint8_t> pixels(static_cast<size_t>(stride) * height * scale);
	AutoRestoreBackup pitch(_screen.pitch, stride);
	constexpr int base = ZOOM_BASE;
	DrawPixelInfo dpi{pixels.data(), origin.x - x0 * base, origin.y, width * base, height * base, stride, zoom};
	AutoRestoreBackup current(_cur_dpi, &dpi);
	for (auto tile = ramp.north;; tile += TileOffsByAxis(ramp.axis)) {
		DrawRailRampTile(ramp, tile, type, false, zoom);
		if (tile == ramp.south) break;
	}

	/* The diagonal sprites have 11 quarter units between rail centres. */
	const int run = ramp.length * TILE_SIZE;
	for (int x = -32 * scale; x < ramp.length * 32 * scale; ++x) {
		const double dx = sign * ((sign * x + 0.5) / scale - 1);
		for (double across : {8 - 1.375, 8 + 1.375}) {
			const double along = dx / 2 + across;
			if (along < 1 || along > run - 1) continue;
			const double fraction = along / run;
			const double centre = (along + across - 0.25 - fraction * ramp.rise * TILE_HEIGHT) * scale;
			int hits = 0;
			for (int y = static_cast<int>(centre) - scale; y <= static_cast<int>(centre) + scale; ++y) {
				if (std::abs(y + 0.5 - centre) > scale / 2.0 + 1e-6) continue;
				const auto shade = pixels[y * stride + x0 * scale + sign * x];
				if (shade >= (ramp.axis == Axis::X ? 6 : 5) && shade <= 7) ++hits;
			}
			Require(hits >= scale, "Gap in a ramp rail");
		}
	}
}

static void CheckRampLengths()
{
	for (bool along_y : {false, true}) {
		for (bool reverse : {false, true}) {
			for (int levels = 1; levels <= 4; ++levels) {
				RampTerrain(along_y, reverse, levels);
				auto at = [&](int i) {
					if (reverse) i = 51 - i;
					return along_y ? TileXY(20, i) : TileXY(i, 20);
				};
				const auto type = reverse ? RAILTYPE_ELECTRIC : RAILTYPE_RAIL;
				for (int length = 2 * levels; length <= 8; ++length) {
					const RailRamp ramp(at(33 - length), at(34));
					Require(Command<Commands::BuildRailRamp>::Post(ramp.south, ramp.north, type), "Valid incline length");
					for (int i = 33 - length; i <= 34; ++i) {
						const auto tile = at(i);
						const int x = TileX(tile) * TILE_SIZE + 8, y = TileY(tile) * TILE_SIZE + 8;
						const auto p = RemapCoords(x, y, ramp.VehicleZ(x, y));
						const auto target = PickRailSignalTarget(InverseRemapCoords2(p.x, p.y));
						Require(target && target->elevated && target->tile == tile, "Signal cursor missed ramp centre");
					}
					for (auto zoom : {ZoomLevel::Normal, ZoomLevel::In2x, ZoomLevel::In4x}) CheckRampRails(ramp, type, zoom);
					Require(Command<Commands::ClearArea>::Post(ramp.north, ramp.north, false), "Clear test ramp");
				}
			}
		}
	}
}

/** Compare the actual pixels with the base set's tile selection at each close zoom. */
static void CheckSignalOutlines()
{
	const auto tile = TileXY(20, 20);
	const auto origin = RemapCoords(TileX(tile) * TILE_SIZE, TileY(tile) * TILE_SIZE, TILE_HEIGHT);
	constexpr int base = ZOOM_BASE, width = 80 * base, height = 64 * base;
	for (auto zoom : {ZoomLevel::Normal, ZoomLevel::In2x, ZoomLevel::In4x}) {
		const int stride = UnScaleByZoom(width, zoom);
		AutoRestoreBackup pitch(_screen.pitch, stride);
		auto paint = [&](auto draw) {
			std::vector<uint8_t> pixels(static_cast<size_t>(stride) * UnScaleByZoom(height, zoom));
			DrawPixelInfo dpi{pixels.data(), origin.x - width / 2, origin.y - 16 * base, width, height, stride, zoom};
			AutoRestoreBackup current(_cur_dpi, &dpi);
			draw();
			return pixels;
		};
		auto reference = [&](Slope slope, PaletteID palette) {
			return paint([&] { DrawSpriteViewport(SPR_SELECT_TILE + SlopeToSpriteOffset(slope), palette, origin.x, origin.y - 7 * base); });
		};
		for (auto axis : {Axis::X, Axis::Y}) {
			constexpr int level = TILE_HEIGHT * base;
			for (int rise : {-level, 0, level}) {
				const auto dir = AxisToDiagDir(axis);
				const auto slope = rise == 0 ? SLOPE_FLAT : InclinedSlope(rise > 0 ? dir : ReverseDiagDir(dir));
				RailSignalTarget target{tile, axis, level + std::max(-rise, 0), level + std::max(rise, 0), false};
				const auto white = reference(slope, PAL_NONE);
				Require(paint([&] { target.Draw(false); }) == white, "Ground highlight differs from normal selection");
				target.elevated = true;
				const auto yellow = paint([&] { target.Draw(false); });
				Require(std::ranges::equal(white, yellow, [](uint8_t a, uint8_t b) { return (a == 0) == (b == 0); }), "Deck highlight changed the tile outline");
				Require(white != yellow && std::ranges::count(yellow, PC_YELLOW.p) > 0, "Missing yellow deck highlight");
				Require(paint([&] { target.Draw(true); }) == reference(slope, PALETTE_SEL_TILE_RED), "Removal highlight differs from normal selection");
			}
			const auto flat = reference(SLOPE_FLAT, PAL_NONE);
			/* Each edge of a gentle ramp rises or falls by at most half a level. */
			for (int rise = -level / 2; rise <= level / 2; ++rise) {
				RailSignalTarget target{tile, axis, level, level + rise, true};
				const auto ramp = paint([&] { target.Draw(false); });
				Require(std::ranges::count(ramp, 0) == std::ranges::count(flat, 0), "Ramp highlight lost outline pixels");
			}
		}
	}
}

/** A retaining wall at a tile joint used to cover the next tile's rails
 * on a descending ramp. Draw the same track in both sorting orders. */
static void CheckRampPixels()
{
	GfxClearSpriteCache();
	Require(BlitterFactory::SelectBlitter("8bpp-simple") != nullptr, "Ramp palette blitter");
	CheckRampLengths();
	RampTerrain(true, true);
	CheckSignalOutlines();
	constexpr int width = 384, height = 208, base = ZOOM_BASE;
	AutoRestoreBackup pitch(_screen.pitch, width);
	AutoRestoreBackup reservations(_settings_client.gui.show_track_reservation, true);
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		const int x = 18 + 4 * type;
		const RailRamp ramp(TileXY(x, 17), TileXY(x, 26));
		Require(Command<Commands::BuildRailRamp>::Post(ramp.south, ramp.north, type), "Descending ramp");
		const auto origin = RemapCoords(x * TILE_SIZE, 17 * TILE_SIZE, 3 * TILE_HEIGHT);
		auto paint = [&](bool reverse) {
			std::vector<uint8_t> pixels(width * height);
			DrawPixelInfo dpi{pixels.data(), origin.x - 32 * base, origin.y, width * base, height * base, width, ZoomLevel::Normal};
			AutoRestoreBackup current(_cur_dpi, &dpi);
			for (int i = 0; i < 10; ++i) DrawRailRampTile(ramp, TileXY(x, reverse ? 26 - i : 17 + i), type, false, ZoomLevel::Normal);
			return pixels;
		};
		const auto reference = paint(false);
		Require(std::ranges::count_if(reference, [](uint8_t pixel) { return pixel != 0; }) > 3000, "Empty ramp image");
		Require(reference == paint(true), "Ramp wall overlaps adjacent track");

		/* A train can reserve just its entry head until it reaches the exit. */
		Require(TryReserveRailTrack(ramp.north, Track::Y), "Reserve north ramp head");
		const auto shaded = paint(false);
		Require(shaded != reference, "Unshaded north reservation");
		UnreserveRailTrack(ramp.north, Track::Y);
		Require(TryReserveRailTrack(ramp.south, Track::Y), "Reserve south ramp head");
		Require(paint(false) == shaded, "Ramp shading depends on travel direction");
		{
			AutoRestoreBackup hidden(_settings_client.gui.show_track_reservation, false);
			Require(paint(false) == reference, "Visible reservation with display disabled");
		}
		UnreserveRailTrack(ramp.south, Track::Y);
		Require(paint(false) == reference, "Stale ramp reservation");
	}
	GfxClearSpriteCache();
	BlitterFactory::SelectBlitter("null");
}

static VehicleID BuildRampService(int y, RailType type, bool bridge = false)
{
	const auto depot = TileXY(5, y), a = TileXY(9, y), b = TileXY(39, y);
	if (bridge) {
		Require(Command<Commands::BuildBridge>::Post(TileXY(34, y), TileXY(25, y), TransportType::Rail, 4, type, INVALID_ROADTYPE), "Build rail bridge");
	} else {
		Require(Command<Commands::BuildRailRamp>::Post(TileXY(34, y), TileXY(25, y), type), "Build 1 in 5 ramp");
	}
	Require(Command<Commands::BuildRailDepot>::Post(depot, type, DiagDirection::SW), "Ramp depot");
	for (auto station : {a, b}) Require(Command<Commands::BuildRailStation>::Post(station, type, Axis::X, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Ramp station");
	for (int x = 6; x < 39; ++x) {
		if (x < 9 || (x >= 13 && x < 25) || x >= 35) Require(Command<Commands::BuildRail>::Post(TileXY(x, y), type, Track::X, false), "Ramp approach");
	}
	return BuyTrain(depot, a, b, type);
}

/** A separate service crosses below all four ramps. */
static VehicleID BuildLowerService(int x)
{
	const auto depot = TileXY(x, 3), a = TileXY(x, 5), b = TileXY(x, 34);
	Require(Command<Commands::BuildRailDepot>::Post(depot, RAILTYPE_RAIL, DiagDirection::SE), "Lower depot");
	for (auto station : {a, b}) Require(Command<Commands::BuildRailStation>::Post(station, RAILTYPE_RAIL, Axis::Y, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Lower station");
	for (int y = 4; y < 34; ++y) {
		if (y < 5 || y > 8) Require(Command<Commands::BuildRail>::Post(TileXY(x, y), RAILTYPE_RAIL, Track::Y, false), "Lower track");
	}
	return BuyTrain(depot, a, b, RAILTYPE_RAIL);
}

/** The second train must enter the deck while the first one is still on it.
 * The occupied section must survive a save and reload. */
static void CheckBridgeSignals(const std::string &filename, bool bridge, SignalType type)
{
	RampTerrain(false, false, bridge ? 0 : 2);
	auto at = [](int x) { return TileXY(x, 20); };
	const auto leader = BuildRampService(20, RAILTYPE_RAIL, bridge);
	auto edit = [&](int start, int end, bool remove = false) {
		return Command<Commands::BridgeSignals>::Post(at(start), at(end), at(34), type, SignalVariant::Electric, 5, remove, false, false, SignalType::Block, SignalType::PathOneWay);
	};
	Require(!edit(24, 27) && !edit(27, 35), "Signal drag escaped the deck");
	const auto quote = Command<Commands::BridgeSignals>::Do(DoCommandFlag::QueryCost, at(25), at(34), at(25), type, SignalVariant::Electric, 3, false, false, false, SignalType::Block, SignalType::PathOneWay);
	Require(quote.Succeeded() && quote.GetCost() > 0 && _bridge_signals.empty(), "Signal cost query changed the deck");
	Require(Command<Commands::BridgeSignals>::Post(at(25), at(25), at(25), SignalType::PathOneWay, SignalVariant::Semaphore, 1, false, false, false, SignalType::Path, SignalType::PathOneWay), "One-way head signal");
	Require(GetBridgeSignals(at(25))->Allows(at(25)) && !GetBridgeSignals(at(34))->Allows(at(34)), "One-way direction");
	Require(edit(25, 25) && !GetBridgeSignals(at(25))->Allows(at(25)) && GetBridgeSignals(at(34))->Allows(at(34)), "Rotate one-way signal");
	Require(Command<Commands::BridgeSignals>::Post(at(25), at(25), at(25), SignalType::Block, SignalVariant::Electric, 1, false, true, false, SignalType::Block, SignalType::PathOneWay), "Convert one-way signal");
	const auto converted = GetBridgeSignals(at(25))->signals.at(at(25));
	Require(converted.type == SignalType::Block && converted.variant == SignalVariant::Electric && converted.directions == 2, "Conversion changed direction");
	Require(edit(25, 25, true), "Remove converted signal");
	Require(edit(34, 25) && edit(25, 34, true), "Reverse signal drag");
	Require(Command<Commands::BuildSignalLong>::Post(at(22), at(36), Track::X, type, SignalVariant::Electric, false, false, false, 3), "Drag from approach");
	const auto *dragged = GetBridgeSignals(at(25));
	Require(dragged && dragged->signals.size() == 4 && dragged->signals.contains(at(25)) && dragged->signals.contains(at(34)), "Drag lost spacing at bridge head");
	Require(Command<Commands::RemoveSignalLong>::Post(at(36), at(22), Track::X, false), "Remove across bridge");
	Require(GetBridgeSignals(at(25)) == nullptr, "Drag left deck signals");
	Require(Command<Commands::BuildSignalLong>::Post(at(22), at(23), Track::X, type, SignalVariant::Electric, false, true, true, 3), "Auto-fill from approach");
	Require(GetBridgeSignals(at(25)) && GetBridgeSignals(at(25))->signals.size() == 4 && HasSignals(at(37)), "Auto-fill stopped at the bridge");
	Require(Command<Commands::RemoveSignalLong>::Post(at(22), at(23), Track::X, true) && GetBridgeSignals(at(25)) == nullptr, "Auto-remove from approach");
	Require(edit(27, 32), "Space signals on the deck");
	Require(BuildSignal(at(23), Track::X, type, SignalVariant::Electric), "Entry signal before deck");
	if (!HasSignalOnTrackdir(at(23), Trackdir::X_SW)) Require(BuildSignal(at(23), Track::X, type, SignalVariant::Electric), "Rotate approach signal");
	const auto expected = type == SignalType::Block ? 6U : 3U;
	Require(GetBridgeSignals(at(25))->signals.size() == 2 && Company::Get(_current_company)->infrastructure.signal == expected, "Deck signal spacing");
	auto toggle = [](VehicleID id) { Require(Command<Commands::StartStopVehicle>::Post(Train::Get(id)->tile, id, true), "Start or stop bridge train"); };
	auto run_until = [](auto condition) {
		for (int tick = 0; tick < 2200; ++tick) {
			StateGameLoop();
			if (condition()) return true;
		}
		return false;
	};
	auto position = [](const Train *unit) { return unit->x_pos / static_cast<int>(TILE_SIZE); };
	toggle(leader);
	Require(run_until([&] { return position(Train::Get(leader)) == 30; }), "Leader did not reach the middle section");
	toggle(leader);
	const auto follower = BuyTrain(at(5), at(9), at(39), RAILTYPE_RAIL);
	toggle(follower);
	auto waiting = [&] {
		const auto *train = Train::Get(follower);
		return position(train) == 27 && train->cur_speed == 0;
	};
	Require(run_until(waiting), "Follower did not wait on the deck");
	Require(!GetBridgeSignals(at(25))->Free(at(25), at(27)), "Occupied section shows green");
	Require(!edit(27, 32, true), "Changed spacing under moving trains");
	Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save occupied deck");
	_file_to_saveload.SetMode(FIOS_TYPE_FILE);
	_file_to_saveload.name = filename;
	SwitchToMode(SwitchMode::LoadGame);
	const auto *span = GetBridgeSignals(at(34));
	Require(span && span->signals.at(at(32)).type == type && Company::Get(_current_company)->infrastructure.signal == expected, "Lost deck signals on reload");
	Require(waiting() && !span->Free(at(25), at(27)), "Lost occupied deck block on reload");
	toggle(leader);
	Require(run_until([&] {
		if (position(Train::Get(leader)->Last()) > 32) return true;
		Require(position(Train::Get(follower)) == 27, "Follower passed the last wagon");
		return false;
	}),
			"Leader did not leave the middle section");
	Require(run_until([&] { return position(Train::Get(follower)) == 32; }), "Follower failed to advance one section");
	Require(run_until([&] { return Train::Get(leader)->tile == at(39); }), "Leader did not reach the station");
	Require(position(Train::Get(follower)) == 32, "Follower entered occupied exit block");
}

static void CheckRampTrips(const std::string &filename)
{
	RampTerrain(false, false);
	std::array<VehicleID, 4> trains{};
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		const int y = 10 + type * 7;
		const auto id = BuildRampService(y, type);
		if (type != RAILTYPE_RAIL) {
			/* Include both heads, then run in both directions above the lower service. */
			const auto head = TileXY(25, y);
			Require(Command<Commands::BridgeSignals>::Post(head, TileXY(34, y), head, SignalType::Block, SignalVariant::Semaphore, 3, false, false, false, SignalType::Block, SignalType::PathOneWay), "Signals on both ramp heads");
		}
		trains[type] = id;
		Require(Command<Commands::StartStopVehicle>::Post(Train::Get(id)->tile, id, true), "Start ramp train");
	}
	const auto lower = BuildLowerService(30);
	Require(Command<Commands::StartStopVehicle>::Post(Train::Get(lower)->tile, lower, true), "Start lower train");
	std::array<bool, 4> passed_below{};
	std::array<int, 4> trips{};
	auto reload = [&]() {
		Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save ramp");
		_file_to_saveload.SetMode(FIOS_TYPE_FILE);
		_file_to_saveload.name = filename;
		SwitchToMode(SwitchMode::LoadGame);
	};
	bool restored_head = false;
	bool saved = false;
	for (int tick = 0; tick < 5000; ++tick) {
		StateGameLoop();
		const auto *below = Train::Get(lower);
		Require(below->z_pos == 8 && !below->vehstatus.Test(VehState::Crashed), "Train below ramp");
		for (size_t i = 0; i < trains.size(); ++i) {
			if (below->tile == TileXY(30, 10 + i * 7)) passed_below[i] = true;
			const auto *train = Train::Get(trains[i]);
			int64_t resistance = 0;
			for (auto *v = train; v != nullptr; v = v->Next()) {
				const int distance = v->x_pos - 25 * 16;
				if (distance < 0 || distance >= 10 * 16) continue;
				const int height = 8 + (distance + 5) / 10;
				Require(v->z_pos == height && IsRailRampHead(v->tile), "Vehicle left the ramp surface");
				/* On this grade the height changes by one pixel every 10 movement steps.
				 * At 4x zoom the sprite and camera must follow each quarter pixel. */
				const int expected = 8 * ZOOM_BASE + (distance * ZOOM_BASE + 5) / 10;
				const auto offset = RailVehicleOffset(*v, true);
				Require(offset.x == 0 && height * static_cast<int>(ZOOM_BASE) - offset.y == expected, "Uneven ramp movement");
				Require(RailVehicleOffset(*v).y == offset.y, "Ramp camera drift");
				const bool uphill = v->GetMovingDirection() == Direction::SW;
				resistance += (uphill ? 1 : -1) * static_cast<int64_t>(v->gcache.cached_slope_resistance) / 5;
				Require(!v->gv_flags.Any({GroundVehicleFlag::GoingUp, GroundVehicleFlag::GoingDown}), "Standard slope resistance on ramp");
				if (v == train && height == 16 && uphill == (trips[i] % 2 == 0)) ++trips[i];
			}
			Require(train->GetSlopeResistance() == resistance, "Wrong ramp resistance");
		}
		auto *engine = Train::Get(trains[0]);
		if (!restored_head && engine->tile == TileXY(25, 10) && engine->z_pos == 9) {
			/* Reproduce a save made with a level entry tile. */
			engine->z_pos = TILE_HEIGHT;
			reload();
			Require(Train::Get(trains[0])->z_pos == 9, "Stale height on the ramp entrance");
			restored_head = true;
		}
		if (!saved && trips[0] == 1) {
			const auto middle = TileXY(30, 10);
			Require(!Command<Commands::ClearArea>::Post(middle, middle, false), "Removed occupied ramp");
			reload();
			Require(IsRailRampHead(TileXY(25, 10)) && GetBridgeHeightAbove(middle) == 2 && Train::Get(trains[0])->z_pos == 16, "Reload ramp train");
			saved = true;
		}
		if (passed_below.back() && std::ranges::all_of(trips, [](int n) { return n >= 2; })) break;
	}
	Require(std::ranges::all_of(passed_below, [](bool hit) { return hit; }), "Train missed a lower crossing");
	Require(restored_head && saved && std::ranges::all_of(trips, [](int n) { return n >= 2; }), "Ramp return trips");
}

/** Raise a plateau up to the edge of the high end tile. */
static void CurvePlateau(TileIndex high, bool along_x, int direction)
{
	const int edge = static_cast<int>(along_x ? TileX(high) : TileY(high)) + (direction < 0);
	for (int x = 5; x <= 40; ++x) {
		for (int y = 5; y <= 40; ++y) {
			SetTileHeight(TileXY(x, y), (along_x ? x - edge : y - edge) * direction >= 0 ? 2 : 1);
		}
	}
}

static void CheckInclineRadius(TileIndex a, TileIndex b, bool side, bool allowed)
{
	auto *company = Company::Get(_current_company);
	const auto before = company->infrastructure.rail;
	Viewport vp{};
	vp.virtual_top = 2048;
	vp.virtual_left = -2048;
	vp.virtual_width = vp.virtual_height = 4096;
	UpdateRailCurveTargets(a, RAILTYPE_RAIL, vp, RailCurveShape::Arc90);
	Require(IsRailCurveHighlighted(b) == allowed, "Incorrect grade guide");
	ClearRailCurvePreview();
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		auto quote = [&](TileIndex start, TileIndex end) {
			return Command<Commands::BuildRailCurve>::Do(DoCommandFlag::Auto, end, start, type, side, RailCurveShape::Arc90);
		};
		const auto forward = quote(a, b), reverse = quote(b, a);
		Require(forward.Succeeded() == allowed && reverse.Succeeded() == allowed && _rail_curves.empty(), "Curve grade or radius");
		if (!allowed) continue;
		Require(forward.GetCost() == reverse.GetCost(), "Reversed grade price");
		{
			AutoRestoreBackup disable(_settings_game.construction.build_on_slopes, false);
			Require(quote(a, b).Failed(), "Incline with slope construction disabled");
		}
		const auto money = company->money;
		Require(Command<Commands::BuildRailCurve>::Post(a, b, type, side, RailCurveShape::Arc90), "Build inclined bend");
		Require(money - company->money == forward.GetCost(), "Incline price differs from quote");
		const auto *curve = GetRailCurve(a);
		Require(curve && curve->IsIncline() && ValidateRailCurveTracks(), "Missing inclined bend");
		const int start_z = GetTilePixelZ(a) * CurvePoint::UNIT;
		const int end_z = GetTilePixelZ(b) * CurvePoint::UNIT;
		for (int i = 0; i <= curve->Length(); ++i) {
			const auto &p = curve->path[i];
			Require(p.z == start_z + RoundDivSU((end_z - start_z) * i, curve->Length()), "Uneven grade on the curve");
		}
		const auto &middle = curve->steps[curve->steps.size() / 2];
		Require(!Command<Commands::BuildRail>::Post(middle.tile, type, Track::X, false), "Built through inclined bend");
		Require(!Command<Commands::TerraformLand>::Post(a, SLOPE_N, true), "Changed incline terrain");
		Require(BuildSignal(middle.tile, middle.track, SignalType::Block, SignalVariant::Electric), "Signal on incline");
		Require(Command<Commands::RemoveRail>::Post(middle.tile, middle.track), "Remove inclined bend");
		Require(_rail_curves.empty() && company->infrastructure.rail == before && company->infrastructure.signal == 0, "Left part of the incline");
		Require(GetTilePixelZ(a) * CurvePoint::UNIT == start_z && GetTilePixelZ(b) * CurvePoint::UNIT == end_z, "Changed terrain");
	}
}

/** Test each orientation with either end on the plateau. Both drag
 * directions must have the same price and the same vertical profile. */
static void CheckInclineConstruction()
{
	FlatWorld(2024);
	const auto a = TileXY(24, 24);
	for (int sign : {-1, 1}) {
		for (bool side : {false, true}) {
			for (bool uphill : {false, true}) {
				const bool along_x = side != uphill;
				for (int radius = 1; radius <= 6; ++radius) {
					const auto b = TileAddWrap(a, radius, sign * radius);
					CurvePlateau(uphill ? b : a, along_x, (uphill ? 1 : -1) * (along_x ? 1 : sign));
					CheckInclineRadius(a, b, side, radius >= 2 && radius <= 5);
				}
			}
		}
	}

	const auto b = TileXY(29, 19);
	CurvePlateau(b, false, -1);
	auto can_build = [&]() {
		return Command<Commands::BuildRailCurve>::Do(DoCommandFlag::Auto, b, a, RAILTYPE_RAIL, true, RailCurveShape::Arc90).Succeeded();
	};
	Require(can_build(), "Missing incline on low ground");
	SetTileHeight(TileXY(28, 23), 0);
	Require(!can_build(), "Incline over a depression");
	SetTileHeight(TileXY(28, 23), 1);
	SetTileHeight(b, 1);
	Require(!can_build(), "Incline with a sloping end");
}

/** Follow the whole consist up and down the same curve. Reload with
 * the engine on the incline and at least one wagon still on the approach. */
static void CheckInclineTrips(const std::string &filename)
{
	for (auto type : {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO, RAILTYPE_MAGLEV}) {
		FlatWorld(type < RAILTYPE_MONO ? 1985 : 2024);
		const int radius = 2 + type;
		CurvePlateau(TileXY(18 + radius, 18), false, -1);
		const auto id = BuildService(radius, type);
		const auto start = TileXY(18, 18 + radius);
		const int low = GetTilePixelZ(start), high = GetTilePixelZ(TileXY(18 + radius, 18));
		const auto signal = GetRailCurve(start)->steps.at(radius);
		Require(BuildSignal(signal.tile, signal.track, SignalType::Block, SignalVariant::Electric), "Incline signal");
		Require(Command<Commands::StartStopVehicle>::Post(Train::Get(id)->tile, id, true), "Run incline train");
		int visits = 0;
		auto last = StationID::Invalid();
		bool saved = false;
		std::array<bool, 2> crossed{};
		for (int tick = 0; tick < 5000 && visits < 3; ++tick) {
			StateGameLoop();
			const auto *train = Train::Get(id);
			if (train->current_order.IsType(OT_LOADING) && train->last_station_visited != last) {
				last = train->last_station_visited;
				++visits;
			}
			const auto *curve = GetRailCurve(start);
			Require(curve && curve->IsIncline() && HasSignalOnTrack(signal.tile, signal.track), "Lost incline or signal");
			int64_t resistance = 0;
			for (auto *unit = train; unit != nullptr; unit = unit->Next()) {
				if (!IsInclinedRailCurve(unit->tile)) continue;
				const auto *p = CurveTrainPoint(*unit);
				Require(p && unit->z_pos == p->Z(), "Vehicle height on curve");
				Require(!unit->gv_flags.Any({GroundVehicleFlag::GoingUp, GroundVehicleFlag::GoingDown}), "Full slope resistance on curve");
				const auto projected = RemapCoords(p->x, p->y, p->z);
				const auto native = RemapCoords(unit->x_pos, unit->y_pos, unit->z_pos);
				const auto offset = RailVehicleOffset(*unit);
				Require(native.x + offset.x == RoundDivSU(projected.x, CurvePoint::UNIT) && native.y + offset.y == RoundDivSU(projected.y, CurvePoint::UNIT), "Camera left the inclined rails");
				resistance += static_cast<int64_t>(unit->gcache.cached_slope_resistance) * TILE_SIZE / curve->Length();
				if (unit == train->Last() && p->Z() > low && p->Z() < high) {
					Require(visits == 1 || visits == 2, "Unexpected trip on the incline");
					crossed[visits - 1] = true;
				}
			}
			Require(train->GetSlopeResistance() == (visits == 1 ? resistance : -resistance), "Wrong resistance on curved incline");
			if (!saved && train->tile == start && train->z_pos > low && !CurveTrainPoint(*train->Last())) {
				Require(!Command<Commands::ClearArea>::Post(start, start, false), "Removed occupied incline");
				Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save occupied incline");
				_file_to_saveload.SetMode(FIOS_TYPE_FILE);
				_file_to_saveload.name = filename;
				SwitchToMode(SwitchMode::LoadGame);
				const auto *engine = Train::Get(id);
				const auto *p = CurveTrainPoint(*engine);
				Require(p && p->Z() == engine->z_pos, "Height after loading an incline");
				saved = true;
			}
		}
		Require(saved && visits == 3 && crossed[0] && crossed[1], "Incline return trip");
	}

	/* Both trains use opposite half tracks on the same two tiles. */
	FlatWorld(1985);
	CurvePlateau(TileXY(22, 18), false, -1);
	const std::array parallel{BuildService(3), BuildService(4)};
	Require(GetRailCurveLocations(TileXY(20, 21)).size() == 2 && GetRailCurveLocations(TileXY(21, 20)).size() == 2, "Missing parallel incline");
	CheckTrips(parallel, filename + ".parallel.sav", ZoomLevel::Normal, 640, true);
}

struct CurveDriver : VideoDriver_Null {
	static inline std::string path;
	static inline bool passed = false;

	void MainLoop() override
	{
		::GameLoop();
		try {
			CheckInclineConstruction();
			CheckInclineTrips(path + ".incline.sav");
			CheckCurvePicker();
			CheckCurveRemoval();
			CheckTurnoutRemovalPreview();
			CheckTurnoutExit();
			CheckTurnoutCurvePairs();
			CheckCurvedTurnouts();
			CheckMultiBranchConstruction();
			CheckOffsetTurnouts();
			CheckSurvivingCurve();
			CheckTurnoutConstruction();
			CheckTurnoutTrips(path + ".turnout.sav", SignalType::Block, false);
			CheckTurnoutTrips(path + ".turnout-path.sav", SignalType::Path, false);
			for (int offset : {0, 1}) {
				CheckTurnoutTrips(path + ".fork.sav", SignalType::Block, true, offset);
				CheckTurnoutTrips(path + ".fork-path.sav", SignalType::Path, true, offset);
				CheckMultiBranchTrips(path + ".multi.sav", SignalType::Block, offset);
				CheckMultiBranchTrips(path + ".multi-path.sav", SignalType::Path, offset);
			}
			CheckRampFoundations();
			CheckRampConstruction();
			CheckRampPixels();
			CheckBridgeSignals(path + ".deck.sav", false, SignalType::Block);
			CheckBridgeSignals(path + ".bridge.sav", true, SignalType::Path);
			CheckRampTrips(path + ".ramps.sav");
			CheckCurveSignals(path + ".signals.sav", SignalType::Block);
			CheckCurveSignals(path + ".path.sav", SignalType::Path);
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
