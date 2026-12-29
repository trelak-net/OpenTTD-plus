/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file surface_rail_gui.h Surface view of graded railway alignments. */

#ifndef SURFACE_RAIL_GUI_H
#define SURFACE_RAIL_GUI_H

#include <set>
#include "core/geometry_type.hpp"
#include "tile_type.h"
#include "zoom_type.h"

enum class RailFenceOffset : uint8_t;
struct AlignmentPoint;

bool SurfaceRailCrossesFence(TileIndex tile, RailFenceOffset edge);
void DrawSurfaceRails(const std::set<uint32_t> &ids, ZoomLevel zoom, const Rect &rect);
void AddSurfacePylon(TileIndex tile, const AlignmentPoint &p, Point centre, int side);
void AddSurfaceWire(const AlignmentPoint &a, const AlignmentPoint &b, Point from, Point to);
void DrawSurfaceWire(Point from, Point to, ZoomLevel zoom);

#endif /* SURFACE_RAIL_GUI_H */
