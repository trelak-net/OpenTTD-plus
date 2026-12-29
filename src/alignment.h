/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file alignment.h Graded track geometry and route selection. */

#ifndef ALIGNMENT_H
#define ALIGNMENT_H

#include "core/geometry_type.hpp"
#include "underground.h"

struct Train;

enum class AlignmentShape : uint8_t {
	Line,
	Arc45,
	Arc90,
	Arc135,
	Arc180,
	S,
	Crossing,
	Classic,
	Left,
	Right,
	Symmetric,
	Inner,
	Outer,
	ThreeWay,
	Slip,
};

enum class AlignmentWay : uint8_t {
	Rail,
	Road,
	Tram,
};

/** Heading 0 follows +X. Each increment turns 45 degrees towards +Y.
 * Grade is the signed number of tiles per level. Zero means level track. */
struct AlignmentSpec {
	TileIndex tile = INVALID_TILE;
	uint32_t previous = 0;
	uint32_t block = 0;
	int32_t z16 = 0;
	uint8_t heading = 0;
	AlignmentShape shape = AlignmentShape::Line;
	uint8_t radius = 2;
	uint16_t length = 5;
	int8_t grade = 0;
	AlignmentWay way = AlignmentWay::Rail;
	bool left = false;
	bool platform = false;
	uint8_t route = 0;
	int16_t rise16 = 0; ///< Fixed endpoint height change for a designed segment.
};

/** XY has eight fractional bits below a vehicle movement unit. Angles use 1024 units per turn. */
struct AlignmentPoint {
	static constexpr int UNIT = 256;
	static constexpr int TILE = UNIT * TILE_SIZE;
	int32_t x, y, z16;
	int angle;
	int grade = 0;
	uint16_t limit = UINT16_MAX;
	uint16_t forward = UINT16_MAX;
	uint16_t backward = UINT16_MAX;

	int X() const { return (this->x + UNIT / 2) / UNIT; }
	int Y() const { return (this->y + UNIT / 2) / UNIT; }
	int Z() const { return this->z16 * static_cast<int>(TILE_HEIGHT) / Z16_LEVEL; }
	TileIndex Tile() const { return TileVirtXY(this->X(), this->Y()); }
	Point Normal() const;
};

using AlignmentPath = std::vector<AlignmentPoint>;

struct TrackAlignment {
	AlignmentSpec spec;
	CompanyID owner;
	uint32_t id;
	std::vector<AlignmentPath> paths{};
	std::map<TileIndex, std::pair<int, int>> heights{};
	const AlignmentPath &Active() const { return this->paths[this->spec.route]; }
	int low = 0;
	int high = 0;
	bool InLevel(int z16) const { return z16 >= this->low && z16 <= this->high; }
	bool IsConcentricWith(const TrackAlignment &other) const;
	uint32_t Samples() const;
};

uint16_t CurveSpeed(uint radius);
uint8_t AlignmentRouteCount(AlignmentShape shape);

class AlignmentMap {
	std::map<uint32_t, TrackAlignment> pieces;
	std::unordered_map<TileIndex, std::vector<uint32_t>> by_tile;
	std::unordered_map<uint32_t, uint32_t> by_block;
	uint32_t next_id = 1;
	uint32_t samples = 0;

	void Erase(uint32_t id);

public:
	static constexpr uint32_t MAX_SAMPLES = 1U << 21;
	static constexpr uint32_t MAX_PIECES = 65536;
	const auto &Pieces() const { return this->pieces; }
	uint32_t NextID() const { return this->next_id; }
	const TrackAlignment *Get(uint32_t id) const;
	const TrackAlignment *Block(uint32_t id) const;
	std::span<const uint32_t> At(TileIndex tile) const;
	bool Obstructs(TileIndex tile, int z16) const;
	CommandCost Plan(TrackAlignment &piece, bool loading = false, const AlignmentMap *world = nullptr, std::span<const uint32_t> replace = {}, TileIndex *collision = nullptr) const;
	bool CanReplace(CompanyID owner, std::span<const uint32_t> ids, const AlignmentMap &plan) const;
	void InstallDesign(std::span<const uint32_t> ids, AlignmentMap plan, const std::map<uint32_t, uint32_t> &retained);
	void Insert(TrackAlignment piece);
	bool RestoreNextID(uint32_t id);
	void ChangeOwner(Owner from, Owner to);
	void RemoveBlock(uint32_t block);
	friend CommandCost CmdRemoveAlignment(DoCommandFlags, TileIndex, uint32_t);
	friend CommandCost CmdSetAlignmentRoute(DoCommandFlags, TileIndex, uint32_t, uint8_t);
};

extern AlignmentMap _alignments;
const AlignmentPoint *TrainAlignmentPoint(const Train *part);
bool AdvanceOnAlignment(Train *part, int x, int y);
int AlignmentSpeed(const Train *part);
int64_t AlignmentResistance(const Train *train);
uint AlignmentTunnelLength(TileIndex portal, uint ordinary);
Direction AlignmentDirection(const Train *part);

#endif /* ALIGNMENT_H */
