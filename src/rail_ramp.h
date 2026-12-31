/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_ramp.h Straight rail inclines between two level approaches. */

#ifndef RAIL_RAMP_H
#define RAIL_RAMP_H

#include "core/geometry_type.hpp"
#include "tile_map.h"
#include "rail_type.h"
#include "zoom_type.h"
#include <optional>
#include <vector>

struct Viewport;

/** One track under the signal cursor. Heights at the two tile edges are in viewport units. */
struct RailSignalTarget {
	static constexpr int HALF_WIDTH = 5; ///< Maximum distance from the track centre for hit testing.

	TileIndex tile;
	Axis axis;
	int start_z, end_z;
	bool elevated;
	TileIndex head = INVALID_TILE; ///< Head of the selected structure, independent of the ground tile.

	bool operator==(const RailSignalTarget &) const = default;
	void Draw(ZoomLevel zoom, bool remove) const;
	void MarkDirty() const;
};

void SetBridgeSignalPreview(std::vector<RailSignalTarget> preview);
RailSignalTarget SignalDeck(TileIndex tile, TileIndex head);
std::optional<RailSignalTarget> PickRailSignalTarget(Point ground);

/** The incline runs from the outer edge of one head to the other.
 * Keep heights as ratios until the last step. Rounding a height up before
 * the clearance check can expose a tile inside the embankment. */
struct RailRamp {
	static constexpr int MAX_SPAN = 8; ///< Construction limit between the two heads.

	TileIndex north, south;
	Axis axis;
	int length; ///< Total run in tiles, including both heads.
	int start, rise; ///< Height at the north head and signed rise, in levels.

	RailRamp(TileIndex a, TileIndex b);
	int Span() const { return this->length - 2; }
	int Offset(TileIndex tile) const;
	int EdgeLevel(int offset) const;
	int ClearanceLevel(TileIndex tile) const;
	int PixelZ(int distance, int scale = 1) const;
	int VehicleZ(int x, int y, int scale = 1) const;
};

void AddRailRampTile(const RailRamp &ramp, TileIndex tile, RailType type, bool preview = false);
void DrawRailRampTile(const RailRamp &ramp, TileIndex tile, RailType type, bool preview, ZoomLevel zoom);
TileIndex PickRailRamp(TileIndex tile, Point fraction);
void UpdateRailRampTargets(TileIndex start, RailType type);
bool IsRailRampHighlighted(TileIndex tile);
bool SetRailRampPreview(TileIndex start, TileIndex end, RailType type);
void ClearRailRampPreview();
void QueueRailRampWire(const RailRamp &ramp, TileIndex tile, RailType type);
void QueueRailRampPreview(const Viewport &vp);

#endif /* RAIL_RAMP_H */
