/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground_gui.h Underground rail inspection in the main viewport. */

#ifndef UNDERGROUND_GUI_H
#define UNDERGROUND_GUI_H

#include "tile_type.h"
#include "zoom_type.h"

struct TrackAlignment;
struct Viewport;
struct ViewportData;
void ShowUndergroundRailWindow();
void UpdateUndergroundFollow(ViewportData &vp);

enum class UndergroundView : uint8_t {
	Surface,
	Layer,
	Cutaway,
	XRay,
};

/** A surface projection of one level. Collect only tiles in the current redraw. */
struct UndergroundOverlay {
	int32_t z16 = -16;
	UndergroundView view = UndergroundView::Layer;
	TileIndex classic_entry = INVALID_TILE;
	TileIndex classic_exit = INVALID_TILE;
	uint32_t selected = 0;
	uint32_t geometry = 0;
	const TrackAlignment *preview = nullptr;
	TileIndex start = INVALID_TILE;
	TileIndex end = INVALID_TILE;
	TileIndex obstacle = INVALID_TILE;
	bool valid = false;
	std::vector<TileIndex> visible;

	bool InPlan(TileIndex tile) const;
	void Collect(TileIndex tile);
	void Draw(ZoomLevel zoom);
};

UndergroundOverlay *GetUndergroundOverlay(const Viewport &vp);

#endif /* UNDERGROUND_GUI_H */
