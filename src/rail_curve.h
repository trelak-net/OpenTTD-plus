/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_curve.h Surface railway curves. */

#ifndef RAIL_CURVE_H
#define RAIL_CURVE_H

#include <array>
#include <map>
#include <optional>
#include <span>
#include <vector>
#include "core/geometry_type.hpp"
#include "rail_type.h"
#include "rail_curve_type.h"
#include "tile_map.h"
#include "track_type.h"

struct Vehicle;
struct Train;

/** Coordinates have eight fractional bits. Angles use 1024 units per turn. */
struct CurvePoint {
	static constexpr int UNIT = 256;
	static constexpr int TILE = UNIT * TILE_SIZE;
	int x, y, z, angle;

	int X() const { return (this->x + UNIT / 2) / UNIT; }
	int Y() const { return (this->y + UNIT / 2) / UNIT; }
	int Z() const { return (this->z + UNIT / 2) / UNIT; }
	TileIndex Tile() const { return TileVirtXY(this->X(), this->Y()); }
	Point Normal() const;
};

using CurvePath = std::vector<CurvePoint>;

struct CurveStep {
	TileIndex tile;
	size_t sample = 0; ///< First centre line sample for the reservation display.
	Track track = Track::Invalid;
	DiagDirection entry = DiagDirection::Invalid;
	size_t first = 0; ///< First movement position on this track.
};

/** Old saves without a shape field contain quarter turns. */
enum class RailCurveShape : uint8_t {
	Arc90,
	Arc45,
	Arc135,
	Arc180,
	S
};

/** A straight approach ends at the first native half track. The straight
 * bit on that tile distinguishes a turnout from an ordinary curve. */
struct RailTurnout {
	TileIndex approach, fork;
	Track straight, bend;
	DiagDirection direction;

	bool OnAxis(TileIndex tile) const;
	bool Contains(TileIndex tile) const;
	bool HasStraight() const;
	RailTurnout Span() const;
};

/** A route in canonical order, independent of the drag direction. */
struct RailCurve {
	TileIndex start = INVALID_TILE;
	TileIndex end = INVALID_TILE;
	bool side = false; ///< Select the other bend for the same endpoints.
	RailCurveShape shape = RailCurveShape::Arc90;
	std::vector<CurveStep> steps{};
	CurvePath path{};
	CurvePath movement{}; ///< One point per native vehicle step.
	std::vector<size_t> supports{}; ///< Contact points on the path, including both ends.

	RailCurveID ID() const { return {this->start, this->end}; }
	bool IsIncline() const { return this->path.front().z != this->path.back().z; }
	int Length() const { return static_cast<int>(this->path.size()) - 1; } ///< Distance along the path in map units.
	bool FitsTerrain() const;
	std::optional<RailTurnout> TurnoutAt(TileIndex tile, Track straight = Track::Invalid) const;
};

/** The common section starts at the later entrance and ends at the
 * first pair of different exits. Both can be on the same tile. */
struct CurvedTurnout {
	TileIndex lead, approach, fork;
	std::array<Track, 2> branches;
	size_t shared;

	TileIndex Entrance(const RailCurve &line) const;
	size_t Offset(const RailCurve &line) const;
	bool Contains(const RailCurve &line, const CurveStep &step) const;
};

std::optional<CurvedTurnout> FindCurvedTurnout(const RailCurve &a, const RailCurve &b);
bool IsSharedCurveTile(TileIndex tile);

/** Parallel half tracks and turnout branches each have their own movement samples. */
struct CurveLocation {
	const RailCurve *curve = nullptr;
	const CurveStep *step = nullptr;

	const CurvePoint *MovementPoint(uint x, uint y) const;
};

extern std::map<RailCurveID, RailCurve> _rail_curves;
std::span<const CurveLocation> GetRailCurveLocations(TileIndex tile);

/** The four built-in track types have a matching surface and toolbar icon. */
constexpr bool SupportsRailCurves(RailType type)
{
	return type == RAILTYPE_RAIL || type == RAILTYPE_ELECTRIC || type == RAILTYPE_MONO || type == RAILTYPE_MAGLEV;
}

int RailCurveOffset(RailCurveShape shape, int run);
bool RailCurveSide(TileIndex start, TileIndex end, Point cursor);
std::optional<RailCurve> MakeRailCurve(TileIndex start, TileIndex end, bool side, RailCurveShape shape);
bool FitRailCurveTracks(RailCurve &curve);
bool HasRailCurveClearance(TileIndex tile, Track track, TileIndex drag_start = INVALID_TILE, TileIndex drag_end = INVALID_TILE);
Track GetStraightOnCurve(TileIndex tile);
Track GetTurnoutSurfaceTrack(TileIndex tile);
std::optional<RailTurnout> GetStraightTurnout(TileIndex tile, bool include_later_branches = false);
const RailCurve *GetRailCurve(TileIndex tile, Track track = Track::Invalid);
void InstallRailCurve(RailCurve curve);
bool RestoreRailCurve(TileIndex start, TileIndex end, bool side, RailCurveShape shape);
bool ValidateRailCurveTracks();
Track PickRailCurveTrack(TileIndex tile, Point fraction);
std::pair<TileIndex, Track> PickRailRemovalTarget(TileIndex tile, Track track, Point cursor);
void ForgetRailCurve(const RailCurve &curve);
void ClearRailCurves();
Point RailVehicleOffset(const Vehicle &vehicle, bool align_sprite = false);
const CurveLocation *GetTrainCurveLocation(const Train &train);
const CurvePoint *CurveTrainPoint(const Train &train);

#endif /* RAIL_CURVE_H */
