/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_curve_type.h Identity of a complete rail curve. */

#ifndef RAIL_CURVE_TYPE_H
#define RAIL_CURVE_TYPE_H

#include "tile_type.h"

/** Canonical endpoints stay the same when the player reverses the drag. */
struct RailCurveID {
	TileIndex start = INVALID_TILE;
	TileIndex end = INVALID_TILE;

	auto operator<=>(const RailCurveID &) const = default;
};

bool IsInclinedRailCurve(TileIndex tile);

#endif /* RAIL_CURVE_TYPE_H */
