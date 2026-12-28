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

static const URAIChunkHandler URAI;
static const ChunkHandlerRef underground_chunk_handlers[] = {URAI};
extern const ChunkHandlerTable _underground_chunk_handlers(underground_chunk_handlers);
