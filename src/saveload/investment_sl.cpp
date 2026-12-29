/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file investment_sl.cpp Save the approved quote and progress. Rebuild spatial rights on load. */

#include "../stdafx.h"
#include "saveload.h"
#include "saveload_error.hpp"
#include "../investment.h"
#include "../rail_design.h"
#include "../company_base.h"
#include "../string_func.h"
#include "../safeguards.h"

struct InvestmentChunkHandler : ChunkHandler {
	InvestmentChunkHandler() : ChunkHandler("PROJ", ChunkType::Riff) {}
	using Words = std::vector<uint32_t>;

	bool ShouldSave() const override { return !_investments.empty(); }

	void Save() const override
	{
		Words data{1, _next_investment, static_cast<uint32_t>(_investments.size())};
		auto put = [&](auto v) { data.push_back(static_cast<uint32_t>(v)); };
		auto money = [&](Money v) {put(v.base()>>32);put(v.base()); };
		for (const auto &[id, p] : _investments) {
			put(id);
			put(p.owner.base());
			put(p.revision);
			put(p.width);
			put(p.speed);
			put(p.strategy);
			put(p.level);
			put(p.keep.base());
			put(p.excluded.base());
			put(p.done);
			put(p.visible);
			put(p.automatic);
			put(p.failed);
			put(p.obstacle.base());
			put(p.name.size());
			for (unsigned char ch : p.name) put(ch);
			for (const auto *list : {&p.points, &p.redo}) {
				put(list->size());
				for (auto tile : *list) put(tile.base());
			}
			put(p.stages.size());
			for (const auto &stage : p.stages) {
				put(stage.spec.first.base());
				put(stage.spec.last.base());
				put(stage.spec.Pack());
				put(stage.curve);
				put(stage.corner.base());
				put(stage.built);
				put(stage.locked);
				money(stage.cost);
				money(stage.credit);
				put(stage.terrain.size());
				data.insert(data.end(), stage.terrain.begin(), stage.terrain.end());
			}
		}
		SlSetLength(static_cast<uint32_t>(data.size() * sizeof(uint32_t)));
		SlCopy<VarFileType::U32>(data);
	}

	void Load() const override
	{
		size_t remaining = SlGetFieldLength();
		auto get = [&]() {
			if (remaining < 4) SlErrorCorrupt("Truncated project");
			std::array<uint32_t, 1> word;
			SlCopy<VarFileType::U32>(word);
			remaining -= 4;
			return word[0];
		};
		auto boolean = [&]() {
			uint32_t n = get();
			if (n > 1) SlErrorCorrupt("Invalid project flag");
			return n != 0;
		};
		auto tile = [&](bool optional = false) {
			auto t = TileIndex(get());
			if ((!optional || t != INVALID_TILE) && !IsValidTile(t)) SlErrorCorrupt("Invalid project tile");
			return t;
		};
		auto money = [&]() {
			uint32_t high = get();
			if (high > INT32_MAX) SlErrorCorrupt("Invalid project price");
			return Money((static_cast<int64_t>(high) << 32) + get());
		};
		if (get() != 1 || this->ShouldSave()) SlErrorCorrupt("Invalid project version");
		_next_investment = get();
		const uint count = get();
		if (count == 0 || count > Investment::MAX_PROJECTS) SlErrorCorrupt("Invalid project count");
		for (uint n = 0; n < count; ++n) {
			const auto id = get();
			const auto owner = get();
			if (!id || id >= _next_investment || _investments.contains(id) || owner >= MAX_COMPANIES) SlErrorCorrupt("Invalid project identity");
			Investment p{id, CompanyID(static_cast<uint8_t>(owner))};
			p.revision = get();
			p.width = get();
			p.speed = get();
			const auto strategy = get();
			const auto level = get();
			p.keep = get();
			if (!Company::IsValidID(p.owner) || p.width < 1 || p.width > 8 || (p.speed != 100 && p.speed != 160 && p.speed != 200) || strategy >= to_underlying(RouteStrategy::End) || level > 3 || p.keep > 1000000000) SlErrorCorrupt("Invalid project settings");
			p.strategy = static_cast<RouteStrategy>(strategy);
			p.level = level;
			p.excluded = tile(true);
			p.done = get();
			p.visible = boolean();
			p.automatic = boolean();
			p.failed = boolean();
			p.obstacle = tile(true);
			const auto length = get();
			if (!length || length > 64) SlErrorCorrupt("Invalid project name");
			for (uint i = 0; i < length; ++i) {
				auto ch = get();
				if (!ch || ch > 255) SlErrorCorrupt("Invalid project character");
				p.name.push_back(static_cast<char>(ch));
			}
			if (!StrValid({p.name.c_str(), p.name.size() + 1})) SlErrorCorrupt("Invalid project name");
			for (auto *list : {&p.points, &p.redo}) {
				const auto size = get();
				if (size > Investment::MAX_POINTS) SlErrorCorrupt("Invalid route size");
				for (uint i = 0; i < size; ++i) list->push_back(tile());
			}
			const uint stages = get();
			if (p.points.size() + p.redo.size() > Investment::MAX_POINTS || stages > 2 * Investment::MAX_POINTS || p.done > stages || (stages && p.points.size() < 2) || (p.automatic && (p.failed || p.done == stages))) SlErrorCorrupt("Invalid project progress");
			uint distance = 0;
			std::set<TileIndex> sites;
			for (uint i = 0; i < stages; ++i) {
				auto first = tile();
				auto last = tile();
				auto bits = get();
				auto spec = CorridorSpec::Unpack(first, last, bits);
				const auto curve = get();
				ConstructionStage s{spec};
				s.corner = tile(true);
				s.built = get();
				s.locked = boolean();
				s.cost = money();
				s.credit = money();
				Corridor c{spec, p.owner};
				if (spec.in != p.width || spec.out != p.width || spec.road || spec.loop || spec.signals || spec.Pack() != bits || !c.Layout() || (s.built != 0) != (i < p.done) || s.credit > s.cost || s.cost == 0) SlErrorCorrupt("Invalid project stage");
				if (s.corner == INVALID_TILE) {
					if (curve != to_underlying(Track::Invalid)) SlErrorCorrupt("Unexpected bend");
				} else {
					if (curve < to_underlying(Track::Upper) || curve >= to_underlying(Track::End) || spec.level != 0 || p.width != 1 || !sites.insert(s.corner).second) SlErrorCorrupt("Invalid project bend");
					s.curve = static_cast<Track>(curve);
				}
				for (const auto &[t, mask] : c.tracks)
					if (!IsValidTile(t) || !sites.insert(t).second) SlErrorCorrupt("Duplicate project site");
				const auto size = get();
				distance += s.Length();
				if (distance > Investment::MAX_LENGTH || size != c.tracks.size() + (s.corner != INVALID_TILE)) SlErrorCorrupt("Invalid site count");
				for (uint j = 0; j < size; ++j) s.terrain.push_back(get());
				p.stages.push_back(std::move(s));
			}
			_investments.emplace(id, std::move(p));
		}
		if (remaining != 0) SlErrorCorrupt("Trailing project data");
		IndexReservations();
	}
};

/** Keep the placed template version in the save, independent of the player's library. */
struct RailDesignChunkHandler : ChunkHandler {
	RailDesignChunkHandler() : ChunkHandler("DSGN", ChunkType::Riff) {}
	bool ShouldSave() const override { return !_rail_projects.empty(); }

	void Save() const override
	{
		std::vector<uint32_t> data{1, _next_rail_project, static_cast<uint32_t>(_rail_projects.size())};
		for (const auto &[id, p] : _rail_projects) {
			auto layout = p.layout.Pack();
			data.insert(data.end(), {id, p.owner.base(), p.revision, static_cast<uint32_t>(p.paid.base() >> 32), static_cast<uint32_t>(p.paid.base()), static_cast<uint32_t>(layout.size())});
			data.insert(data.end(), layout.begin(), layout.end());
			data.push_back(static_cast<uint32_t>(p.installed.size()));
			data.insert(data.end(), p.installed.begin(), p.installed.end());
		}
		SlSetLength(static_cast<uint32_t>(data.size() * sizeof(uint32_t)));
		SlCopy<VarFileType::U32>(data);
	}

	void Load() const override
	{
		const auto bytes = SlGetFieldLength();
		if (this->ShouldSave() || bytes % 4 != 0 || bytes > Investment::MAX_PROJECTS * 600 * 4) SlErrorCorrupt("Invalid design chunk size");
		std::vector<uint32_t> data(bytes / 4);
		SlCopy<VarFileType::U32>(data);
		size_t pos = 0;
		auto get = [&]() {
			if (pos >= data.size()) SlErrorCorrupt("Truncated design");
			return data[pos++];
		};
		if (get() != 1) SlErrorCorrupt("Unknown design format");
		_next_rail_project = get();
		const uint count = get();
		if (!count || count > Investment::MAX_PROJECTS) SlErrorCorrupt("Invalid design count");
		std::set<uint32_t> used;
		for (uint n = 0; n < count; ++n) {
			const auto id = get();
			const auto owner = get();
			if (!id || id >= _next_rail_project || _rail_projects.contains(id) || owner >= MAX_COMPANIES) SlErrorCorrupt("Invalid design ID");
			RailProject p{id, CompanyID(static_cast<uint8_t>(owner))};
			p.revision = get();
			const auto high = get();
			if (!Company::IsValidID(p.owner) || high > INT32_MAX) SlErrorCorrupt("Invalid design owner or cost");
			p.paid = Money((static_cast<int64_t>(high) << 32) + get());
			const auto size = get();
			if (size > data.size() - pos) SlErrorCorrupt("Invalid design size");
			auto layout = RailLayout::Unpack(std::span(data).subspan(pos, size));
			if (!layout || !IsValidTile(layout->anchor)) SlErrorCorrupt("Invalid rail design");
			p.layout = std::move(*layout);
			pos += size;
			const auto pieces = get();
			if (pieces && pieces != p.layout.tracks * p.layout.legs.size()) SlErrorCorrupt("Invalid design track count");
			for (uint i = 0; i < pieces; ++i) {
				const auto key = get();
				auto *track = _alignments.Get(key);
				uint32_t previous = i % p.layout.legs.size() == 0 ? 0 : p.installed.back();
				if (track == nullptr || track->owner != p.owner || track->spec.previous != previous || track->spec.block || track->spec.platform || track->spec.way != AlignmentWay::Rail || !used.insert(key).second) SlErrorCorrupt("Invalid design track reference");
				p.installed.push_back(key);
			}
			_rail_projects.emplace(id, std::move(p));
		}
		if (pos != data.size()) SlErrorCorrupt("Trailing design data");
	}
};

static const RailDesignChunkHandler DSGN;
static const InvestmentChunkHandler PROJ;
static const ChunkHandlerRef investment_chunks[] = {PROJ, DSGN};
extern const ChunkHandlerTable _investment_chunk_handlers(investment_chunks);
