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
#include "rail.h"
#include "rail_cmd.h"
#include "surface_rail_gui.h"
#include "rail_map.h"
#include "saveload/saveload_func.h"
#include "viewport_func.h"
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

/** Reproduce the playtest view with a conventional railway at each end of a curve. */
void CreateSurfaceRailExample(const std::string &input, const std::string &output)
{
	LoadGame(input);
	Company::Get(_current_company)->money = 1000000;
	auto rail = [](TileIndex tile, Track track) {
		Require(Command<Commands::BuildRail>::Post(tile, RAILTYPE_RAIL, track, false), "Build conventional approach");
		SetRailGroundType(tile, track == Track::X ? RailGroundType::FenceSENW : RailGroundType::FenceNESW);
	};
	RailLayout turn{TileXY(24, 22), 0, 2};
	turn.legs = {{Shape::Arc90, 5, 5}};
	Build(turn, 0);
	for (uint y = 16; y <= 25; ++y) rail(TileXY(24, y), Track::Y);
	for (uint x = 14; x <= 19; ++x) rail(TileXY(x, 27), Track::X);
	auto check = [] {
		Require(SurfaceRailCrossesFence(TileXY(24, 23), RailFenceOffset::FlatYNE), "Fence across curve");
		Require(SurfaceRailCrossesFence(TileXY(24, 25), RailFenceOffset::FlatYNE), "Fence across the edge of a bend");
		Require(!SurfaceRailCrossesFence(TileXY(24, 23), RailFenceOffset::FlatYSW), "Outer fence lost");
		Require(!SurfaceRailCrossesFence(TileXY(19, 27), RailFenceOffset::FlatXNW), "Tangent fence lost");
		Require(GetTrackBits(TileXY(24, 23)) == TrackBits{Track::Y} && GetRailGroundType(TileXY(24, 23)) == RailGroundType::FenceNESW, "Rendering changed conventional track");
	};
	check();
	ScrollMainWindowToTile(TileXY(22, 25), true);
	SaveCopy(output);
	LoadGame(output);
	check();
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
