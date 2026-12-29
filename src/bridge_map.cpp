/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file bridge_map.cpp Map accessor functions for bridges. */

#include "stdafx.h"

#include "bridge.h"
#include "rail_ramp.h"
#include "tunnelbridge.h"
#include "landscape.h"
#include "tunnelbridge_map.h"

#include "safeguards.h"


/**
 * Finds the end of a bridge in the specified direction starting at a middle tile
 * @param tile the bridge tile to find the bridge ramp for
 * @param dir  the direction to search in
 * @return The tile at the bridge end.
 */
static TileIndex GetBridgeEnd(TileIndex tile, DiagDirection dir)
{
	TileIndexDiff delta = TileOffsByDiagDir(dir);

	dir = ReverseDiagDir(dir);
	do {
		tile += delta;
	} while (!IsBridgeTile(tile) || GetTunnelBridgeDirection(tile) != dir);

	return tile;
}


/**
 * Finds the northern end of a bridge starting at a middle tile
 * @param t the bridge tile to find the bridge ramp for
 * @return The tile at the northern bridge end.
 */
TileIndex GetNorthernBridgeEnd(TileIndex t)
{
	return GetBridgeEnd(t, ReverseDiagDir(AxisToDiagDir(GetBridgeAxis(t))));
}


/**
 * Finds the southern end of a bridge starting at a middle tile
 * @param t the bridge tile to find the bridge ramp for
 * @return The tile at the southern bridge end.
 */
TileIndex GetSouthernBridgeEnd(TileIndex t)
{
	return GetBridgeEnd(t, AxisToDiagDir(GetBridgeAxis(t)));
}


/**
 * Starting at one bridge end finds the other bridge end
 * @param tile the bridge ramp tile to find the other bridge ramp for
 * @return The tile at the other bridge end.
 */
TileIndex GetOtherBridgeEnd(TileIndex tile)
{
	assert(IsBridgeTile(tile));
	return GetBridgeEnd(tile, GetTunnelBridgeDirection(tile));
}

/**
 * Get the height ('z') of a bridge.
 * @param t the bridge ramp tile to get the bridge height from
 * @return the height of the bridge.
 */
int GetBridgeHeight(TileIndex t)
{
	if (IsRailRampHead(t)) return GetTileMaxZ(t);
	auto [tileh, h] = GetTileSlopeZ(t);
	Foundation f = GetBridgeFoundation(tileh, DiagDirToAxis(GetTunnelBridgeDirection(t)));

	/* one height level extra for the ramp */
	return h + 1 + ApplyFoundationToSlope(f, tileh);
}

/** Return a ramp head for either approach or any tile underneath. */
TileIndex GetRailRampHead(TileIndex tile)
{
	if (IsRailRampHead(tile)) return tile;
	if (!IsBridgeAbove(tile)) return INVALID_TILE;
	const auto head = GetNorthernBridgeEnd(tile);
	return IsRailRampHead(head) ? head : INVALID_TILE;
}

/** Minimum height at the two edges of the bridge above a ground tile. */
int GetBridgeHeightAbove(TileIndex tile)
{
	const auto head = GetNorthernBridgeEnd(tile);
	if (!IsRailRampHead(head)) return GetBridgeHeight(head);
	return RailRamp(head, GetSouthernBridgeEnd(tile)).ClearanceLevel(tile);
}

RailRamp::RailRamp(TileIndex a, TileIndex b) : north(std::min(a, b)), south(std::max(a, b)), axis(TileY(a) == TileY(b) ? Axis::X : Axis::Y),
											   length(GetTunnelBridgeLength(this->north, this->south)), start(GetTileMaxZ(this->north)), rise(GetTileMaxZ(this->south) - this->start)
{
	assert(this->length > 0 && (TileX(a) == TileX(b) || TileY(a) == TileY(b)));
}

/** First middle tile is zero. Head offsets are -1 and length. */
int RailRamp::Offset(TileIndex tile) const
{
	return static_cast<int>(TileX(tile) + TileY(tile)) - static_cast<int>(TileX(this->north) + TileY(this->north)) - 1;
}

int RailRamp::EdgeLevel(int offset) const
{
	return (this->start * this->length + offset * this->rise) / this->length;
}

int RailRamp::ClearanceLevel(TileIndex tile) const
{
	return this->EdgeLevel(this->Offset(tile) + (this->rise < 0));
}

/** Clamp the level approaches and round once, in world or viewport units. */
int RailRamp::PixelZ(int distance, int scale) const
{
	const int run = this->length * TILE_SIZE;
	const int height = this->start * run + this->rise * std::clamp(distance, 0, run);
	return (height * TILE_HEIGHT * scale + run / 2) / run;
}

int RailRamp::VehicleZ(int x, int y, int scale) const
{
	const int coordinate = this->axis == Axis::X ? x : y;
	const int origin = this->axis == Axis::X ? TileX(this->north) : TileY(this->north);
	return this->PixelZ(coordinate - (origin + 1) * TILE_SIZE, scale);
}
