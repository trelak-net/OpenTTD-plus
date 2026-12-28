/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground_sl.cpp Optional versioned underground rail data. */

#include "../stdafx.h"

#include "saveload.h"
#include "saveload_error.hpp"
#include "../underground.h"
#include "../alignment.h"
#include "../train.h"

#include "../safeguards.h"

struct URAIChunkHandler : ChunkHandler {
	URAIChunkHandler() : ChunkHandler("URAI", ChunkType::Riff) {}

	static constexpr uint32_t VERSION = 2;
	using Header = std::array<uint32_t, 3>;
	using Record = std::array<uint32_t, 5>;

	bool ShouldSave() const override
	{
		return !_underground_rail.Sections().empty();
	}

	void Save() const override
	{
		const auto &sections = _underground_rail.Sections();
		const bool portals = _underground_rail.HasPortals();
		Header header{portals ? VERSION : 1, _underground_rail.NextID(), static_cast<uint32_t>(sections.size())};
		SlSetLength(static_cast<uint32_t>(sizeof(Header) + sections.size() * (sizeof(Record) + (portals ? sizeof(uint32_t) : 0))));
		SlCopy<VarFileType::U32>(header);
		for (const auto &[id, section] : sections) {
			Record record{id, section.first.base(), section.last.base(), std::bit_cast<uint32_t>(section.z16), section.owner.base()};
			SlCopy<VarFileType::U32>(record);
			if (portals) {
				std::array<uint32_t, 1> connected{section.portals};
				SlCopy<VarFileType::U32>(connected);
			}
		}
	}

	void Load() const override
	{
		const size_t length = SlGetFieldLength();
		if (length < sizeof(Header) || this->ShouldSave()) SlErrorCorrupt("Invalid or duplicate URAI chunk");
		Header header;
		SlCopy<VarFileType::U32>(header);
		const auto &[version, next_id, count] = header;
		if (version != 1 && version != VERSION) SlErrorCorrupt("Unsupported underground rail version");
		const size_t record_size = sizeof(Record) + (version == VERSION ? sizeof(uint32_t) : 0);
		if (count == 0 || count > UndergroundRailMap::MAX_SECTIONS || length != sizeof(Header) + count * record_size) {
			SlErrorCorrupt("Invalid underground rail record count");
		}

		UndergroundRailMap map;
		for (uint32_t i = 0; i < count; ++i) {
			Record record;
			SlCopy<VarFileType::U32>(record);
			const auto &[id, first, last, z16, owner] = record;
			if (owner >= MAX_COMPANIES || !map.Restore({id, TileIndex(first), TileIndex(last), std::bit_cast<int32_t>(z16), CompanyID(static_cast<uint8_t>(owner))})) {
				SlErrorCorrupt("Invalid underground rail section");
			}
			if (version == VERSION) {
				std::array<uint32_t, 1> connected;
				SlCopy<VarFileType::U32>(connected);
				if (connected[0] > 1 || (connected[0] == 1 && !map.Connect(id))) SlErrorCorrupt("Invalid underground rail portals");
			}
		}
		if (!map.RestoreNextID(next_id)) SlErrorCorrupt("Invalid next underground rail ID");
		_underground_rail = std::move(map);
	}
};

/** Save the construction inputs and car distances. Rebuild the samples and index on load. */
struct GEO2ChunkHandler : ChunkHandler {
	GEO2ChunkHandler() : ChunkHandler("GEO2", ChunkType::Riff) {}

	using Header = std::array<uint32_t, 4>;
	using Record = std::array<uint32_t, 15>;
	using Cursor = std::array<uint32_t, 2>;
	static constexpr uint32_t VERSION = 1;

	bool ShouldSave() const override
	{
		return !_alignments.Pieces().empty();
	}

	void Save() const override
	{
		std::vector<Cursor> cars;
		for (const Train *part : Train::Iterate()) {
			if (part->alignment_step != 0) cars.push_back({part->index.base(), part->alignment_step});
		}
		const auto &pieces = _alignments.Pieces();
		Header header{VERSION, _alignments.NextID(), static_cast<uint32_t>(pieces.size()), static_cast<uint32_t>(cars.size())};
		SlSetLength(static_cast<uint32_t>(sizeof(Header) + pieces.size() * sizeof(Record) + cars.size() * sizeof(Cursor)));
		SlCopy<VarFileType::U32>(header);
		for (const auto &[id, piece] : pieces) {
			const auto &s = piece.spec;
			Record record{id, piece.owner.base(), s.tile.base(), s.previous, s.block, std::bit_cast<uint32_t>(s.z16), s.heading,
				to_underlying(s.shape), s.radius, s.length, std::bit_cast<uint32_t>(static_cast<int32_t>(s.grade)), to_underlying(s.way), s.left, s.platform, s.route};
			SlCopy<VarFileType::U32>(record);
		}
		for (auto &car : cars) SlCopy<VarFileType::U32>(car);
	}

	void Load() const override
	{
		const auto length = SlGetFieldLength();
		if (length < sizeof(Header) || this->ShouldSave()) SlErrorCorrupt("Invalid or duplicate GEO2 chunk");
		Header header;
		SlCopy<VarFileType::U32>(header);
		const auto &[version, next, count, cars] = header;
		if (version != VERSION || count == 0 || count > AlignmentMap::MAX_PIECES || cars > Vehicle::GetPoolSize()) SlErrorCorrupt("Invalid alignment header");
		if (length != sizeof(Header) + count * sizeof(Record) + cars * sizeof(Cursor)) SlErrorCorrupt("Invalid alignment length");

		AlignmentMap map;
		for (uint32_t i = 0; i < count; ++i) {
			Record record;
			SlCopy<VarFileType::U32>(record);
			const auto &[id, owner, tile, prev, block, z, heading, shape, radius, span, slope, way, left, platform, route] = record;
			int32_t grade = std::bit_cast<int32_t>(slope);
			if (owner >= MAX_COMPANIES || heading >= 8 || shape > to_underlying(AlignmentShape::Slip) || radius > 32 || span > 512) SlErrorCorrupt("Invalid alignment geometry");
			if (grade < -16 || grade > 16 || way > to_underlying(AlignmentWay::Tram) || left > 1 || platform > 1 || route > 2) SlErrorCorrupt("Invalid alignment options");
			AlignmentSpec spec{TileIndex(tile), prev, block, std::bit_cast<int32_t>(z), static_cast<uint8_t>(heading), static_cast<AlignmentShape>(shape), static_cast<uint8_t>(radius),
				static_cast<uint16_t>(span), static_cast<int8_t>(grade), static_cast<AlignmentWay>(way), left != 0, platform != 0, static_cast<uint8_t>(route)};
			TrackAlignment piece{spec, CompanyID(static_cast<uint8_t>(owner)), id};
			if (map.Plan(piece, true).Failed()) SlErrorCorrupt("Invalid alignment");
			map.Insert(std::move(piece));
		}
		if (!map.RestoreNextID(next)) SlErrorCorrupt("Invalid next alignment ID");
		_alignments = std::move(map);
		for (uint32_t i = 0; i < cars; ++i) {
			Cursor cursor;
			SlCopy<VarFileType::U32>(cursor);
			Train *part = Train::GetIfValid(VehicleID(cursor[0]));
			if (part == nullptr || part->alignment_step != 0 || part->track != Track::Wormhole || !part->vehstatus.Test(VehState::Hidden)) SlErrorCorrupt("Invalid car on alignment");
			part->alignment_step = cursor[1];
			const auto *p = TrainAlignmentPoint(part);
			if (p == nullptr || p->X() != part->x_pos || p->Y() != part->y_pos || p->Z() != part->z_pos) SlErrorCorrupt("Invalid car distance");
		}
		/* Cars on the two ramps use ordinary movement. Between the endpoints every car needs a distance. */
		for (const Train *part : Train::Iterate()) {
			if (part->alignment_step != 0 || part->track != Track::Wormhole) continue;
			const auto *block = _underground_rail.AtPortal(part->tile);
			if (block == nullptr || _alignments.Block(block->id) == nullptr) continue;
			const int pos = block->AlongX() ? part->x_pos : part->y_pos;
			const int first = (block->AlongX() ? TileX(block->first) : TileY(block->first)) * TILE_SIZE + TILE_SIZE / 2;
			const int last = first + (block->Length() - 1) * TILE_SIZE;
			if (pos >= first && pos <= last) SlErrorCorrupt("Missing car distance");
		}
	}
};

static const GEO2ChunkHandler GEO2;
static const URAIChunkHandler URAI;
static const ChunkHandlerRef underground_chunk_handlers[] = {URAI, GEO2};
extern const ChunkHandlerTable _underground_chunk_handlers(underground_chunk_handlers);
