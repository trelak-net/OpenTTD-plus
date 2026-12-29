/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_ramp_gui.cpp Rail ramp guides, preview and overhead wires. */

#include "stdafx.h"
#include <unordered_set>
#include "rail_ramp.h"
#include "bridge_map.h"
#include "rail_curve.h"
#include "rail_curve_gui.h"
#include "command_func.h"
#include "elrail_func.h"
#include "landscape.h"
#include "rail_cmd.h"
#include "settings_type.h"
#include "transparency.h"
#include "tunnelbridge.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"

#include "safeguards.h"

static std::optional<RailRamp> _ramp_preview;
static RailType _ramp_type = INVALID_RAILTYPE;
static std::unordered_set<TileIndex> _ramp_targets;
static std::array<int, 4> _ramp_checked{};

/** The cursor normally selects the ground. Follow the projection up
 * towards the camera to find an elevated deck over a different tile. */
TileIndex PickRailRamp(TileIndex tile, Point fraction)
{
	if (!IsValidTile(tile)) return INVALID_TILE;
	const int x = TileX(tile) * TILE_SIZE + fraction.x;
	const int y = TileY(tile) * TILE_SIZE + fraction.y;
	const int ground = GetSlopePixelZ(x, y);
	const int limit = (static_cast<int>(MAX_TILE_HEIGHT * TILE_HEIGHT) - ground) / 2;
	TileIndex result = INVALID_TILE;
	for (int i = 0; i <= limit; ++i) {
		const int px = x + i, py = y + i;
		if (px >= static_cast<int>(Map::SizeX() * TILE_SIZE) || py >= static_cast<int>(Map::SizeY() * TILE_SIZE)) break;
		const auto t = TileVirtXY(px, py);
		const auto head = GetRailRampHead(t);
		if (head == INVALID_TILE) continue;
		const RailRamp r(head, GetOtherBridgeEnd(head));
		const int across = (r.axis == Axis::X ? py : px) & TILE_UNIT_MASK;
		if (std::abs(across - 8) <= 5 && std::abs(r.VehicleZ(px, py) - ground - 2 * i) <= 1) result = t;
	}
	return result;
}

/** Use the same command for the guides and for construction. Limit the
 * work on large maps by extending the search on subsequent drag events. */
void UpdateRailRampTargets(TileIndex start, RailType type, const Viewport &vp)
{
	if (_ramp_targets.insert(start).second) MarkTileDirtyByTile(start);
	const auto origin = RemapCoords(TileX(start) * TILE_SIZE, TileY(start) * TILE_SIZE, 0);
	const int x = origin.x - vp.virtual_left;
	const int limit = (std::max(x, vp.virtual_width - x) / (32 * ZOOM_BASE)) + 2;
	for (auto dir : {DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW}) {
		auto &run = _ramp_checked[to_underlying(dir)];
		const auto delta = TileIndexDiffCByDiagDir(dir);
		for (int budget = 1024; budget > 0 && run < limit && run <= _settings_game.construction.max_bridge_length;) {
			++run;
			const auto end = TileAddWrap(start, delta.x * run, delta.y * run);
			if (end == INVALID_TILE || !IsValidTile(end)) {
				run = INT_MAX;
				break;
			}
			if (run < 3 || GetTileMaxZ(start) == GetTileMaxZ(end)) continue;
			budget -= run;
			if (Command<Commands::BuildRailRamp>::Do(DoCommandFlag::Auto, end, start, type).Succeeded()) {
				_ramp_targets.insert(end);
				MarkTileDirtyByTile(end);
			}
		}
	}
}

bool IsRailRampHighlighted(TileIndex tile)
{
	return _ramp_targets.contains(tile);
}

static void InvalidateRampPreview()
{
	if (!_ramp_preview) return;
	const auto &r = *_ramp_preview;
	MarkBridgeDirty(r.north, r.south, AxisToDiagDir(r.axis), r.start + std::max(0, r.rise));
	_ramp_preview.reset();
}

bool SetRailRampPreview(TileIndex start, TileIndex end, RailType type)
{
	if (_ramp_preview && _ramp_type == type && _ramp_preview->north == std::min(start, end) && _ramp_preview->south == std::max(start, end)) return true;
	InvalidateRampPreview();
	const bool valid = end != INVALID_TILE && start != end && Command<Commands::BuildRailRamp>::Do(DoCommandFlag::Auto, end, start, type).Succeeded();
	if (!valid) return false;
	_ramp_type = type;
	const auto &r = _ramp_preview.emplace(start, end);
	MarkBridgeDirty(r.north, r.south, AxisToDiagDir(r.axis), r.start + std::max(0, r.rise));
	return true;
}

void ClearRailRampPreview()
{
	InvalidateRampPreview();
	if (_ramp_targets.empty()) return;
	for (auto tile : _ramp_targets) MarkTileDirtyByTile(tile);
	_ramp_targets.clear();
	_ramp_checked.fill(0);
}

void QueueRailRampPreview(const Viewport &vp)
{
	if (!_ramp_preview || !GetMainWindow() || GetMainWindow()->viewport.get() != &vp) return;
	const auto &r = *_ramp_preview;
	for (auto tile = r.north;; tile += TileOffsByAxis(r.axis)) {
		AddRailRampTile(r, tile, _ramp_type, true);
		if (tile == r.south) break;
	}
}

/** Terminate each straight span on a support at the local rail height. */
void QueueRailRampWire(const RailRamp &ramp, TileIndex tile, RailType type)
{
	if (!HasRailCatenaryDrawn(type) || IsTransparencySet(TransparencyOption::Bridges)) return;
	const bool x = ramp.axis == Axis::X;
	auto contact = [&](int along) {
		const int px = TileX(tile) * TILE_SIZE + (x ? along : 8);
		const int py = TileY(tile) * TILE_SIZE + (x ? 8 : along);
		return CurvePoint{px * CurvePoint::UNIT, py * CurvePoint::UNIT, ramp.VehicleZ(px, py), x ? 0 : 256};
	};
	auto pixel = [](const CurvePoint &p) { return Point{2 * (p.Y() - p.X()), p.X() + p.Y() - p.Z()}; };
	const auto a = contact(0), b = contact(TILE_SIZE);
	if (tile != ramp.north) AddSurfacePylon(ramp.north, a, pixel(a), x ? -1 : 1);
	AddSurfaceWire(a, b, pixel(a), pixel(b));
}
