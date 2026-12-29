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
#include "../urban_rail.h"
#include "../corridor.h"
#include "../rail_map.h"
#include "../company_base.h"
#include "../station_base.h"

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
		const bool profiles = std::ranges::any_of(pieces, [](const auto &item) { return item.second.spec.rise16 != 0; });
		Header header{profiles ? 2U : VERSION, _alignments.NextID(), static_cast<uint32_t>(pieces.size()), static_cast<uint32_t>(cars.size())};
		SlSetLength(static_cast<uint32_t>(sizeof(Header) + pieces.size() * (sizeof(Record) + (profiles ? 4 : 0)) + cars.size() * sizeof(Cursor)));
		SlCopy<VarFileType::U32>(header);
		for (const auto &[id, piece] : pieces) {
			const auto &s = piece.spec;
			Record record{id, piece.owner.base(), s.tile.base(), s.previous, s.block, std::bit_cast<uint32_t>(s.z16), s.heading,
				to_underlying(s.shape), s.radius, s.length, std::bit_cast<uint32_t>(static_cast<int32_t>(s.grade)), to_underlying(s.way), s.left, s.platform, s.route};
			SlCopy<VarFileType::U32>(record);
			if (profiles) {
				std::array<uint32_t, 1> rise{static_cast<uint32_t>(s.rise16)};
				SlCopy<VarFileType::U32>(rise);
			}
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
		if ((version != VERSION && version != 2) || count == 0 || count > AlignmentMap::MAX_PIECES || cars > Vehicle::GetPoolSize()) SlErrorCorrupt("Invalid alignment header");
		if (length != sizeof(Header) + count * (sizeof(Record) + (version == 2 ? 4 : 0)) + cars * sizeof(Cursor)) SlErrorCorrupt("Invalid alignment length");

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
			if (version == 2) {
				std::array<uint32_t, 1> rise;
				SlCopy<VarFileType::U32>(rise);
				int delta = std::bit_cast<int32_t>(rise[0]);
				if (delta < INT16_MIN || delta > INT16_MAX) SlErrorCorrupt("Invalid endpoint height");
				spec.rise16 = delta;
			}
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
/** Station IDs link the underground levels to the common station cargo and order lists. */
struct URSTChunkHandler : ChunkHandler {
	URSTChunkHandler() : ChunkHandler("URST", ChunkType::Riff) {}

	using Header = std::array<uint32_t, 2>;
	using Stop = std::array<uint32_t, 15>;
	using Booking = std::array<uint32_t, 10>;
	using Line = std::array<uint32_t, 8>;
	static constexpr uint32_t VERSION = 2;
	static constexpr uint32_t TRANSIT = 4; ///< Only valid with both sectors and no stop state.

	bool ShouldSave() const override
	{
		return !_urban_stations.empty();
	}

	void Save() const override
	{
		size_t length = sizeof(Header);
		for (const auto &[id, h] : _urban_stations) {
			length += sizeof(Stop) + h.entrances.size() * sizeof(uint32_t) + h.requests.size() * sizeof(Booking) + h.lines.size() * sizeof(Line);
		}
		SlSetLength(static_cast<uint32_t>(length));
		const bool transit = std::ranges::any_of(_urban_stations, [](const auto &item) {
			return std::ranges::any_of(item.second.requests, [](const auto &pair) { return pair.second.sectors == 3 && pair.second.length > 2 * UrbanStation::HALF; });
		});
		Header header{transit ? VERSION : 1, static_cast<uint32_t>(_urban_stations.size())};
		SlCopy<VarFileType::U32>(header);
		for (const auto &[id, h] : _urban_stations) {
			Stop stop{id, h.station.base(), h.signals, h.group, h.running, h.progress, h.pause, h.next_line, h.transfers, h.onboard, h.terminal, h.hold,
				static_cast<uint32_t>(h.entrances.size()), static_cast<uint32_t>(h.requests.size()), static_cast<uint32_t>(h.lines.size())};
			SlCopy<VarFileType::U32>(stop);
			for (auto tile : h.entrances) {
				std::array<uint32_t, 1> entrance{tile.base()};
				SlCopy<VarFileType::U32>(entrance);
			}
			for (const auto &[key, r] : h.requests) {
				Booking record{key, r.length, r.forward, r.group, r.priority, r.wait, r.sectors | (r.sectors && r.length > 2 * UrbanStation::HALF ? TRANSIT : 0), r.dwell, r.arrived, r.departed};
				SlCopy<VarFileType::U32>(record);
			}
			for (const auto &l : h.lines) {
				Line record{l.type, l.fleet, l.interval, l.delay, l.trips, l.phase, l.node, l.short_turn};
				SlCopy<VarFileType::U32>(record);
			}
		}
	}

	void Load() const override
	{
		size_t remaining = SlGetFieldLength();
		auto read = [&remaining](auto &record) {
			if (remaining < sizeof(record)) SlErrorCorrupt("Truncated underground station");
			remaining -= sizeof(record);
			SlCopy<VarFileType::U32>(record);
		};
		Header header;
		read(header);
		if (this->ShouldSave() || (header[0] != 1 && header[0] != VERSION) || header[1] == 0 || header[1] > _underground_rail.Sections().size()) SlErrorCorrupt("Invalid station header");
		for (uint32_t i = 0; i < header[1]; ++i) {
			Stop stop;
			read(stop);
			const auto &[id, station, signals, group, running, progress, pause, next, transfers, onboard, terminal, hold, entrances, requests, lines] = stop;
			const auto *section = _underground_rail.Get(id);
			if (section == nullptr || UrbanAt(id) != nullptr || station >= Station::GetPoolSize()) SlErrorCorrupt("Unknown station section");
			Station *st = Station::GetIfValid(StationID(station));
			UrbanStation h{id, StationID(station), signals != 0, group};
			if (st == nullptr || st->owner != section->owner || st->train_station.tile != h.Centre() || !st->facilities.Test(StationFacility::Train) ||
					!h.ValidPlatform(_alignments.Block(id))) SlErrorCorrupt("Invalid underground platform");
			if (signals > 1 || terminal > 1 || (terminal && !section->portals) || hold > 1 || (hold && section->portals) || entrances > 4 || requests > Vehicle::GetPoolSize() || lines > UrbanStation::MAX_LINES ||
					(section->portals ? lines != 0 : requests != 0)) SlErrorCorrupt("Invalid station counts");
			if (onboard > 80 || (running == 0 && onboard != 0) || running > lines || next >= std::max(1U, lines) || pause > 74 || (running == 0 && (progress != 0 || pause != 0))) SlErrorCorrupt("Invalid metro state");
			h.running = running;
			h.progress = progress;
			h.pause = pause;
			h.next_line = next;
			h.transfers = transfers;
			h.onboard = onboard;
			h.terminal = terminal != 0;
			h.hold = hold != 0;
			for (uint32_t j = 0; j < entrances; ++j) {
				std::array<uint32_t, 1> record;
				read(record);
				TileIndex tile(record[0]);
				if (!IsValidTile(tile) || DistanceMax(h.Centre(), tile) > 5 || std::ranges::find(h.entrances, tile) != h.entrances.end()) SlErrorCorrupt("Invalid entrance");
				h.entrances.push_back(tile);
			}
			for (uint32_t j = 0; j < requests; ++j) {
				Booking b;
				read(b);
				const auto &[key, length, direction, train_group, priority, wait, bits, dwell, arrived, departed] = b;
				const bool transit = header[0] == VERSION && bits == (TRANSIT | 3);
				const auto mask = transit ? 3U : bits;
				if (transit && (!section->portals || h.terminal || length <= 2 * UrbanStation::HALF || dwell || arrived || departed)) SlErrorCorrupt("Invalid transit");
				const auto *t = Train::GetIfValid(VehicleID(key));
				if (t == nullptr || !t->IsFrontEngine() || t->owner != section->owner || h.requests.contains(key) ||
						length == 0 || direction > 1 || priority < 1 || priority > 5 || mask > 3 || h.Occupant(mask) != nullptr ||
						dwell > UrbanStation::DWELL || arrived > 1 || departed > arrived || (arrived && mask == 0) || (dwell && (!arrived || departed)) ||
						(mask && !transit && length > (mask == 3 ? 2 : 1) * UrbanStation::HALF)) SlErrorCorrupt("Invalid platform reservation");
				h.requests.emplace(key, PlatformRequest{key, length, direction != 0, train_group, priority, wait, mask, dwell, arrived != 0, departed != 0});
			}
			for (uint32_t j = 0; j < lines; ++j) {
				Line l;
				read(l);
				const auto &[type, fleet, interval, delay, trips, phase, node, turn] = l;
				if (type > 2 || fleet < 1 || fleet > 3 || interval < 74 || interval > 1480 || delay > 1480 || node > 4 || phase >= 240 || turn > 1 ||
						(running == j + 1 && progress >= h.Span() * (turn ? 1 : 2))) SlErrorCorrupt("Invalid metro line");
				h.lines.push_back({type, fleet, interval, delay, trips, phase, node, turn != 0});
			}
			_urban_stations.emplace(id, std::move(h));
			RestoreUrbanSpread(*st);
		}
		if (remaining != 0) SlErrorCorrupt("Extra station data");
	}
};

/** Save the cross section, original cost and actual support positions. Rebuild all track masks. */
struct MainLineChunkHandler : ChunkHandler {
	MainLineChunkHandler() : ChunkHandler("MAIN", ChunkType::Riff) {}

	using Section = std::array<uint32_t, 12>;
	using Lift = std::array<uint32_t, 5>;
	using Header = std::array<uint32_t, 4>;
	bool ShouldSave() const override { return !_corridors.sections.empty() || !_lift_bridges.empty(); }

	void Save() const override
	{
		size_t length = sizeof(Header) + _corridors.sections.size() * sizeof(Section) + _lift_bridges.size() * sizeof(Lift);
		for (const auto &[id, c] : _corridors.sections) length += c.piers.size() * sizeof(uint32_t);
		SlSetLength(static_cast<uint32_t>(length));
		Header h{1, _corridors.next, static_cast<uint32_t>(_corridors.sections.size()), static_cast<uint32_t>(_lift_bridges.size())};
		SlCopy<VarFileType::U32>(h);
		for (const auto &[id, c] : _corridors.sections) {
			Section record{id, c.owner.base(), c.spec.first.base(), c.spec.last.base(), c.spec.Pack(), c.lines, c.tunnel, static_cast<uint32_t>(c.piers.size()),
				static_cast<uint32_t>(c.track_cost.base() >> 32), static_cast<uint32_t>(c.track_cost.base()), static_cast<uint32_t>(c.civil_cost.base() >> 32), static_cast<uint32_t>(c.civil_cost.base())};
			SlCopy<VarFileType::U32>(record);
			for (auto pier : c.piers) {
				std::array<uint32_t, 1> position{pier};
				SlCopy<VarFileType::U32>(position);
			}
		}
		for (const auto &[tile, lift] : _lift_bridges) {
			Lift record{tile.base(), lift.north.base(), lift.south.base(), to_underlying(lift.phase), lift.ticks};
			SlCopy<VarFileType::U32>(record);
		}
	}

	void Load() const override
	{
		size_t left = SlGetFieldLength();
		auto read = [&left](auto &record) {
			if (left < sizeof(record)) SlErrorCorrupt("Truncated main line");
			left -= sizeof(record);
			SlCopy<VarFileType::U32>(record);
		};
		Header h;
		read(h);
		if (h[0] != 1 || this->ShouldSave() || (h[2] == 0 && h[3] == 0) || h[2] > CorridorMap::MAX_CELLS || h[3] > Map::Size()) SlErrorCorrupt("Invalid main line header");
		for (uint i = 0; i < h[2]; ++i) {
			Section a;
			read(a);
			const auto &[id, owner, first, last, bits, lines, tunnel, piers, th, tl, ch, cl] = a;
			if (id < _corridors.next || id >= h[1] || owner >= MAX_COMPANIES || lines > 255 || th > INT32_MAX || ch > INT32_MAX) SlErrorCorrupt("Invalid main line reference");
			const auto spec = CorridorSpec::Unpack(TileIndex(first), TileIndex(last), bits);
			Corridor c{spec, CompanyID(static_cast<uint8_t>(owner)), id, lines};
			if (!Company::IsValidID(c.owner) || bits != spec.Pack() || !c.Layout() || c.tracks.size() > CorridorMap::MAX_CELLS - _corridors.cells ||
					(spec.level < 0) != (tunnel != 0) || (spec.level > 0) != (piers >= 2) || piers == 1 || piers > spec.Length()) SlErrorCorrupt("Invalid cross section");
			for (const auto &[tile, tracks] : c.tracks) {
				if (!IsValidTile(tile)) SlErrorCorrupt("Invalid track position");
				const int z = spec.Height16(tile);
				if (CorridorOccupied(tile, z, z)) SlErrorCorrupt("Overlapping main lines");
				if (spec.level == 0 && !MatchesSurfaceTrack(tile, c.owner, tracks)) SlErrorCorrupt("Missing surface track");
			}
			c.tunnel = tunnel;
			if (tunnel != 0) {
				for (uint j = 0; j < spec.Width(); ++j) {
					const auto *block = _underground_rail.Get(tunnel + j);
					if (block == nullptr || block->owner != c.owner || block->first != spec.At(0, spec.Offset(j)) || block->last != spec.At(spec.Length() - 1, spec.Offset(j)) || block->z16 != spec.level * Z16_LEVEL) SlErrorCorrupt("Missing tunnel");
				}
			}
			c.track_cost = (static_cast<int64_t>(th) << 32) + tl;
			c.civil_cost = (static_cast<int64_t>(ch) << 32) + cl;
			for (uint j = 0; j < piers; ++j) {
				std::array<uint32_t, 1> position;
				read(position);
				const auto p = position[0];
				if (p >= spec.Length() || (j == 0 ? p != 0 : p <= c.piers.back() || p - c.piers.back() > spec.span) || (j + 1 == piers && p + 1 != spec.Length())) SlErrorCorrupt("Invalid pier");
				c.piers.push_back(p);
			}
			_corridors.Insert(std::move(c));
		}
		if (h[1] < _corridors.next) SlErrorCorrupt("Invalid next main line");
		_corridors.next = h[1];
		std::set<TileIndex> bridges;
		for (uint i = 0; i < h[3]; ++i) {
			Lift a;
			read(a);
			LiftBridge lift{TileIndex(a[0]), TileIndex(a[1]), TileIndex(a[2]), static_cast<LiftPhase>(a[3]), a[4]};
			if (!lift.Valid() || !bridges.insert(lift.north).second || a[3] > to_underlying(LiftPhase::Closing) || (lift.phase >= LiftPhase::Opening) != (lift.ticks != 0) || lift.ticks > LiftBridge::LIFT_TICKS) SlErrorCorrupt("Invalid lift span");
			_lift_bridges.emplace(lift.tile, lift);
		}
		if (left != 0) SlErrorCorrupt("Extra main line data");
	}
};

static const MainLineChunkHandler MAIN;
static const URSTChunkHandler URST;
static const URAIChunkHandler URAI;
static const ChunkHandlerRef underground_chunk_handlers[] = {URAI, GEO2, URST, MAIN};
extern const ChunkHandlerTable _underground_chunk_handlers(underground_chunk_handlers);
