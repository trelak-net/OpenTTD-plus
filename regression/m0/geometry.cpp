/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file geometry.cpp Grades, turnouts and train movement on M2 alignments. */

#include "stdafx.h"
#include "probe.h"
#include "alignment.h"
#include "command_func.h"
#include "company_base.h"
#include "openttd.h"
#include "pathfinder/follow_track.hpp"
#include "saveload/saveload_func.h"
#include "settings_type.h"
#include "timer/timer_game_tick.h"
#include "train.h"
#include "tunnelbridge_map.h"
#include "viewport_func.h"

#include "safeguards.h"

using Shape = AlignmentShape;
using SetRoute = Command<Commands::SetAlignmentRoute>;
using Remove = Command<Commands::RemoveAlignment>;

static bool Build(const AlignmentSpec &s)
{
	return Command<Commands::BuildAlignment>::Post(s.tile, s.previous, s.block, s.z16, s.heading, to_underlying(s.shape), s.radius, s.length, s.grade, to_underlying(s.way), s.left, s.platform, s.route);
}

static void CheckShapes()
{
	const auto balance = Company::Get(_local_company)->money;
	for (int grade : {-16, -8, -4, -2, -1, 0, 1, 2, 4, 8, 16}) {
		for (auto way : {AlignmentWay::Rail, AlignmentWay::Road, AlignmentWay::Tram}) {
			AlignmentSpec line{TileXY(8, 8)};
			line.way = way;
			line.length = 16;
			line.grade = grade;
			TrackAlignment piece{line, _local_company, _alignments.NextID()};
			Require(_alignments.Plan(piece).Succeeded(), "Grade preview");
			Require(piece.Active().back().z16 == (grade == 0 ? 0 : 256 / grade), "Grade rounding");
		}
	}
	for (int r = 2; r <= 32; ++r) {
		for (auto shape : {Shape::Arc45, Shape::Arc90, Shape::Arc135, Shape::Arc180, Shape::S}) {
			AlignmentSpec a{TileXY(6, 6)};
			a.z16 = 40;
			a.shape = shape;
			a.radius = r;
			TrackAlignment piece{a, _local_company, _alignments.NextID()};
			if (shape == Shape::Arc180 && r >= 29) {
				Require(_alignments.Plan(piece).Failed(), "Map edge");
				continue;
			}
			Require(_alignments.Plan(piece).Succeeded(), "Arc preview");
			const auto &path = piece.Active();
			Require(path.back().angle == (shape == Shape::S ? 0 : to_underlying(shape) * 128), "Wrong exit tangent");
			for (size_t i = 1; i < path.size(); ++i) {
				Require(std::abs(path[i].X() - path[i - 1].X()) <= 2 && std::abs(path[i].Y() - path[i - 1].Y()) <= 2, "Gap in curve");
				/* The two rails use the same lateral offset at every radius and orientation. */
				const auto n = path[i].Normal();
				constexpr int unit = AlignmentPoint::UNIT;
				int length_squared = n.x * n.x + n.y * n.y;
				Require(length_squared >= (unit - 2) * (unit - 2) && length_squared <= unit * unit, "Rail gauge changed on curve");
				if (i + 1 == path.size()) continue;
				const int dx = path[i + 1].x - path[i - 1].x;
				const int dy = path[i + 1].y - path[i - 1].y;
				/* At the inflection the two chords bend the same way relative to the tangent. */
				if (shape == Shape::S && i == path.size() / 2) {
					Require(n.x == -n.y && n.y > 0, "Wrong normal at the 45 degree join");
				} else {
					Require(std::abs(dx * n.x + dy * n.y) <= 8 * unit, "Sleeper not perpendicular to track");
				}
			}
		}
	}
	Require(CurveSpeed(2) == 60 && CurveSpeed(7) == 160 && CurveSpeed(32) == 500, "Curve interpolation");
	Require(_alignments.Pieces().empty() && Company::Get(_local_company)->money == balance, "Preview changed game");
	AlignmentSpec arc{TileXY(20, 20)};
	arc.shape = Shape::Arc45;
	arc.z16 = 40;
	arc.radius = 7;
	arc.platform = true;
	arc.grade = -8;
	Require(!Build(arc), "Sloping platform");
	arc.grade = 0;
	Require(Build(arc), "Level curved platform");
	const auto &end = _alignments.Get(1)->Active().back();
	AlignmentSpec next{end.Tile(), 1, 0, end.z16, 1};
	Require(Build(next), "Tangent continuation");
	const auto &start = _alignments.Get(2)->Active().front();
	Require(start.x == end.x && start.y == end.y && start.angle == end.angle, "Offset continuation");
	Require(Remove::Post(next.tile, 2) && Remove::Post(arc.tile, 1), "Remove curve");
}

static void StartGrades(const std::string &filename)
{
	for (int i : {0, 1}) {
		AlignmentSpec line{TileXY(8, 12 + i)};
		line.grade = i == 0 ? 8 : -8;
		Require(Build(line), "Five tiles");
		Require(_alignments.Get(3 + i)->Active().back().z16 == (i == 0 ? 10 : -10), "Wrong fractional level");
	}
	_savegame_format = "none";
	SaveCopy(filename);
}

static void FinishGrades()
{
	for (int i : {0, 1}) {
		const auto *line = _alignments.Get(3 + i);
		Require(line != nullptr, "Missing saved grade");
		AlignmentSpec next{TileXY(13, 12 + i), line->id, 0, i == 0 ? 10 : -10};
		next.grade = i == 0 ? 8 : -8;
		next.length = 3;
		Require(Build(next), "Finish grade");
		const auto *continuation = _alignments.Get(5 + i);
		Require(continuation->Active().back().z16 == (i == 0 ? 16 : -16), "Final height");
		Require(!Remove::Post(line->spec.tile, line->id), "Removed predecessor");
		Require(Remove::Post(next.tile, continuation->id) && Remove::Post(line->spec.tile, line->id), "Remove grade");
		for (uint x = 8; x <= 16; ++x) {
			auto tile = TileXY(x, 12 + i);
			Require(GetTileZ(tile) == 0 && IsTileType(tile, TileType::Clear) && _alignments.At(tile).empty(), "Changed terrain");
		}
	}
}

static void CheckParallelTracks()
{
	for (int r = 6; r <= 9; ++r) {
		AlignmentSpec arc{TileXY(10, 20 - r)};
		arc.shape = Shape::Arc90;
		arc.z16 = 40;
		arc.radius = r;
		Require(Build(arc), "Adjacent concentric tracks");
		const auto &track = _alignments.Pieces().rbegin()->second;
		if (r > 6) Require(track.IsConcentricWith(_alignments.Pieces().begin()->second), "Curve centre changed");
		const auto &end = track.Active().back();
		Require(end.Tile() == TileXY(10 + r, 20) && end.angle == 256, "Track spacing at curve exit");
		Require(!Build(arc), "Overlapping arcs");
	}
	while (!_alignments.Pieces().empty()) {
		const auto &arc = _alignments.Pieces().rbegin()->second;
		Require(Remove::Post(arc.spec.tile, arc.id), "Remove concentric track");
	}

	AlignmentSpec crossing{TileXY(10, 10)};
	crossing.shape = Shape::Crossing;
	crossing.length = 8;
	crossing.grade = 8;
	Require(Build(crossing), "Crossing on a grade");
	const auto &piece = _alignments.Pieces().begin()->second;
	Require(piece.paths.size() == 2, "Missing crossing track");
	const auto &a = piece.paths[0][64];
	const auto &b = piece.paths[1][64];
	Require(a.x == b.x && a.y == b.y && a.z16 == 8 && a.z16 == b.z16 && b.angle == a.angle + 256, "Incorrect crossing");
	Require(Remove::Post(crossing.tile, piece.id), "Remove crossing");
}

static void CheckVerticalTurnout()
{
	const auto block = _underground_rail.NextID();
	const auto tile = TileXY(9, 20);
	Require(Command<Commands::BuildUndergroundRail>::Post(tile, TileXY(9, 44), -Z16_LEVEL, UndergroundMode::Build), "Build Y block");
	Require(Command<Commands::BuildUndergroundPortals>::Post(tile, block), "Connect Y block");
	AlignmentSpec slip{tile, 0, block, -Z16_LEVEL, 2, Shape::Slip};
	slip.route = 1;
	slip.grade = -16;
	slip.radius = 32;
	Require(!Build(slip), "Oversized slip");
	slip.radius = 3;
	Require(Build(slip), "Build Y slip");
	const auto *piece = _alignments.Block(block);
	Require(piece != nullptr && piece->Active().back().Tile() == TileXY(9, 44), "Incorrect Y exit");
	Require(Command<Commands::RemoveUndergroundRail>::Post(tile, block), "Remove portals with a turnout");
	Require(_alignments.Pieces().empty() && _alignments.At(tile).empty(), "Stale turnout after portal removal");
}

static const Train *Service(const std::string &input, Shape shape, uint8_t route, AccelerationModel model)
{
	LoadGame(input);
	_settings_game.vehicle.train_acceleration_model = model;
	Require(Command<Commands::RemoveUndergroundRail>::Post(TileXY(32, 21), 2), "Free the lower level");
	const auto start = TileXY(20, 33);
	Require(Command<Commands::BuildUndergroundPortals>::Post(start, 1), "Build ramps");
	AlignmentSpec s{start, 0, 1, -16, 0, shape};
	s.grade = -16;
	Require(Build(s), "Build switch");
	Require(SetRoute::Post(start, 1, route), "Set switch");
	const Train *train = BuildService(33, 19, 45);
	CFollowTrackRail follower(train);
	const auto &path = _alignments.Get(1)->Active();
	Require(follower.Follow(TileXY(19, 33), Trackdir::X_SW) && follower.is_tunnel && follower.new_tile == TileXY(45, 33), "Route disconnected");
	Require(follower.tiles_skipped == static_cast<int>(1 + CeilDiv(static_cast<uint>(path.size() - 1), TILE_SIZE)), "Incorrect path length");
	return train;
}

/** Run the same service back after the outgoing reservation is released. */
static void CheckReversePassage(const Train *train, const TrackAlignment &piece)
{
	bool inside = false;
	bool cleared = false;
	uint32_t last = 0;
	for (int tick = 0; tick < 3200; ++tick) {
		StateGameLoop();
		const auto *front = train->GetMovingFront();
		if (front->alignment_step != 0) {
			Require(!cleared && (!inside || (last >= front->alignment_step && last - front->alignment_step <= 2)), "Return train skipped a step");
			inside = true;
			last = front->alignment_step;
			for (const Train *part = front; part != nullptr; part = part->GetMovingNext()) {
				const auto *point = TrainAlignmentPoint(part);
				if (point != nullptr) Require(train->cur_speed <= point->limit, "Return speed");
			}
		} else if (inside) {
			cleared = true;
		}
		if (train->current_order.IsType(OT_LOADING) && train->last_station_visited == StationID(0)) {
			Require(cleared && last <= 2, "Return route incomplete");
			const auto route = (piece.spec.route + 1) % AlignmentRouteCount(piece.spec.shape);
			Require(SetRoute::Post(piece.spec.tile, piece.id, route), "Switch did not unlock");
			Require(Remove::Post(piece.spec.tile, piece.id), "Remove empty turnout");
			Require(_alignments.Pieces().empty() && IsTunnelTile(TileXY(19, 33)), "Lost portal pair");
			return;
		}
	}
	Require(false, "Return arrival timed out");
}

static void Passage(const Train *train, bool replay, const std::string &filename, bool trace)
{
	const auto &piece = *_alignments.Get(1);
	const auto &path = piece.Active();
	const bool limited = path.front().forward != UINT16_MAX;
	Require(!_pause_mode.Test(PauseMode::Error), "Invalid consist after load");
	bool entered = replay;
	bool braked = replay;
	bool tail = replay;
	bool deflected = false;
	bool saved = replay;
	int best = 0;
	int last_x = train->x_pos;
	int last_y = train->y_pos;
	for (int tick = 0; tick < 3200; ++tick) {
		Require(std::abs(train->x_pos - last_x) <= 2 && std::abs(train->y_pos - last_y) <= 2, "Train jumped");
		last_x = train->x_pos;
		last_y = train->y_pos;
		const auto *front = TrainAlignmentPoint(train);
		if (front != nullptr) {
			if (!entered) {
				Require(!SetRoute::Post(piece.spec.tile, 1, 0) && !Remove::Post(piece.spec.tile, 1), "Changed occupied route");
				entered = true;
			}
			best = std::max<int>(best, train->cur_speed);
			if (front->limit == UINT16_MAX && train->cur_speed < best && front->forward < UINT16_MAX) braked = true;
			deflected |= train->y_pos != 33 * TILE_SIZE + 8;
			if (!saved && train->alignment_step >= 70 && !filename.empty()) {
				ScrollMainWindowToTile(TileXY(32, 33), true);
				_savegame_format = "none";
				SaveCopy(filename);
				saved = true;
			}
		}
		if (trace && saved) fmt::print("step {} {}", TimerGameTick::counter, train->cur_speed);
		uint32_t previous = 0;
		for (const Train *part = train; part != nullptr; part = part->Next()) {
			if (trace && saved) fmt::print(" {} {} {} {}", part->alignment_step, part->x_pos, part->y_pos, part->z_pos);
			const auto *p = TrainAlignmentPoint(part);
			if (p == nullptr) continue;
			Require(part->x_pos == p->X() && part->y_pos == p->Y() && part->z_pos == p->Z(), "Vehicle left its route");
			if (previous != 0) Require(previous == part->alignment_step + 8, "Coupler spacing");
			previous = part->alignment_step;
			if (p->limit != UINT16_MAX) {
				Require(train->cur_speed <= p->limit, "Curve overspeed");
				if (front != nullptr && front->limit == UINT16_MAX) tail = true;
			}
		}
		if (trace && saved) fmt::print("\n");
		if (train->current_order.IsType(OT_LOADING) && train->last_station_visited == StationID(1)) {
			Require(entered && train->Last()->alignment_step == 0, "Incomplete traversal");
			Require(!limited || (braked && tail), "Missing approach braking or tail clearance");
			Require(deflected == (piece.spec.route != 0 || piece.spec.shape == Shape::Symmetric || piece.spec.shape == Shape::Inner || piece.spec.shape == Shape::Outer), "Wrong branch");
			fmt::print("M2 shape={} route={} model={} arrival={} length={}\n", to_underlying(piece.spec.shape), piece.spec.route, to_underlying(_settings_game.vehicle.train_acceleration_model), TimerGameTick::counter, path.size() - 1);
			CheckReversePassage(train, piece);
			return;
		}
		StateGameLoop();
	}
	Require(false, "M2 arrival timed out");
}

void CheckGeometry(std::string_view mode, const std::string &input, const std::string &output, const std::string &extended)
{
	if (mode == "m2-create") {
		LoadGame(input);
		CheckShapes();
		StartGrades(output);
		Passage(Service(input, Shape::Right, 1, AccelerationModel::Realistic), false, extended, true);
	} else if (mode == "m2-check") {
		LoadGame(input);
		FinishGrades();
		CheckParallelTracks();
		CheckVerticalTurnout();
		LoadGame(output);
		Require(_alignments.Get(1) != nullptr && _alignments.Get(1)->spec.route == 1, "Missing saved switch");
		Passage(Train::Get(VehicleID(2)), true, "", true);
	} else {
		for (auto model : {AccelerationModel::Original, AccelerationModel::Realistic}) {
			for (auto shape : {Shape::Classic, Shape::Left, Shape::Right, Shape::Symmetric, Shape::Inner, Shape::Outer, Shape::ThreeWay, Shape::Slip}) {
				for (uint8_t route = 0; route < AlignmentRouteCount(shape); ++route) {
					Passage(Service(input, shape, route, model), false, "", false);
				}
			}
		}
	}
}
