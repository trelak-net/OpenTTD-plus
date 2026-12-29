/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file design.cpp Regression for linked profiles, rail upgrades and local templates. */

#include "stdafx.h"
#include "probe.h"
#include "rail_design.h"
#include "investment.h"
#include "command_func.h"
#include "company_base.h"
#include "company_func.h"
#include "engine_func.h"
#include "rail.h"
#include "rail_cmd.h"
#include "openttd.h"
#include "order_cmd.h"
#include "station_cmd.h"
#include "station_map.h"
#include "train.h"
#include "vehicle_cmd.h"
#include "rail_map.h"
#include "clear_map.h"
#include "saveload/saveload_func.h"
#include "core/backup_type.hpp"
#include "gfx_func.h"
#include "landscape.h"
#include "palette_func.h"
#include "settings_type.h"
#include "texteff.hpp"
#include "timer/timer_game_economy.h"
#include "transparency.h"
#include "viewport_func.h"
#include "zoom_func.h"
#include "safeguards.h"

extern Company *DoStartupNewCompany(bool is_ai, CompanyID company);
using Shape = AlignmentShape;
using Action = ProjectAction;

static bool Send(const RailLayout &layout, Action action, uint32_t id = 0, uint32_t cost = 0)
{
	return Command<Commands::ManageInvestment>::Post(layout.anchor, id, id ? _rail_projects.at(id).revision : 0, to_underlying(action), cost, layout.Encode());
}

static Money Build(const RailLayout &layout, uint32_t id)
{
	const auto *prior = id ? &_rail_projects.at(id) : nullptr;
	auto plan = PlanRailDesign(layout, _current_company, prior);
	Require(plan.valid, "Invalid design for construction");
	auto money = Company::Get(_current_company)->money;
	Require(!Send(layout, Action::DesignBuild, id, plan.cost.base() + 1), "Accepted stale quote");
	Require(Send(layout, Action::DesignBuild, id, plan.cost.base()), "Build design");
	Require(Company::Get(_current_company)->money == money - plan.cost, "Incorrect design charge");
	return plan.cost;
}

/** Draw the real tile and alignment layers with the OpenGFX palette. */
static std::vector<uint8_t> CurveFrame(Point centre, ZoomLevel zoom)
{
	const int scale = UnScaleByZoom(ZOOM_BASE, zoom);
	const int w = 96 * scale, h = 48 * scale;
	std::vector<uint8_t> pixels(static_cast<size_t>(w) * h);
	DrawPixelInfo dpi{.dst_ptr = pixels.data(), .left = 0, .top = 0, .width = w, .height = h, .pitch = w, .zoom = ZoomLevel::Min};
	AutoRestoreBackup screen(_screen, dpi);
	AutoRestoreBackup animation(_screen_disable_anim, true);
	AutoRestoreBackup current(_cur_dpi, &dpi);
	Viewport vp{};
	vp.zoom = zoom;
	vp.width = w;
	vp.height = h;
	vp.virtual_width = ScaleByZoom(w, zoom);
	vp.virtual_height = ScaleByZoom(h, zoom);
	vp.virtual_left = centre.x - vp.virtual_width / 2;
	vp.virtual_top = centre.y - vp.virtual_height / 2;
	ViewportDoDraw(vp, vp.virtual_left, vp.virtual_top, vp.virtual_left + vp.virtual_width, vp.virtual_top + vp.virtual_height);
	return pixels;
}

/** Check one full fence panel on each side of the joint after the tile loop adds the approach fences. */
static void CheckFenceJoin(const AlignmentPoint &p, bool along_y, ZoomLevel zoom)
{
	const auto frame = CurveFrame(RemapCoords(p.X(), p.Y(), p.Z()), zoom);
	const int scale = UnScaleByZoom(ZOOM_BASE, zoom);
	for (int side : {-1, 1}) {
		const int x = 48 + (along_y ? -14 : 14) * side + 1;
		const int y = 24 + 7 * side - 7;
		for (int dx = -8; dx <= 8; ++dx) {
			/* The straight sprite rises or falls by one row every two columns. */
			const int dy = ((along_y ? dx : -dx) + 1) >> 1;
			auto pixel = [&](int row) {
				const size_t index = static_cast<size_t>(y + dy + row) * 96 * scale + (x + dx);
				return frame[index * scale];
			};
			if (dx % 8 == 0) {
				for (int row = 0; row < 6; ++row) {
					const auto shade = GetColourGradient(_company_colours[_current_company], static_cast<Shade>(row + 1));
					Require(pixel(row) == shade.p, "Fence post shifted at curve joint");
				}
			} else {
				/* The OpenGFX sprite shades each wire differently. */
				const auto top = pixel(0), middle = pixel(2), bottom = pixel(4);
				Require(top == 4 || (top >= 16 && top <= 18), "Top fence wire shifted at curve joint");
				Require(middle == 18 || middle == 19, "Middle fence wire shifted at curve joint");
				Require(bottom == 8 || bottom == 20 || bottom == 21, "Bottom fence wire shifted at curve joint");
			}
		}
	}
}

/** The front fence comes closest to the steel in the middle of the turn. */
static void CheckFenceClearance(const AlignmentPoint &p)
{
	const auto centre = RemapCoords(p.X(), p.Y(), p.Z());
	AutoRestoreBackup display(_display_opt);
	const auto fenced = CurveFrame(centre, ZoomLevel::Normal);
	_display_opt.Reset(DisplayOption::FullDetail);
	const auto plain = CurveFrame(centre, ZoomLevel::Normal);
	Require(plain != fenced, "Missing fences on curve");
	for (size_t i = 0; i < plain.size(); ++i) {
		if (plain[i] >= 4 && plain[i] <= 7) Require(fenced[i] == plain[i], "Fence covers a running rail");
	}
}

static void CheckCurveJoin(const SurfaceLine &line, bool start, ZoomLevel zoom)
{
	const auto &p = start ? line.path.front() : line.path.back();
	const auto &step = start ? line.steps.front() : line.steps.back();
	const auto centre = RemapCoords(p.X(), p.Y(), p.Z());
	AutoRestoreBackup show(_settings_client.gui.show_track_reservation, true);
	const auto normal = CurveFrame(centre, zoom);
	const int scale = UnScaleByZoom(ZOOM_BASE, zoom);
	/* Both steel heads cover two rows. Compare the eight columns on
	 * either side of the joint with the straight sprite's 2:1 slope. */
	for (int x = -8; x < 8; ++x) {
		const int y = (start ? 1 : -1) * (x >> 1);
		const int lower = start ? 1 + (x & 1) : 2 - (x & 1);
		for (int row : {-4, -3, lower, lower + 1}) {
			const size_t index = static_cast<size_t>(24 + y + row) * 96 * scale + (48 + x);
			const auto colour = normal[index * scale];
			Require(colour >= 3 && colour <= 7, "Gap or shift at a rail joint");
		}
	}
	Require(TryReserveTrack(step.tile, step.track), "Reserve curve approach");
	Require(CurveFrame(centre, zoom) != normal, "Reservation invisible on curve");
	_settings_client.gui.show_track_reservation = false;
	Require(CurveFrame(centre, zoom) == normal, "Reservation visible with setting off");
	UnreserveTrack(step.tile, step.track);
	_settings_client.gui.show_track_reservation = true;
	Require(CurveFrame(centre, zoom) == normal, "Released curve still dark");
}

/** Follow the centre of the actual sprite, including changes of view. */
struct CarFrame {
	Point position{};
	Point centre{};
	bool on_curve = false;

	void Check(const Train &car, bool vertical, bool returning)
	{
		const auto &r = car.coord;
		const Point next{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
		if (this->on_curve && (car.x_pos != this->position.x || car.y_pos != this->position.y)) {
			const int dx = next.x - this->centre.x, dy = next.y - this->centre.y;
			const int advance = vertical ? dy : -dx;
			Require((returning ? -advance : advance) > 0, "Coach stalled or moved backwards");
			constexpr int scale = ZOOM_BASE;
			Require(std::abs(dx) <= 4 * scale && std::abs(dy) <= 2 * scale, "Coach jumped sideways");
		}
		this->position = {car.x_pos, car.y_pos};
		this->centre = next;
		this->on_curve = true;
	}
};

static void ElectricStart()
{
	const auto day = TimerGameCalendar::ConvertYMDToDate(TimerGameCalendar::Year{1985}, 0, 1);
	TimerGameCalendar::SetDate(day, 0);
	TimerGameEconomy::SetDate(TimerGameEconomy::Date{day.base()}, 0);
	StartupEngines();
}

/** Check the actual contact wire between each pair of supports. */
static void CheckWireSpans(const SurfaceLine &line)
{
	const auto &posts = line.supports;
	Require(posts.size() >= 2 && posts.front() == 0 && posts.back() == line.path.size() - 1, "Missing end mast");
	constexpr int unit = AlignmentPoint::UNIT;
	auto contact = [](const AlignmentPoint &p) {
		return Point{RoundDivSU(2 * (p.y - p.x), unit), RoundDivSU(p.x + p.y, unit) - p.Z() - 14};
	};
	for (size_t j = 1; j < posts.size(); ++j) {
		const size_t first = posts[j - 1], last = posts[j];
		Require(last > first && last - first <= 2 * TILE_SIZE, "Invalid wire span");
		const auto &a = line.path[first], &b = line.path[last];
		for (size_t k = first + 1; k < last; ++k) {
			const double t = static_cast<double>(k - first) / (last - first);
			const double dx = line.path[k].x - std::lerp(a.x, b.x, t);
			const double dy = line.path[k].y - std::lerp(a.y, b.y, t);
			Require(std::hypot(dx, dy) <= unit + 1, "Wire cuts across the bend");
		}
		const Point p = contact(a), q = contact(b);
		const int dx = q.x - p.x, dy = q.y - p.y;
		const int length = std::max(std::abs(dx), std::abs(dy));
		constexpr int scale = ZOOM_BASE;
		const auto frame = CurveFrame({(p.x + dx / 2) * scale, (p.y + dy / 2) * scale}, ZoomLevel::Normal);
		for (int k = 3; k < length - 2; ++k) {
			const int x = 48 - dx / 2 + RoundDivSU(dx * k, length);
			const int y = 24 - dy / 2 + RoundDivSU(dy * k, length);
			const auto colour = frame.at(static_cast<size_t>(y) * 96 + x);
			Require(colour >= 6 && colour <= 11, "Gap or bend in a wire span");
		}
	}
}

/** Convert the same layout in both directions and check the company counters after a radius change. */
static void CheckElectrification(const std::string &input)
{
	LoadGame(input);
	ElectricStart();
	auto *company = Company::Get(_current_company);
	company->money = 1000000;
	const auto original = company->infrastructure.rail;
	RailLayout turn{TileXY(24, 18), 0, 2};
	turn.legs = {{Shape::Arc90, 5, 3}};
	Build(turn, 0);
	auto curve = []() -> const SurfaceLine & { return *GetSurfaceLine(_rail_projects.at(1).installed.front()); };
	auto convert = [](RailType type) {
		Require(Command<Commands::ConvertRail>::Post(TileXY(25, 28), TileXY(14, 17), type, false), "Convert curve");
	};
	InitTextEffects();
	const auto &p = curve().path[curve().path.size() / 2];
	const Point centre = RemapCoords(p.X(), p.Y(), p.Z());
	const auto plain = CurveFrame(centre, ZoomLevel::Min);
	convert(RAILTYPE_ELECTRIC);
	InitTextEffects();
	const auto wired = CurveFrame(centre, ZoomLevel::Min);
	Require(wired != plain, "Missing overhead line");
	const auto middle = curve().steps[curve().steps.size() / 2].tile;
	Require(Command<Commands::ConvertRail>::Post(middle, middle, RAILTYPE_RAIL, false), "Remove one section of wire");
	InitTextEffects();
	Require(GetRailType(middle) == RAILTYPE_RAIL && CurveFrame(centre, ZoomLevel::Min) != wired, "Power boundary ignored");
	Require(Command<Commands::ConvertRail>::Post(middle, middle, RAILTYPE_ELECTRIC, false), "Restore one section of wire");
	InitTextEffects();
	Require(CurveFrame(centre, ZoomLevel::Min) == wired, "Mast spacing changed after reconnection");
	{
		AutoRestoreBackup transparency(_transparency_opt);
		AutoRestoreBackup invisibility(_invisibility_opt);
		_transparency_opt.Set(TransparencyOption::Catenary);
		const auto transparent = CurveFrame(centre, ZoomLevel::Min);
		Require(transparent != wired && transparent != plain, "Wire transparency ignored");
		_invisibility_opt.Set(TransparencyOption::Catenary);
		Require(CurveFrame(centre, ZoomLevel::Min) == plain, "Hidden wire visible on curve");
	}
	for (int radius : {3, 6, 9}) {
		if (radius != 3) {
			turn.legs[0].radius = radius;
			Build(turn, 1);
			InitTextEffects();
		}
		for (const auto &step : curve().steps) Require(GetRailType(step.tile) == RAILTYPE_ELECTRIC, "Unwired track after edit");
		Require(company->infrastructure.rail[RAILTYPE_ELECTRIC] == original[RAILTYPE_ELECTRIC] + curve().steps.size(), "Electric track count");
		CheckWireSpans(curve());
	}
	convert(RAILTYPE_RAIL);
	Require(company->infrastructure.rail[RAILTYPE_ELECTRIC] == original[RAILTYPE_ELECTRIC], "Stale electric infrastructure");
	Require(company->infrastructure.rail[RAILTYPE_RAIL] == original[RAILTYPE_RAIL] + curve().steps.size(), "Conventional track count");
}

/**
 * Run a locomotive and two coaches between stations with only one route.
 * @param input Initial map with a clear site for the test line.
 * @param output Save made while the train occupies the curve.
 * @param split Use two consecutive 45-degree arcs for the turn.
 * @param electric Electrify the route and run an SH '30' on it.
 */
static void CheckCurveService(const std::string &input, const std::string &output, bool split, bool electric = false)
{
	LoadGame(input);
	if (electric) ElectricStart();
	Company::Get(_current_company)->money = 1000000;
	auto site = [split](uint x, uint y) { return TileXY(x, split ? 36 - y : y); };
	RailLayout turn{site(24, 22), 0, split ? 6U : 2U};
	if (split)
		turn.legs = {{Shape::Arc45, 5, 5, true}, {Shape::Arc45, 5, 5, true}};
	else
		turn.legs = {{Shape::Arc90, 5, 5}};
	const auto crossing = site(24, 23);
	auto rail = [](TileIndex tile, Track track) {
		Require(Command<Commands::BuildRail>::Post(tile, RAILTYPE_RAIL, track, false), "Build conventional track");
	};
	rail(crossing, Track::Left);
	Require(!PlanRailDesign(turn, _current_company).valid, "Curve over conventional track");
	Require(Command<Commands::RemoveRail>::Post(crossing, Track::Left), "Clear test tile");
	Build(turn, 0);
	auto check = [&] {
		Require(IsSurfaceRail(crossing) && IsPlainRailTile(crossing) && GetTrackBits(crossing) == Track::Y, "Missing surface connection");
		const auto balance = Company::Get(_current_company)->money;
		for (Track track : TRACK_BIT_ALL) {
			Require(!Command<Commands::BuildRail>::Post(crossing, RAILTYPE_RAIL, track, false), "Conventional rail over curve");
		}
		Require(!Command<Commands::BuildRailLong>::Post(site(26, 23), site(22, 23), RAILTYPE_RAIL, Track::X, false, true), "Drag crossed curve");
		Require(!Command<Commands::BuildRailLong>::Post(site(26, 25), site(22, 21), RAILTYPE_RAIL, split ? Track::Upper : Track::Left, false, true), "45 degree drag crossed curve");
		Require(!Command<Commands::RemoveRail>::Post(crossing, Track::Y), "Removed a single curve tile");
		Require(Company::Get(_current_company)->money == balance && GetTrackBits(crossing) == Track::Y, "Failed rail command changed the game");
	};
	check();
	const auto depot = site(6, 27);
	const auto a = site(10, 27);
	const auto b = site(24, split ? 16 : 13);
	Require(Command<Commands::BuildRailDepot>::Post(depot, RAILTYPE_RAIL, DiagDirection::SW), "Build depot");
	Require(Command<Commands::BuildRailStation>::Post(a, RAILTYPE_RAIL, Axis::X, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Build station A");
	Require(Command<Commands::BuildRailStation>::Post(b, RAILTYPE_RAIL, Axis::Y, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Build station B");
	for (uint y = 17; y < 22; ++y) rail(site(24, y), Track::Y);
	for (uint x = 7; x < 19; ++x) {
		if (x < 10 || x > 13) rail(site(x, 27), Track::X);
	}
	/* Check the rail joints before the overhead line obscures the rail pixels. */
	InitTextEffects();
	for (auto zoom : {ZoomLevel::Normal, ZoomLevel::Min}) {
		for (bool start : {false, true}) CheckCurveJoin(*GetSurfaceLine(_rail_projects.at(1).installed.front()), start, zoom);
	}
	if (electric) Require(Command<Commands::ConvertRail>::Post(site(26, 28), site(5, 12), RAILTYPE_ELECTRIC, false), "Electrify service");
	for (uint16_t engine : {27, 27, electric ? 23 : 8}) {
		Require(Command<Commands::BuildVehicle>::Post(depot, EngineID(engine), true, INVALID_CARGO, ClientID::Invalid), "Buy rolling stock");
	}
	const Train *train = Train::Get(VehicleID(2));
	for (auto station : {a, b}) {
		Order order;
		order.MakeGoToStation(GetStationIndex(station));
		Require(Command<Commands::InsertOrder>::Post(depot, train->index, train->GetNumOrders(), order), "Insert order");
	}
	Require(Command<Commands::StartStopVehicle>::Post(depot, train->index, true), "Start train");
	ScrollMainWindowToTile(site(22, 25), true);
	bool saved = false;
	uint stops = 0;
	uint cars = 0;
	std::array<CarFrame, 3> frames{};
	for (int tick = 0; tick < 5000 && stops < 3; ++tick) {
		StateGameLoop();
		if (train->current_order.IsType(OT_LOADING) && train->last_station_visited == GetStationIndex(stops == 1 ? b : a)) {
			Require(stops == 0 || cars == 7, "Some cars missed the curve");
			fmt::print("Surface stop {} at tick {}\n", ++stops, tick);
			if (stops == 2 && !electric) {
				const auto &path = GetSurfaceLine(_rail_projects.at(1).installed.front())->path;
				CheckFenceClearance(path[path.size() / 2]);
				for (auto zoom : {ZoomLevel::Normal, ZoomLevel::In2x, ZoomLevel::Min}) {
					CheckFenceJoin(path.front(), true, zoom);
					CheckFenceJoin(path.back(), false, zoom);
				}
			}
			cars = 0;
		}
		uint i = 0;
		for (auto *part = train; part; part = part->Next(), ++i) {
			Require(i < frames.size(), "Unexpected vehicle on service");
			if (!IsSurfaceRail(part->tile)) {
				frames[i].on_curve = false;
				continue;
			}
			/* Render the visible cars even when the locomotive has left the curve. */
			if (i == 0 || !IsSurfaceRail(train->tile)) CurveFrame(RemapCoords(part->x_pos, part->y_pos, part->z_pos), ZoomLevel::Normal);
			frames[i].Check(*part, split, stops == 2);
			Require(SurfaceTrainPoint(*part) != nullptr && !part->vehstatus.Test(VehState::Hidden), "Missing surface car");
			cars |= 1U << i;
		}
		/* Reload during the first crossing so the return trip also checks the restored route. */
		if (!saved && cars == 7 && TileX(train->tile) >= 23) {
			auto upgrade = turn;
			upgrade.legs.back().radius = 6;
			Require(!PlanRailDesign(upgrade, _current_company, &_rail_projects.at(1)).valid, "Replace occupied curve");
			SaveCopy(output);
			LoadGame(output);
			train = Train::Get(VehicleID(2));
			check();
			if (electric) Require(GetRailType(train->tile) == RAILTYPE_ELECTRIC && SurfaceTrainPoint(*train) != nullptr, "Lost electric curve after reload");
			saved = true;
		}
	}
	Require(saved && stops == 3, "Train did not return over the curve");
}

static void CheckSurfaceEditing(const std::string &input, const std::string &output)
{
	LoadGame(input);
	Company::Get(_current_company)->money = 1000000;
	RailLayout turn{TileXY(16, 16), 0, 0};
	for (uint heading : {0, 2, 4, 6}) {
		for (bool left : {false, true}) {
			for (Shape shape : {Shape::Arc45, Shape::Arc90}) {
				turn.heading = heading;
				turn.legs = {{shape, 5, 5, left}};
				auto plan = PlanRailDesign(turn, _current_company);
				Require(plan.valid && !plan.surface.tracks.empty(), "Missing flat curve");
				const auto &line = plan.surface.lines.front();
				Require(line.steps.front().track == (heading % 4 == 0 ? Track::X : Track::Y), "Wrong entry direction");
				Require(IsDiagonalTrack(line.steps.back().track) == (shape == Shape::Arc90), "Wrong exit direction");
			}
		}
	}
	turn.heading = 0;
	turn.tracks = 2;
	turn.legs = {{Shape::Line, 3}, {Shape::Arc90, 5, 5}, {Shape::Line, 3}};
	const auto original = Company::Get(_current_company)->infrastructure.rail[RAILTYPE_RAIL];
	Build(turn, 0);
	const auto old_end = _alignments.Get(_rail_projects.at(1).installed[2])->Active().back().Tile();
	Require(IsSurfaceRail(old_end), "Missing parallel route");
	turn.legs[1].radius = 7;
	Build(turn, 1);
	Require(!IsSurfaceRail(old_end) && IsTileType(old_end, TileType::Clear), "Upgrade left obsolete rails");
	auto plan = PlanRailDesign(turn, _current_company, &_rail_projects.at(1));
	Require(plan.valid && plan.cost == 0, "Cannot reopen surface route");
	uint count = 0;
	for (const auto &[tile, bits] : plan.surface.tracks) {
		count += bits.Count();
		Require(IsSurfaceRail(tile) && GetTrackBits(tile) == bits, "Wrong parallel route");
	}
	Require(Company::Get(_current_company)->infrastructure.rail[RAILTYPE_RAIL] == original + count, "Rail maintenance count");
	SaveCopy(output);
	LoadGame(output);
	Require(IsSurfaceRail(turn.anchor) && Company::Get(_current_company)->infrastructure.rail[RAILTYPE_RAIL] == original + count, "Lost parallel route on reload");
	/* Recreate the map representation used before PT-012. The old save
	 * has the geometry but no track bits on the ground. */
	for (const auto &[tile, bits] : plan.surface.tracks) MakeClear(tile, ClearGround::Grass, 3);
	SaveCopy(output + ".legacy.sav");
	LoadGame(output + ".legacy.sav");
	for (const auto &[tile, bits] : plan.surface.tracks) {
		Require(IsSurfaceRail(tile) && GetTrackBits(tile) == bits, "Legacy curve did not connect");
	}
	Require(Send(turn, Action::DesignDelete, 1), "Discard project record");
	SaveCopy(output + ".detached.sav");
	LoadGame(output + ".detached.sav");
	Require(IsSurfaceRail(turn.anchor) && _rail_projects.empty(), "Lost detached curve");
	/* A mouse drag can build up to the obstacle. Only the two clear
	 * tiles before the curve are chargeable. */
	const auto price = Command<Commands::BuildRailLong>::Do({}, TileXY(17, 15), TileXY(17, 14), RAILTYPE_RAIL, Track::Y, false, false);
	const auto funds = Company::Get(_current_company)->money;
	Require(price.Succeeded() && Command<Commands::BuildRailLong>::Post(TileXY(17, 19), TileXY(17, 14), RAILTYPE_RAIL, Track::Y, false, false), "Drag up to a curve");
	Require(Company::Get(_current_company)->money == funds - price.GetCost() && IsTileType(TileXY(17, 18), TileType::Clear), "Drag charged for blocked track");
	RailLayout deep{TileXY(14, 8), -Z16_LEVEL, 0};
	deep.legs = {{Shape::Line, 4}};
	Build(deep, 0);
	Require(Command<Commands::BuildRail>::Post(deep.anchor, RAILTYPE_RAIL, Track::Y, false), "Vertical clearance lost");
}

void CreateSurfaceRailExample(const std::string &input, const std::string &output)
{
	CheckSurfaceEditing(input, output + ".parallel.sav");
	CheckCurveService(input, output, false);
	CheckCurveService(input, output + ".split.sav", true);
	CheckElectrification(input);
	CheckCurveService(input, output + ".electric.sav", false, true);
}

static RailLayout CheckProfile()
{
	RailLayout d{TileXY(12, 15), -64, 0, 2};
	d.legs = {{Shape::Line, 11}, {Shape::Line, 10}, {Shape::Arc90, 5, 7}, {Shape::Line, 10}};
	auto base = PlanRailDesign(d, _current_company);
	Require(base.valid && base.ids.size() == 8, "Base plan");
	auto changed = d;
	Require(changed.SetHeight(0, 0, 24) && changed.SetHeight(0, 2, -16), "Separation");
	changed.legs[1].heights.fill(8);
	changed.legs[2].heights.fill(8);
	changed.legs[3].heights.fill(32);
	DesignHistory history{d};
	Require(history.Edit(changed), "Edit");
	auto after = PlanRailDesign(history.layout, _current_company);
	Require(after.valid && after.total != base.total, "Reprice after grade change");
	Require(after.lanes[0][11].z == -40 && after.lanes[1][11].z == -80, "Independent track heights");
	Require(after.lanes[0].back().distance > after.lanes[1].back().distance, "Concentric distance");
	for (uint i = 0; i < 2; ++i) {
		bool turn = false;
		for (const auto &sample : after.lanes[i]) {
			const auto *piece = after.geometry.Get(after.ids[i * 4 + sample.leg]);
			Require(piece && piece->heights.contains(sample.tile), "Profile disagrees with plan");
			Require(sample.cost > 0 && sample.speed > 0 && sample.capacity > 0, "Missing chart");
			turn |= sample.curvature > 0;
		}
		Require(turn && after.lanes[i][1].slope != 0, "Missing curve or grade");
	}
	Require(history.Step(false) && PlanRailDesign(history.layout, _current_company).cost == base.cost, "Undo quote");
	Require(history.Step(true) && history.layout == changed, "Redo layout");
	auto edited = d;
	Require(edited.Split(0) && edited.Merge(0) && edited == d, "Control point insertion");
	edited.legs[0].locked = true;
	Require(!edited.SetHeight(0, 1, 7) && !edited.Split(0) && !edited.Smooth(0, 1), "Locked point");
	edited.legs[0].locked = false;
	Require(edited.Modernise() && edited.legs[2].radius == 8, "Curve upgrade");
	Require(edited.SetHeight(0, 0, 400) && !PlanRailDesign(edited, _current_company).valid, "Excessive gradient");
	Require(RailLayout::Decode(changed.Encode()) == changed && !RailLayout::Decode("1,2,3"), "Layout encoding");
	fmt::print("T20 pieces={} level={} split={} samples={}\n", after.ids.size(), base.cost.base(), after.cost.base(), after.lanes[0].size());
	return changed;
}

static void CheckConversions()
{
	bool height_ok = true, side_ok = true;
	for (uint ground : {0, 3}) {
		for (uint x = 10; x <= 40; ++x)
			for (uint y = 10; y <= 40; ++y) SetTileHeight(TileXY(x, y), ground);
		for (int level : {0, -1, 3}) {
			if (level == 3 && ground == 3) continue;
			for (bool along_x : {true, false}) {
				for (uint width : {1, 2, 4, 8}) {
					CorridorSpec spec{TileXY(10, 12), along_x ? TileXY(30, 12) : TileXY(10, 32)};
					spec.in = spec.out = width;
					spec.level = level;
					spec.signals = false;
					Corridor c{spec, _current_company, _corridors.next};
					TileIndex error;
					Require(PlanCorridor(c, error).Succeeded(), "Conversion source");
					auto copy = RailLayout::FromCorridor(c);
					const int z = (level == 0 ? static_cast<int>(ground) : level) * Z16_LEVEL;
					if (copy.z != z) height_ok = false;
					for (bool backward : {false, true}) {
						Investment source{0, _current_company};
						source.width = width;
						source.points = {spec.first, spec.last};
						if (backward) std::ranges::reverse(source.points);
						source.stages.push_back({spec});
						auto layout = RailLayout::FromInvestment(source);
						Require(layout.has_value(), "Import straight stages");
						if (layout->z != z) height_ok = false;
						if (!backward) Require(copy == *layout, "Inconsistent importers");
						auto reflected = *layout;
						for (bool x : {false, true}) {
							reflected.Reflect(x);
							reflected.Reflect(x);
							Require(reflected == *layout, "Reflection changed geometry");
						}
						auto plan = PlanRailDesign(*layout, _current_company);
						Require(plan.lanes.size() == width, "Preview width");
						for (uint lane = 0; lane < width; ++lane) {
							for (const auto &sample : plan.lanes[lane]) {
								if (sample.tile != spec.At(backward ? 20 - sample.distance / TILE_SIZE : sample.distance / TILE_SIZE, lane)) side_ok = false;
							}
						}
						if (layout->z != z || !side_ok) continue;
						Require(Send(*layout, Action::DesignQuote), "Requote");
						const auto &p = _investments.rbegin()->second;
						Require(p.points == source.points && p.stages[0].spec.level == level && p.Cost(false) == c.Cost() && RailLayout::FromInvestment(p) == layout, "Lost mode, cost or lane");
						Require(Command<Commands::ManageInvestment>::Post(spec.first, p.id, p.revision, to_underlying(Action::Delete), 0, ""), "Remove quote");
					}
				}
			}
		}
	}
	fmt::print(stderr, "CR-002 height={} CR-003 side={}\n", height_ok, side_ok);
	Require(height_ok && side_ok, "Conversion changed geometry");
	RailLayout unsupported{TileXY(10, 12), 0, 2, 2};
	unsupported.legs = {{Shape::Line, 20}};
	Require(!Send(unsupported, Action::DesignQuote), "Absolute zero under ground");
	unsupported.z = 47;
	Require(!Send(unsupported, Action::DesignQuote), "Fractional height");
	unsupported.z = 48;
	unsupported.legs.front().heights[0] = 1;
	Require(!Send(unsupported, Action::DesignQuote) && _investments.empty(), "Flattened profile");
	CorridorSpec irregular{TileXY(10, 12), TileXY(10, 32)};
	irregular.in = irregular.out = 4;
	irregular.gap = 2;
	Require(!RailLayout::FromCorridor({irregular, _current_company}).Valid(), "Lost group spacing");
	irregular.gap = 0;
	irregular.loop = true;
	Require(!RailLayout::FromCorridor({irregular, _current_company}).Valid(), "Flattened passing loop");
	irregular.loop = false;
	irregular.out = 2;
	Require(!RailLayout::FromCorridor({irregular, _current_company}).Valid(), "Flattened fan");
}

static void CheckIntegration()
{
	RailLayout flat{TileXY(10, 12), 0, 0, 2};
	flat.legs = {{Shape::Line, 11}, {Shape::Line, 9}};
	Require(Send(flat, Action::DesignQuote), "Stage in project manager");
	auto &p = _investments.begin()->second;
	Require(p.stages.size() == 2 && p.width == 2 && p.Cost(false) > 0 && RailLayout::FromInvestment(p) == flat, "Round trip through project manager");
	Require(Command<Commands::ManageInvestment>::Post(flat.anchor, p.id, p.revision, to_underlying(Action::Reserve), 0, ""), "Reserve source route");
	auto preview = PlanRailDesign(flat, _current_company);
	Require(!preview.valid && preview.conflict == flat.anchor && preview.ids.size() == 4 && preview.lanes[1].back().tile == TileXY(30, 13), "Blocked copy lost profile");
	Require(!Send(flat, Action::DesignBuild, 0, preview.cost.base()) && _alignments.Pieces().empty(), "Occupied space reused");
	Require(Command<Commands::ManageInvestment>::Post(flat.anchor, p.id, p.revision, to_underlying(Action::All), 0, ""), "Build surface railway");
	Require(IsPlainRailTile(TileXY(15, 13)) && IsPlainRailTile(TileXY(25, 12)), "Missing operational tracks");
	auto start = TileXY(12, 6);
	Require(Command<Commands::BuildAlignment>::Post(start, 0, 0, -32, 0, to_underlying(Shape::Left), 3, 24, 0, 0, true, false, 0), "Turnout");
	auto key = _alignments.Pieces().begin()->first;
	Require(Command<Commands::ManageInvestment>::Post(start, 0, 0, to_underlying(Action::DesignAdopt), key, ""), "Adopt turnout");
	auto design = _rail_projects.begin()->second.layout;
	Require(design.Modernise() && design.legs.front().radius == 4, "Larger turnout");
	Build(design, 1);
	Require(!_alignments.Get(key) && _alignments.Get(_rail_projects.at(1).installed.front())->spec.radius == 4, "Turnout upgrade");
}

static void CopyGeometry(const std::string &path)
{
	auto *other = DoStartupNewCompany(false, CompanyID::Invalid());
	Require(other != nullptr, "Other company");
	SetLocalCompany(other->index, true);
	auto a = TileXY(12, 9), b = TileXY(34, 9);
	CorridorSpec spec{a, b};
	Require(Command<Commands::ManageCorridor>::Post(a, b, spec.Pack(), 0, to_underlying(CorridorAction::Build), 4), "Other railway");
	const auto &c = _corridors.sections.begin()->second;
	SetLocalCompany(CompanyID(0), true);
	auto copied = RailLayout::FromCorridor(c);
	Require(c.owner != _current_company && copied.tracks == 2 && !copied.slot && !copied.legs.front().locked && copied.legs.front().length == 22, "Copied private settings");
	copied.legs[0].length = 14;
	copied.legs.push_back({Shape::Arc90, 4, 5});
	copied.legs.push_back({Shape::Line, 6});
	copied.Reflect(false);
	copied.traffic = true;
	RailLibrary library;
	Require(library.Store(path, 1, copied), "Write personal library");
}

void CheckRailDesign(const std::string &input, const std::string &output)
{
	LoadGame(input);
	if (!output.empty()) {
		const auto path = output + ".library";
		CheckConversions();
		LoadGame(input);
		CheckIntegration();
		LoadGame(input);
		CopyGeometry(path);
		LoadGame(input);
		Require(_corridors.sections.empty(), "Old map survived loading");
		auto *company = Company::Get(_current_company);
		company->money = 1000000;
		_savegame_format = "none";
		ScrollMainWindowToTile(TileXY(35, 17), true);
		auto d = CheckProfile();
		auto before = d;
		for (auto &leg : before.legs) leg.heights.fill(0);
		Require(Send(before, Action::DesignSave), "Save level draft");
		SaveCopy(output + ".before.sav");
		Require(Send(d, Action::DesignSave, 1), "Save split draft");
		_pause_mode.Set(PauseMode::Normal);
		auto quote = PlanRailDesign(d, _current_company);
		Require(!Send(d, Action::DesignBuild, 1, quote.cost.base()) && _alignments.Pieces().empty(), "Built while paused");
		_pause_mode = {};
		Build(d, 1);
		Require(!PlanRailDesign(d, _current_company).valid, "Overlap with another project");
		RailLibrary second;
		Require(second.Read(path) && second.slots.size() == 1, "Load template in new world");
		auto instance = second.slots.at(1);
		Require(instance.anchor == INVALID_TILE && instance.mirror && instance.traffic, "Template transform");
		instance.z = -128;
		for (int y : {17, 32, 47}) {
			instance.anchor = TileXY(12, y);
			Build(instance, 0);
		}
		auto detached = _rail_projects.at(4).layout;
		detached.Detach();
		Require(Send(detached, Action::DesignSave, 4), "Detach built instance");
		instance.tracks = 3;
		Require(second.Store(path, 1, instance), "Update template");
		auto selected = _rail_projects.at(2).layout;
		auto unselected = _rail_projects.at(3).layout;
		Require(second.Refresh(selected) && !second.Refresh(detached), "Update selection");
		auto old = company->money;
		auto ids = _rail_projects.at(2).installed;
		auto price = Build(selected, 2);
		Require(price > 0 && company->money == old - price && _alignments.Get(ids.front()) && _rail_projects.at(2).installed.front() == ids.front(), "Upgrade payment");
		Require(_rail_projects.at(3).layout == unselected && _rail_projects.at(4).layout == detached, "Unselected project changed");
		auto invalid = selected;
		invalid.anchor = unselected.anchor;
		Require(!Send(invalid, Action::DesignBuild, 2) && company->money == old - price, "Infeasible upgrade");
		SaveCopy(output);
	}
	Require(_rail_projects.size() == 4 && _rail_projects.at(2).layout.version == 2 && _rail_projects.at(3).layout.version == 1 && !_rail_projects.at(4).layout.slot, "Template versions");
	const auto &p = _rail_projects.at(1);
	auto plan = PlanRailDesign(p.layout, p.owner, &p);
	Require(plan.valid && plan.cost == 0 && p.installed.size() == 8, "Rebuild installed layout");
	for (uint i = 0; i < 8; i++) {
		Require(plan.retained.contains(plan.ids[i]) && plan.retained.at(plan.ids[i]) == p.installed[i], "Installed track still in preview");
		auto *a = _alignments.Get(p.installed[i]);
		auto *b = plan.geometry.Get(plan.ids[i]);
		Require(a && b && a->Active().back().z16 == b->Active().back().z16, "Changed profile");
	}
	auto revised = p.layout;
	++revised.legs.back().length;
	auto update = PlanRailDesign(revised, p.owner, &p);
	Require(update.valid && update.retained.size() == 6, "Preview of edited double track");
	for (size_t i = 0; i < update.ids.size(); ++i) {
		const bool changed = (i + 1) % revised.legs.size() == 0;
		Require(update.retained.contains(update.ids[i]) != changed, "Wrong section highlighted for upgrade");
	}
	fmt::print("T21 projects={} pieces={} total={} balance={}\n", _rail_projects.size(), _alignments.Pieces().size(), p.paid.base(), Company::Get(_current_company)->money.base());
}
