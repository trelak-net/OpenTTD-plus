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

struct RailProject;
struct DesignPlan;

struct SurfaceStep {
	TileIndex tile;
	size_t sample;
	Track track = Track::Invalid;
};

struct SurfaceLine {
	std::vector<SurfaceStep> steps{};
	AlignmentPath path{};
};

struct SurfacePlan {
	std::vector<SurfaceLine> lines{};
	std::map<TileIndex, TrackBits> tracks{};
};

bool IsSurfaceRail(TileIndex tile);
bool ReplacesSurfaceRail(TileIndex tile, std::span<const uint32_t> ids);
const AlignmentPath *SurfacePath(uint32_t piece);
const AlignmentPoint *SurfaceTrainPoint(const Train &train);
void PlanSurfaceRail(DesignPlan &plan, size_t legs, const RailProject *previous);
void InstallSurfaceRail(const RailProject &project, SurfacePlan plan, std::span<const uint32_t> old);
void RestoreSurfaceRails();
void ClearSurfaceRail();
void ForgetSurfaceRail(std::span<const uint32_t> ids);

#endif /* SURFACE_RAIL_H */
