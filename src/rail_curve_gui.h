/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_curve_gui.h Level railway curves and construction preview. */

#ifndef RAIL_CURVE_GUI_H
#define RAIL_CURVE_GUI_H

#include <set>
#include "core/geometry_type.hpp"
#include "rail_curve_type.h"
#include "tile_type.h"
#include "zoom_type.h"

enum class RailFenceOffset : uint8_t;
enum RailType : uint8_t;
enum class RailCurveShape : uint8_t;
struct CurvePoint;
struct Viewport;
struct RailCurve;

void ClearRailCurveTextures();
bool CurveCrossesFence(TileIndex tile, RailFenceOffset edge);
void DrawRailCurves(const std::set<RailCurveID> &ids, const Viewport &vp);
void SetRailCurvePreview(const RailCurve *curve, RailType type, bool valid);
void UpdateRailCurveTargets(TileIndex start, RailType type, const Viewport &vp, RailCurveShape shape);
bool IsRailCurveHighlighted(TileIndex tile);
void ClearRailCurvePreview();
void AddSurfacePylon(TileIndex tile, const CurvePoint &p, Point centre, int side);
void AddSurfaceWire(const CurvePoint &a, const CurvePoint &b, Point from, Point to);
void DrawSurfaceWire(Point from, Point to, ZoomLevel zoom);

#endif /* RAIL_CURVE_GUI_H */
