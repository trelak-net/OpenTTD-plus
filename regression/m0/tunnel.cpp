/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file tunnel.cpp Headless compatibility check for the original rail tunnel. */

#include "stdafx.h"

#include <filesystem>

#include "probe.h"
#include "blitter/factory.hpp"
#include "command_func.h"
#include "company_base.h"
#include "core/random_func.hpp"
#include "gfx_func.h"
#include "landscape_cmd.h"
#include "openttd.h"
#include "order_cmd.h"
#include "pathfinder/follow_track.hpp"
#include "rail_cmd.h"
#include "saveload/saveload_func.h"
#include "settings_type.h"
#include "station_cmd.h"
#include "station_map.h"
#include "timer/timer_game_tick.h"
#include "town.h"
#include "town_cmd.h"
#include "train.h"
#include "tunnelbridge_cmd.h"
#include "tunnelbridge_map.h"
#include "vehicle_cmd.h"
#include "video/null_v.h"
#include "viewport_func.h"
#include "window_func.h"

#include "safeguards.h"

extern void MakeNewgameSettingsLive();
extern Company *DoStartupNewCompany(bool is_ai, CompanyID company);

void Require(bool ok, const char *message)
{
	if (!ok) throw std::runtime_error(fmt::format("Tick {}. {}", TimerGameTick::counter, message));
}

static TileIndex Line(uint x)
{
	return TileXY(x, 32);
}

void FlatWorld(uint8_t bits)
{
	auto &creation = _settings_newgame.game_creation;
	creation.map_x = creation.map_y = bits;
	creation.se_flat_world_height = 1;
	creation.generation_seed = 42;
	MakeNewgameSettingsLive();
	SwitchToMode(SwitchMode::Editor);
	Require(Map::SizeX() == (1U << bits) && Map::SizeY() == (1U << bits), "Wrong map size");
}

/** Put a three-part service through a tunnel between two surface stations. */
const Train *BuildService(uint y, uint entry, uint exit)
{
	auto line = [y](uint x) { return TileXY(x, y); };
	Require(Command<Commands::BuildRailDepot>::Post(line(6), RAILTYPE_RAIL, DiagDirection::SW), "Build depot");
	for (uint x : {10, 50}) {
		Require(Command<Commands::BuildRailStation>::Post(line(x), RAILTYPE_RAIL, Axis::X, 1, 4, STAT_CLASS_DFLT, 0, StationID::Invalid(), false), "Build station");
	}
	for (uint x = 7; x < 50; ++x) {
		if ((x >= 10 && x <= 13) || (x >= entry && x <= exit)) continue;
		Require(Command<Commands::BuildRail>::Post(line(x), RAILTYPE_RAIL, Track::X, false), "Build track");
	}

	/* Buy the coaches first so that the locomotive picks them up in the depot. */
	for (uint16_t engine : {27, 27, 8}) {
		Require(Command<Commands::BuildVehicle>::Post(line(6), EngineID(engine), true, INVALID_CARGO, ClientID::Invalid), "Buy rolling stock");
	}
	const Train *train = Train::GetIfValid(VehicleID(2));
	Require(train != nullptr && train->IsFrontEngine(), "Missing engine");
	for (uint x : {10, 50}) {
		Order order;
		order.MakeGoToStation(GetStationIndex(line(x)));
		Require(Command<Commands::InsertOrder>::Post(train->tile, train->index, train->GetNumOrders(), order), "Insert order");
	}
	Require(Command<Commands::StartStopVehicle>::Post(train->tile, train->index, true), "Start train");
	return train;
}

/** Make a ridge one level above the line. Use player commands for all rail construction. */
static void BuildLine()
{
	FlatWorld(6);
	for (uint x = 25; x <= 40; ++x) {
		for (uint y = 24; y <= 40; ++y) SetTileHeight(TileXY(x, y), 2);
	}
	Require(Command<Commands::FoundTown>::Post(Line(32), TownSize::Medium, false, TownLayout::Grid3x3, false, 42, "M0"), "Found town");
	_game_mode = GameMode::Normal;
	Company *company = DoStartupNewCompany(false, CompanyID::Invalid());
	Require(company != nullptr, "Create company");
	SetLocalCompany(company->index, true);

	Require(Command<Commands::BuildTunnel>::Post(Line(24), TransportType::Rail, RAILTYPE_RAIL, INVALID_ROADTYPE), "Build tunnel");
	const Train *train = BuildService(32, 24, 40);
	for (int tick = 1; tick <= 545; ++tick) {
		StateGameLoop();
		if (tick == 215) Require(train->current_order.IsType(OT_LOADING) && train->last_station_visited == StationID(0), "First stop changed");
		if (tick == 216) Require(train->cur_speed > 0 && train->cur_real_order_index == 1, "Departure changed");
	}
	DoZoomInOutWindow(ZOOM_OUT, GetMainWindow());
	ScrollMainWindowToTile(Line(30), true);
}

void LoadGame(const std::string &filename)
{
	_file_to_saveload.SetMode(FIOS_TYPE_FILE);
	_file_to_saveload.name = filename;
	const auto start = std::chrono::steady_clock::now();
	SwitchToMode(SwitchMode::LoadGame);
	const auto elapsed = std::chrono::steady_clock::now() - start;
	fmt::print("Loaded {} in {:.3f} ms\n", filename, std::chrono::duration<double, std::milli>(elapsed).count());
	Require(_game_mode == GameMode::Normal && Map::SizeX() == 64 && Map::SizeY() == 64, "Expected a 64 by 64 game");
}

void SaveCopy(const std::string &filename)
{
	Require(!std::filesystem::exists(filename), "Output already exists");
	Require(SaveOrLoad(filename, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok, "Save failed");
}

/** These IDs and coordinates describe the version 369 fixture. */
static const Train *CheckEntry()
{
	const Town *town = Town::GetIfValid(TownID(0));
	Require(town != nullptr && town->xy == Line(32) && town->cache.population == 877, "Town changed");
	Require(IsTileType(Line(32), TileType::Road) && GetTileZ(Line(32)) == 2, "Surface road changed");
	for (uint x : {24, 40}) {
		Require(IsTunnelTile(Line(x)) && GetTunnelBridgeTransportType(Line(x)) == TransportType::Rail && GetTileZ(Line(x)) == 1, "Missing rail portal");
	}

	const Train *train = Train::GetIfValid(VehicleID(2));
	Require(train != nullptr && train->IsFrontEngine() && train->engine_type == EngineID(8), "Missing locomotive");
	Require(train->GetNumOrders() == 2 && train->cur_real_order_index == 1 && train->last_station_visited == StationID(0), "Order index changed");
	for (uint i : {0, 1}) {
		TileIndex tile = Line(i == 0 ? 10 : 50);
		Require(IsRailStationTile(tile) && GetStationIndex(tile) == StationID(i), "Station changed");
		const Order *order = train->GetOrder(i);
		Require(order->IsType(OT_GOTO_STATION) && order->GetDestination() == StationID(i), "Destination changed");
	}

	const Train *part = train;
	for (auto [id, x] : {std::pair{2, 392}, std::pair{0, 384}, std::pair{1, 376}}) {
		Require(part != nullptr && part->index == VehicleID(id), "Consist order changed");
		Require(part->engine_type == EngineID(id == 2 ? 8 : 27), "Rolling stock changed");
		Require(part->tile == Line(x / TILE_SIZE) && part->x_pos == x && part->y_pos == 520 && part->z_pos == 8, "Entry position changed");
		part = part->Next();
	}
	Require(part == nullptr && train->cur_speed == 112 && TimerGameTick::counter == 545, "Entry state changed");
	Require(Company::Get(train->owner)->money == 59904, "Entry balance changed");

	CFollowTrackRail follower(train);
	Require(follower.Follow(Line(24), Trackdir::X_SW) && follower.is_tunnel && follower.new_tile == Line(40) && follower.tiles_skipped == 15, "Tunnel routing changed");
	return train;
}

/** Check every tick so a repeated entry, early release or extra exit also fails. */
static void CheckPassage(const Train *train)
{
	CheckFollow(train, 16);
	const Company *company = Company::Get(train->owner);
	const auto balance = company->money;
	Require(Command<Commands::LandscapeClear>::Do({}, Line(24)).Failed(), "Occupied tunnel is removable");
	Require(company->money == balance && IsTunnelTile(Line(24)) && IsTunnelTile(Line(40)), "Failed clearance changed the game");

	for (int tick = 545; tick <= 1065; ++tick) {
		if (tick != 545) StateGameLoop();
		Require(TimerGameTick::counter == static_cast<uint64_t>(tick), "Simulation stalled");
		const Train *part = train;
		for (int offset : {0, 9, 18}) {
			bool inside = tick >= 545 + offset && tick < 833 + offset;
			Require(part != nullptr && part->vehstatus.Test(VehState::Hidden) == inside && (part->track == Track::Wormhole) == inside, "Tunnel transition changed");
			part = part->Next();
		}
		Require(HasTunnelBridgeReservation(Line(24)) == (tick < 865), "Entrance reservation changed");
		Require(HasTunnelBridgeReservation(Line(40)) == (tick >= 833 && tick < 865), "Exit reservation changed");
		Require((train->last_station_visited == StationID(1)) == (tick == 1065), "Arrival time changed");
	}
	CheckSurfaceView();
	Require(train->cur_speed == 0 && train->tile == Line(51) && company->money == 59866, "Arrival state changed");
	Require(Command<Commands::LandscapeClear>::Post(Line(24)), "Clear empty tunnel");
	Require(!IsTunnelTile(Line(24)) && !IsTunnelTile(Line(40)), "Portal left behind");
	Require(IsPlainRailTile(Line(23)) && IsPlainRailTile(Line(41)) && IsTileType(Line(32), TileType::Road), "Clearance damaged adjacent infrastructure");
	fmt::print("M0 passed. Entry 545, exit 833, tail visible 851, released 865, arrival 1065.\n");
}

/** Measure simulation work only. Map creation, loading and the warm-up run outside the timer. */
static void Benchmark()
{
	constexpr int ticks = 256;
	constexpr int batches = 5;
	for (int i = 0; i < ticks; ++i) StateGameLoop();
	const auto first_tick = TimerGameTick::counter;
	for (int batch = 0; batch < batches; ++batch) {
		const auto start = std::chrono::steady_clock::now();
		for (int i = 0; i < ticks; ++i) StateGameLoop();
		const auto elapsed = std::chrono::steady_clock::now() - start;
		fmt::print("{}x{} batch={} us/tick={:.3f}\n", Map::SizeX(), Map::SizeY(), batch + 1, std::chrono::duration<double, std::micro>(elapsed).count() / ticks);
	}
	Require(TimerGameTick::counter == first_tick + batches * ticks, "Simulation paused during benchmark");
}

struct Probe {
	std::string_view mode;
	std::string input;
	std::string output;
	std::string extended;
	bool passed = false;

	void Run()
	{
		if (this->mode == "m6-surface") {
			CreateSurfaceRailExample(this->input, this->output);
		} else if (this->mode.starts_with("m6-")) {
			CheckRailDesign(this->input, this->output);
		} else if (this->mode == "m5-plateau") {
			CheckPlateau(this->input, this->output);
		} else if (this->mode.starts_with("m5-")) {
			CheckInvestment(this->input, this->output);
		} else if (this->mode.starts_with("m4-cross")) {
			CheckCrossings(this->mode, this->input, this->output);
		} else if (this->mode.starts_with("m4-")) {
			CheckMainLine(this->input, this->output);
		} else if (this->mode.starts_with("m3-")) {
			CheckUrban(this->input, this->output);
		} else if (this->mode.starts_with("m2-")) {
			CheckGeometry(this->mode, this->input, this->output, this->extended);
		} else if (this->mode == "m12-create" || this->mode == "m12-check") {
			CheckPortalPassage(this->input, this->output);
		} else if (this->mode == "m11-create") {
			BuildUnderground(this->input, this->output, this->extended);
		} else if (this->mode == "m11-check") {
			CheckUnderground(this->input, this->output);
			CheckPassage(CheckEntry());
		} else if (this->mode == "m11-reject") {
			Require(SaveOrLoad(this->input, SaveLoadOperation::Load, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::ReInit, "Accepted a corrupt game");
		} else if (this->mode == "benchmark" && this->input.empty()) {
			FlatWorld(11);
			_game_mode = GameMode::Normal;
		} else {
			if (this->input.empty()) {
				BuildLine();
			} else {
				LoadGame(this->input);
			}
			const Train *train = CheckEntry();
			if (!this->output.empty()) SaveCopy(this->output);
			if (this->mode != "benchmark") CheckPassage(train);
		}
		if (this->mode == "benchmark") Benchmark();
		this->passed = true;
	}
};

/** The normal shutdown path must run even after a failed check. */
struct M0Driver : VideoDriver_Null {
	Probe &probe;

	explicit M0Driver(Probe &probe) : probe(probe) {}

	/* Only the frame regression needs actual sprites and palette pixels. */
	std::optional<std::string_view> Start(const StringList &params) override
	{
		auto error = VideoDriver_Null::Start(params);
		if (!error && this->probe.mode == "m6-surface" && BlitterFactory::SelectBlitter("8bpp-optimized") == nullptr) return "Missing 8-bit blitter";
		return error;
	}

	void MainLoop() override
	{
		::GameLoop(); // Complete the initial scan and load the game settings.
		try {
			this->probe.Run();
		} catch (const std::exception &error) {
			fmt::print(stderr, "{} failed. {}\n", this->probe.mode, error.what());
		}
	}
};

struct M0Factory : DriverFactoryBase {
	Probe &probe;

	explicit M0Factory(Probe &probe) : DriverFactoryBase(Driver::Type::Video, 0, "m0", "Classic tunnel regression"), probe(probe) {}
	std::unique_ptr<Driver> CreateInstance() const override { return std::make_unique<M0Driver>(this->probe); }
};

int main(int argc, char **argv)
{
	Probe probe;
	for (int i = 2; i < argc; ++i) {
		if (argv[i][0] == '\0') return 2;
	}
	const std::string_view mode = argc > 1 ? argv[1] : "";
	probe.mode = mode;
	if (mode == "benchmark" && (argc == 2 || argc == 3)) {
		if (argc == 3) probe.input = argv[2];
	} else if (mode == "check" && (argc == 3 || argc == 4)) {
		probe.input = argv[2];
		if (argc == 4) probe.output = argv[3];
	} else if ((mode == "m11-create" && (argc == 4 || argc == 5)) || (mode == "m2-create" && argc == 5)) {
		probe.input = argv[2];
		probe.output = argv[3];
		if (argc == 5) probe.extended = argv[4];
	} else if ((mode == "m11-check" || mode == "m12-create" || mode == "m2-check" || mode == "m3-create" || mode.starts_with("m4-cross") || mode == "m4-create" || mode == "m5-plateau" || mode == "m5-create" || mode == "m6-surface" || mode == "m6-create") && argc == 4) {
		probe.input = argv[2];
		probe.output = argv[3];
	} else if ((mode == "m11-reject" || mode == "m12-check" || mode == "m2-routes" || mode == "m3-check" || mode == "m4-cross-end" || mode == "m4-check" || mode == "m5-plateau" || mode == "m5-check" || mode == "m6-check") && argc == 3) {
		probe.input = argv[2];
	} else if (mode == "create" && argc == 3) {
		probe.output = argv[2];
	} else {
		fmt::print(stderr, "Usage: openttd_m0 benchmark [FILE.sav] | check FILE.sav [COPY.sav] | create FILE.sav | m11-create BEFORE AFTER [EXTENDED] | m11-check AFTER CLASSIC | m11-reject FILE | m12-create AFTER PORTAL | m12-check PORTAL | m2-create AFTER GRADES BRANCH | m2-check GRADES BRANCH | m2-routes AFTER | m3-create AFTER CITY | m3-check CITY | m4-cross-create AFTER CROSSING | m4-cross-remove CROSSING REMOVED | m4-cross-end REMOVED | m4-create AFTER MAIN | m4-check MAIN | m5-plateau INPUT [OUTPUT] | m5-create AFTER PROJECT | m5-check PROJECT | m6-surface AFTER SURFACE | m6-create AFTER DESIGN | m6-check DESIGN\n");
		return 2;
	}

	M0Factory factory(probe);
	SetRandomSeed(42);
	std::string_view args[] = {argv[0], "-X", "-x", "-c", "m0/openttd.cfg", "-v", "m0", "-s", "null", "-m", "null",
		"-r", "1440x900", "-I", "OpenGFX", "-t", "1950"};
	return openttd_main(args) == 0 && probe.passed ? 0 : 1;
}
