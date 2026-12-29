/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file surface_rail.h Native track connections for level rail designs. */

#ifndef SURFACE_RAIL_H
#define SURFACE_RAIL_H

#include "alignment.h"
#include "track_type.h"

struct Vehicle;
struct RailProject;
struct DesignPlan;

struct SurfaceStep {
	TileIndex tile;
	size_t sample = 0; ///< First centre line sample for the reservation display.
	Track track = Track::Invalid;
	DiagDirection entry = DiagDirection::Invalid;
	size_t first = 0; ///< First movement position on this track.
};

struct SurfaceLine {
	std::vector<SurfaceStep> steps{};
	AlignmentPath path{};
	AlignmentPath movement{}; ///< One point per native vehicle step.
	std::vector<size_t> supports{}; ///< Contact points on the path, including both ends.
};

struct SurfacePlan {
	std::vector<SurfaceLine> lines{};
	std::map<TileIndex, TrackBits> tracks{};
	bool electrified = false; ///< Preserve electric traction when replacing a fully wired layout.
};

bool IsSurfaceRail(TileIndex tile);
bool ReplacesSurfaceRail(TileIndex tile, std::span<const uint32_t> ids);
const SurfaceLine *GetSurfaceLine(uint32_t piece);
Point SurfaceVehicleOffset(const Vehicle &vehicle, bool align_sprite = false);
const AlignmentPoint *SurfaceTrainPoint(const Train &train);
void PlanSurfaceRail(DesignPlan &plan, size_t legs, const RailProject *previous);
void InstallSurfaceRail(const RailProject &project, SurfacePlan plan, std::span<const uint32_t> old);
void RestoreSurfaceRails();
void ClearSurfaceRail();
void ForgetSurfaceRail(std::span<const uint32_t> ids);

#endif /* SURFACE_RAIL_H */
