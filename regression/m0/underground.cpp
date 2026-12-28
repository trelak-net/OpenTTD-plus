/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground.cpp Headless construction and persistence tests for M1.1. */

#include "stdafx.h"
#include "probe.h"
#include "command_func.h"
#include "company_base.h"
#include "openttd.h"
#include "saveload/saveload_func.h"
#include "town.h"
#include "town_cmd.h"
#include "underground.h"
#include "viewport_func.h"
#include "window_func.h"

#include "safeguards.h"

extern Company *DoStartupNewCompany(bool is_ai, CompanyID company);

using Build = Command<Commands::BuildUndergroundRail>;
using Remove = Command<Commands::RemoveUndergroundRail>;

/** Capture all twelve bytes of each surface tile, including the town roads and houses. */
static auto Surface()
{
	std::vector<std::array<uint16_t, 10>> tiles;
	for (Tile t : Map::Iterate()) {
		tiles.push_back({t.type(), t.height(), t.m1(), t.m2(), t.m3(), t.m4(), t.m5(), t.m6(), t.m7(), t.m8()});
	}
	return tiles;
}

static void CheckTown()
{
	Require(IsTileType(TileXY(32, 33), TileType::Road), "Missing street above the crossing");
	bool house = false;
	for (uint x = 20; x <= 44; ++x) {
		Require(GetTileZ(TileXY(x, 33)) == 0, "Street is above sea level");
		house |= IsTileType(TileXY(x, 33), TileType::House);
	}
	Require(house, "Missing house above A");
}

static void CheckSections()
{
	CheckTown();
	auto ids = _underground_rail.At(TileXY(32, 33));
	Require(ids.size() == 2 && ids[0] == 1 && ids[1] == 2, "Wrong tile index");
	const auto &a = *_underground_rail.Get(1);
	const auto &b = *_underground_rail.Get(2);
	Require(a == UndergroundSection{1, TileXY(20, 33), TileXY(44, 33), -16, _local_company}, "Wrong section A");
	Require(b == UndergroundSection{2, TileXY(32, 21), TileXY(32, 45), -32, _local_company}, "Wrong section B");
	Require(!a.ConnectsTo(b), "Different levels connect");
}

void BuildUnderground(const std::string &before, const std::string &after, const std::string &extended)
{
	FlatWorld(6);
	/* Keep the original rim so the sea cannot flood the test town. */
	for (uint y = 5; y < 59; ++y) {
		for (uint x = 5; x < 59; ++x) SetTileHeight(TileXY(x, y), 0);
	}
	Require(Command<Commands::FoundTown>::Post(TileXY(32, 32), TownSize::Medium, false, TownLayout::Grid3x3, false, 42, "M1"), "Found town");
	_game_mode = GameMode::Normal;
	Company *company = DoStartupNewCompany(false, CompanyID::Invalid());
	Require(company != nullptr, "Create company");
	SetLocalCompany(company->index, true);
	CheckTown();
	DoZoomInOutWindow(ZOOM_OUT, GetMainWindow());
	ScrollMainWindowToTile(TileXY(32, 33), true);
	_savegame_format = "none";
	SaveCopy(before);

	const Town *town = Town::Get(TownID(0));
	const auto rating = town->ratings[_local_company];
	const auto rated = town->have_ratings;
	const auto surface = Surface();
	auto balance = company->money;
	auto build = [&](TileIndex start, TileIndex end, int32_t z, UndergroundMode mode) {
		const auto id = _underground_rail.NextID();
		const auto estimate = Build::Do({}, start, end, z, mode);
		Require(estimate.Succeeded() && estimate.GetCost() > 0, "Estimate failed");
		Require(company->money == balance && _underground_rail.NextID() == id && _underground_rail.Get(id) == nullptr, "Estimate changed the game");
		Require(Build::Post(start, end, z, mode), "Build track");
		balance -= estimate.GetCost();
		Require(company->money == balance && _underground_rail.Get(id) != nullptr, "Wrong construction cost or ID");
	};
	build(TileXY(44, 33), TileXY(20, 33), -16, UndergroundMode::Build);
	build(TileXY(32, 21), TileXY(32, 45), -32, UndergroundMode::Build);
	CheckSections();
	const auto sections = _underground_rail.Sections();
	company->money = 0;
	Require(!Build::Post(TileXY(44, 33), TileXY(48, 33), -16, UndergroundMode::Join), "Built without funds");
	Require(company->money == 0, "Failed construction changed funds");
	company->money = balance;
	Require(!Build::Post(TileXY(45, 33), TileXY(49, 33), -15, UndergroundMode::Build), "Insufficient surface clearance");
	Require(!Build::Post(TileXY(45, 33), TileXY(49, 33), -1025, UndergroundMode::Build), "Built below minimum height");
	Require(!Build::Post(TileXY(45, 33), TileXY(49, 34), -16, UndergroundMode::Build), "Diagonal accepted");
	Require(!Build::Post(TileXY(20, 33), TileXY(44, 33), -16, UndergroundMode::Build), "Duplicate accepted");
	Require(!Build::Post(TileXY(42, 33), TileXY(48, 33), -16, UndergroundMode::Join), "Overlap accepted");
	Require(!Build::Post(TileXY(29, 30), TileXY(29, 36), -31, UndergroundMode::Cross), "Insufficient clearance accepted");
	Require(!Build::Post(TileXY(29, 30), TileXY(29, 36), -16, UndergroundMode::Build), "Implicit crossing accepted");
	Require(!Build::Post(TileXY(44, 33), TileXY(48, 33), -16, UndergroundMode::Build), "Implicit connection accepted");
	Require(!Build::Post(TileXY(45, 33), TileXY(48, 33), -16, UndergroundMode::Join), "Disconnected extension accepted");
	Require(!Remove::Post(TileXY(32, 21), 1), "Wrong section removed");
	Require(company->money == balance && _underground_rail.NextID() == 3 && _underground_rail.Sections() == sections, "Conflict changed state");
	Require(Surface() == surface && town->ratings[_local_company] == rating && town->have_ratings == rated, "Surface or town rating changed");
	SaveCopy(after);

	build(TileXY(44, 33), TileXY(48, 33), -16, UndergroundMode::Join);
	build(TileXY(29, 30), TileXY(29, 36), -16, UndergroundMode::Cross);
	build(TileXY(29, 30), TileXY(29, 36), -33, UndergroundMode::Build);
	Require(_underground_rail.Get(1)->ConnectsTo(*_underground_rail.Get(3)), "Missing connection");
	Require(!_underground_rail.Get(1)->ConnectsTo(*_underground_rail.Get(4)), "Crossing connects");
	Require(_underground_rail.Get(5)->z16 == -33, "Lost fractional height");
	Require(Surface() == surface, "Additional construction changed surface");

	if (!extended.empty()) {
		/* Leave a gap between IDs and another gap after the last live section. */
		build(TileXY(23, 30), TileXY(23, 36), -1024, UndergroundMode::Build);
		Require(Remove::Post(TileXY(32, 21), 2) && Remove::Post(TileXY(23, 30), 6), "Prepare gaps");
		const auto expected = _underground_rail.Sections();
		SaveCopy(extended);
		LoadGame(extended);
		Require(_underground_rail.Sections() == expected && _underground_rail.NextID() == 7, "Reload changed sections or reused an ID");
		Require(_underground_rail.At(TileXY(29, 33)).size() == 3, "Missing crossing or fractional level");
		company = Company::Get(_local_company);
	}

	const auto next_id = _underground_rail.NextID();
	Company *other = DoStartupNewCompany(false, CompanyID::Invalid());
	Require(other != nullptr, "Create second company");
	SetLocalCompany(other->index, false);
	const auto funds = other->money;
	Require(!Remove::Post(TileXY(20, 33), 1), "Removed another company's rail");
	Require(!Build::Post(TileXY(18, 33), TileXY(20, 33), -16, UndergroundMode::Join), "Extended another company's rail");
	Require(other->money == funds && _underground_rail.Get(1) != nullptr && _underground_rail.NextID() == next_id, "Rejected command changed state");
	_underground_rail.ChangeOwner(company->index, other->index);
	Require(_underground_rail.Get(1)->owner == other->index, "Merger lost rail");
	_underground_rail.ChangeOwner(other->index, INVALID_OWNER);
	Require(_underground_rail.Sections().empty() && _underground_rail.At(TileXY(32, 33)).empty(), "Company removal left rail behind");
}

void CheckUnderground(const std::string &filename, const std::string &classic)
{
	for (uint32_t id : {2, 1}) {
		LoadGame(filename);
		CheckSections();
		const Town *town = Town::Get(TownID(0));
		const auto rating = town->ratings[_local_company];
		const auto surface = Surface();
		const auto keep = *_underground_rail.Get(3 - id);
		const auto first = _underground_rail.Get(id)->first;
		const auto *company = Company::Get(_local_company);
		const auto balance = company->money;
		const auto estimate = Remove::Do({}, first, id);
		Require(estimate.Succeeded() && company->money == balance && _underground_rail.Get(id) != nullptr, "Invalid removal estimate");
		Require(Remove::Post(first, id), "Remove section");
		Require(company->money == balance - estimate.GetCost() && Surface() == surface, "Removal cost or surface changed");
		Require(town->ratings[_local_company] == rating, "Removal changed town rating");
		auto ids = _underground_rail.At(TileXY(32, 33));
		Require(ids.size() == 1 && ids.front() == keep.id && *_underground_rail.Get(keep.id) == keep, "Changed other level");
		Require(_underground_rail.Get(id) == nullptr && _underground_rail.At(first).empty() && _underground_rail.NextID() == 3, "Stale tile or ID");
	}
	LoadGame(filename);
	CheckSections();
	LoadGame(classic);
	Require(_underground_rail.Sections().empty() && _underground_rail.At(TileXY(32, 33)).empty() && _underground_rail.NextID() == 1, "Classic save retained underground rail");
}
