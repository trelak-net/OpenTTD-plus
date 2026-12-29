/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_design.cpp Profile editing, track templates and atomic construction. */

#include "stdafx.h"
#include <charconv>
#include <filesystem>
#include <fstream>
#include <ranges>
#include "3rdparty/fmt/ranges.h"
#include "command_func.h"
#include "rail_design.h"
#include "investment.h"
#include "bridge_map.h"
#include "company_base.h"
#include "company_func.h"
#include "gfx_func.h"
#include "landscape.h"
#include "rail.h"
#include "window_func.h"

#include "table/strings.h"
#include "safeguards.h"

std::map<uint32_t, RailProject> _rail_projects;
uint32_t _next_rail_project = 1;
using Shape = AlignmentShape;

bool RailLayout::Valid() const
{
	if (this->tracks < 1 || this->tracks > 8 || this->heading >= 8 || this->spacing < 1 || this->spacing > 9 || this->slot > SLOTS || (this->slot == 0) != (this->version == 0)) return false;
	if (this->legs.empty() || this->legs.size() > MAX_LEGS || this->z < UNDERGROUND_MIN_Z || this->z > 4096) return false;
	for (const auto &leg : this->legs) {
		if (leg.length < 1 || leg.length > 512 || leg.radius < 2 || leg.radius > 32 || leg.shape > Shape::Slip) return false;
		for (int h : leg.heights)
			if (h < -4096 || h > 4096) return false;
	}
	return true;
}

void RailLayout::Reflect(bool x)
{
	this->heading = ((x ? 4 : 8) + 8 - this->heading) % 8;
	this->mirror = !this->mirror;
}

bool RailLayout::SetHeight(uint leg, uint lane, int height)
{
	if (leg >= this->legs.size() || this->legs[leg].locked || lane > this->tracks || height < -4096 || height > 4096) return false;
	auto &levels = this->legs[leg].heights;
	if (lane == 0)
		levels.fill(height);
	else
		levels[lane - 1] = height;
	return true;
}

bool RailLayout::Split(uint index)
{
	if (index >= this->legs.size() || this->legs.size() >= MAX_LEGS) return false;
	auto half = this->legs[index];
	if (half.locked || half.shape != Shape::Line || half.length < 2) return false;
	half.length /= 2;
	for (uint i = 0; i < 8; i++) {
		int start = index == 0 ? 0 : this->legs[index - 1].heights[i];
		half.heights[i] = start + (half.heights[i] - start) * half.length / this->legs[index].length;
	}
	this->legs[index].length -= half.length;
	this->legs.insert(this->legs.begin() + index, half);
	return true;
}

bool RailLayout::Merge(uint index)
{
	if (this->legs.size() < 2 || index >= this->legs.size()) return false;
	if (index == this->legs.size() - 1) --index;
	const auto &leg = this->legs[index];
	auto &next = this->legs[index + 1];
	if (leg.locked || next.locked || leg.shape != Shape::Line || next.shape != Shape::Line || leg.length + next.length > 512) return false;
	next.length += leg.length;
	this->legs.erase(this->legs.begin() + index);
	return true;
}

bool RailLayout::Smooth(uint index, uint lane)
{
	if (index >= this->legs.size() || index + 1 >= this->legs.size() || this->legs[index].locked || lane > this->tracks) return false;
	auto &leg = this->legs[index];
	const auto &next = this->legs[index + 1];
	for (uint i = 0; i < 8; i++) {
		if (lane != 0 && lane != i + 1) continue;
		int start = index == 0 ? 0 : this->legs[index - 1].heights[i];
		leg.heights[i] = start + (next.heights[i] - start) * leg.length / (leg.length + next.length);
	}
	return true;
}

bool RailLayout::Modernise()
{
	auto old = *this;
	for (uint i = 0; i < this->legs.size(); ++i) {
		auto &leg = this->legs[i];
		if (leg.locked) continue;
		if (leg.shape == Shape::Classic) leg.shape = leg.left ? Shape::Left : Shape::Right;
		if (leg.shape != Shape::Line) leg.radius = std::min(32, leg.radius + 1);
		if (i + 1 < this->legs.size()) this->Smooth(i, 0);
	}
	return old != *this;
}

bool DesignHistory::Edit(RailLayout next)
{
	if (next == this->layout || !next.Valid()) return false;
	if (this->undo.size() >= 64) this->undo.erase(this->undo.begin());
	this->undo.push_back(this->layout);
	this->layout = std::move(next);
	this->redo.clear();
	return true;
}

bool DesignHistory::Step(bool forward)
{
	auto &from = forward ? this->redo : this->undo;
	if (from.empty()) return false;
	(forward ? this->undo : this->redo).push_back(std::move(this->layout));
	this->layout = std::move(from.back());
	from.pop_back();
	return true;
}

std::vector<uint32_t> RailLayout::Pack() const
{
	std::vector<uint32_t> words{1, this->anchor.base(), static_cast<uint32_t>(this->z), this->heading, this->tracks, this->spacing, this->mirror, this->traffic, this->slot, this->version, static_cast<uint32_t>(this->legs.size())};
	for (const auto &leg : this->legs) {
		words.insert(words.end(), {to_underlying(leg.shape), static_cast<uint32_t>(leg.length), static_cast<uint32_t>(leg.radius), leg.left, leg.locked});
		for (int n : leg.heights) words.push_back(static_cast<uint32_t>(n));
	}
	return words;
}

std::optional<RailLayout> RailLayout::Unpack(std::span<const uint32_t> w)
{
	if (w.size() < 11 || w[0] != 1 || w[6] > 1 || w[7] > 1 || w[10] > MAX_LEGS || w.size() != 11 + 13 * w[10]) return {};
	RailLayout d{TileIndex(w[1]), std::bit_cast<int32_t>(w[2]), w[3], w[4], w[5], w[6] != 0, w[7] != 0, w[8], w[9]};
	for (size_t i = 11; i < w.size(); i += 13) {
		if (w[i] > to_underlying(Shape::Slip) || w[i + 3] > 1 || w[i + 4] > 1) return {};
		auto &leg = d.legs.emplace_back();
		leg.shape = static_cast<Shape>(w[i]);
		leg.length = std::bit_cast<int32_t>(w[i + 1]);
		leg.radius = std::bit_cast<int32_t>(w[i + 2]);
		leg.left = w[i + 3] != 0;
		leg.locked = w[i + 4] != 0;
		for (uint lane = 0; lane < 8; lane++) leg.heights[lane] = std::bit_cast<int32_t>(w[i + 5 + lane]);
	}
	if (!d.Valid()) return {};
	return d;
}

std::string RailLayout::Encode() const
{
	return fmt::format("{}", fmt::join(this->Pack(), ","));
}

std::optional<RailLayout> RailLayout::Decode(std::string_view text)
{
	std::vector<uint32_t> words;
	if (text.empty() || text.size() > 4096 || text.back() == ',') return {};
	while (!text.empty()) {
		uint32_t n = 0;
		const char *end = text.data() + text.size();
		auto [pos, ec] = std::from_chars(text.data(), end, n);
		if (ec != std::errc{} || (pos != end && *pos != ',')) return {};
		words.push_back(n);
		if (pos == end) break;
		text.remove_prefix(pos - text.data() + 1);
	}
	return Unpack(words);
}

/** Convert the bends in a quoted single-track route to tangent quarter circles. */
std::optional<RailLayout> RailLayout::FromInvestment(const Investment &p)
{
	if (p.points.size() < 2 || p.width == 0 || p.width > 8) return {};
	RailLayout d;
	d.anchor = p.points.front();
	d.tracks = p.width;
	if (!IsValidTile(d.anchor)) return {};
	d.z = p.stages.empty() ? GetTileMaxZ(d.anchor) * Z16_LEVEL : p.stages.front().spec.Height16(d.anchor);
	if (!p.stages.empty() && p.width > 1) d.spacing = p.stages.front().spec.Offset(1);
	if (p.stages.empty() && p.level == 2) d.z = 3 * Z16_LEVEL;
	if (p.stages.empty() && p.level == 3) d.z = -Z16_LEVEL;
	for (const auto &stage : p.stages) {
		const auto &s = stage.spec;
		if (s.in != p.width || s.out != p.width || s.loop || s.road || s.level != p.stages.front().spec.level) return {};
		for (uint lane = 0; lane < p.width; ++lane)
			if (s.Offset(lane) != lane * d.spacing) return {};
		bool level = true;
		stage.ForEachSite([&](TileIndex t) { if (s.Height16(t) != d.z) level = false; });
		if (!level) return {};
	}
	std::vector<TileIndex> points{d.anchor};
	if (p.stages.empty())
		points = p.points;
	else
		for (const auto &stage : p.stages) {
			const auto &s = stage.spec;
			const auto last = points.back();
			points.push_back(stage.corner != INVALID_TILE ? stage.corner : DistanceManhattan(last, s.last) > DistanceManhattan(last, s.first) ? s.last
																																			  : s.first);
		}
	uint prev = 0;
	for (uint i = 1; i < points.size(); ++i) {
		auto a = points[i - 1], b = points[i];
		if (a == b || (TileX(a) != TileX(b) && TileY(a) != TileY(b))) return {};
		uint h = TileX(a) == TileX(b) ? (b > a ? 2 : 6) : (b > a ? 0 : 4);
		int length = DistanceManhattan(a, b);
		if (p.stages.empty() && p.level <= 1) {
			const RailAxis axis{a, h};
			for (uint lane = 0; lane < p.width; ++lane) {
				const int offset = (h == 2 || h == 4 ? -1 : 1) * static_cast<int>(lane);
				for (int pos = 0; pos <= length; ++pos) {
					const TileIndex tile = axis.At(pos, offset);
					if (!IsValidTile(tile) || GetTileMaxZ(tile) * Z16_LEVEL != d.z) return {};
				}
			}
		}
		if (i == 1) {
			d.heading = h;
			d.traffic = d.tracks > 1 && (h == 2 || h == 4);
		} else if (h != prev) {
			if (p.width > 1) return {};
			if ((h + 8 - prev) % 4 != 2 || d.legs.back().length <= 2 || length <= 2) return {};
			d.legs.back().length -= 2;
			d.legs.push_back({Shape::Arc90, 2, 2, (h + 8 - prev) % 8 == 6});
			length -= 2;
		}
		d.legs.push_back({Shape::Line, length});
		if (!p.stages.empty()) d.legs.back().locked = p.stages[i - 1].locked;
		prev = h;
	}
	if (!d.Valid()) return {};
	return d;
}

/** Copy construction geometry only. Never transfer owners, block IDs, line membership or signal rules. */
RailLayout RailLayout::FromCorridor(const Corridor &c)
{
	const auto &s = c.spec;
	Investment geometry{0, CompanyID::Invalid()};
	geometry.width = s.Width();
	geometry.points = {s.first, s.last};
	geometry.stages.push_back({s});
	return FromInvestment(geometry).value_or(RailLayout{});
}

RailLayout RailLayout::FromTrack(const TrackAlignment &track)
{
	const auto &s = track.spec;
	RailLayout d{s.tile, s.z16, s.heading};
	auto &leg = d.legs.emplace_back(RailLeg{s.shape, s.length, s.radius, s.left});
	leg.heights.fill(track.Active().back().z16 - s.z16);
	return d;
}

bool RailLibrary::Read(const std::string &path)
{
	std::error_code ec;
	const auto file = std::filesystem::path(OTTD2FS(path));
	if (!std::filesystem::exists(file, ec)) {
		if (ec) return false;
		this->slots.clear();
		return true;
	}
	if (std::filesystem::file_size(file, ec) > RailLayout::SLOTS * 4098U || ec) return false;
	std::ifstream input(file);
	if (!input) return false;
	std::map<uint, RailLayout> items;
	for (std::string line; std::getline(input, line);) {
		auto d = RailLayout::Decode(line);
		if (!d || d->anchor != INVALID_TILE || !d->slot || !items.emplace(d->slot, *d).second) return false;
	}
	if (!input.eof() || input.bad()) return false;
	this->slots.swap(items);
	return true;
}

bool RailLibrary::Store(const std::string &path, uint slot, const RailLayout &layout)
{
	if (!layout.Valid() || !slot || slot > RailLayout::SLOTS) return false;
	RailLibrary updated;
	if (!updated.Read(path)) return false;
	auto &d = updated.slots[slot];
	if (d.version == UINT32_MAX) return false;
	const auto version = d.version + 1;
	d = layout;
	d.anchor = INVALID_TILE;
	d.slot = slot;
	d.version = version;
	const auto file = std::filesystem::path(OTTD2FS(path));
	const auto temp = std::filesystem::path(OTTD2FS(path + ".new"));
	std::ofstream out(temp, std::ios::trunc);
	if (!out) return false;
	for (const auto &[index, entry] : updated.slots) out << entry.Encode() << '\n';
	out.close();
	if (!out) return false;
	std::error_code ec;
	std::filesystem::rename(temp, file, ec);
	if (ec) return false;
	this->slots.swap(updated.slots);
	return true;
}

bool RailLibrary::Refresh(RailLayout &instance) const
{
	auto it = this->slots.find(instance.slot);
	if (it == this->slots.end() || it->second.version <= instance.version) return false;
	auto copy = it->second;
	copy.anchor = instance.anchor;
	copy.heading = instance.heading;
	copy.mirror = instance.mirror;
	copy.traffic = instance.traffic;
	copy.z = instance.z;
	instance = std::move(copy);
	return true;
}

static bool SameTrack(const TrackAlignment &a, const TrackAlignment &b)
{
	const auto &s = a.spec;
	const auto &t = b.spec;
	return s.tile == t.tile && s.heading == t.heading && s.z16 == t.z16 && s.shape == t.shape && s.length == t.length && s.radius == t.radius && s.left == t.left && s.rise16 == t.rise16 && a.Active().front().x == b.Active().front().x && a.Active().front().y == b.Active().front().y;
}

/** Build only the proposed pieces in a temporary index. Validate them against each other and the live world. */
DesignPlan PlanRailDesign(const RailLayout &layout, CompanyID owner, const RailProject *previous)
{
	DesignPlan plan;
	if (!layout.Valid() || !IsValidTile(layout.anchor) || !Company::IsValidID(owner) || (previous && previous->owner != owner)) return plan;
	std::span<const uint32_t> replace;
	if (previous != nullptr) replace = previous->installed;
	if (!plan.geometry.RestoreNextID(_alignments.NextID())) return plan;
	const RailAxis axis{layout.anchor, layout.heading};
	for (uint lane = 0; lane < layout.tracks; ++lane) {
		const int offset = layout.Offset(lane);
		AlignmentSpec s;
		s.tile = axis.At(0, offset);
		if (!IsValidTile(s.tile)) return plan;
		s.z16 = layout.z;
		s.heading = layout.heading;
		int distance = 0;
		auto &profile = plan.lanes.emplace_back();
		for (uint index = 0; index < layout.legs.size(); ++index) {
			const auto &leg = layout.legs[index];
			s.length = leg.length;
			s.shape = leg.shape;
			s.left = layout.mirror != leg.left;
			if (layout.mirror && (s.shape == Shape::Left || s.shape == Shape::Right)) s.shape = s.shape == Shape::Left ? Shape::Right : Shape::Left;
			int r = leg.radius;
			if (s.shape >= Shape::Arc45 && s.shape <= Shape::Arc180) r += s.left ? offset : -offset;
			if (r < 2 || r > 32) return plan;
			s.radius = r;
			s.rise16 = layout.z + leg.heights[lane] - s.z16;
			TrackAlignment piece{s, owner, plan.geometry.NextID()};
			TileIndex collision = INVALID_TILE;
			auto result = plan.geometry.Plan(piece, false, &_alignments, replace, &collision);
			if (result.Failed()) {
				if (collision == INVALID_TILE) return plan;
				/* Keep drawing a blocked layout. The command rejects the complete batch below. */
				if (plan.conflict == INVALID_TILE) plan.conflict = collision;
			}
			const auto &path = piece.Active();
			const int span = static_cast<int>(path.size()) - 1;
			if (span <= 0) return plan;
			Money cost = result.Succeeded() ? result.GetCost() : Money(0);
			Money unit = RailBuildCost(RAILTYPE_RAIL);
			const int gradient = 1000 * s.rise16 / span;
			for (int k = 0;; k = std::min(span, k + static_cast<int>(TILE_SIZE))) {
				const auto &a = path[k];
				auto tile = a.Tile();
				int ground = GetTileMaxZ(tile) * Z16_LEVEL;
				int z = a.z16 - ground;
				Money civil = z < 0 ? unit * 3 + unit * std::min(-z, 320) / 80 : z > 0 ? unit * 2 + unit * z / 80
																					   : Money(0);
				if (k > 0) cost += civil;
				if (k != 0 || profile.empty()) {
					int curve = a.limit == UINT16_MAX ? 0 : 1000 / s.radius;
					int speed = std::min(200, static_cast<int>(a.limit)) * 1000 / (1000 + std::abs(gradient));
					bool obstacle = IsBridgeAbove(tile) || (!IsTileType(tile, TileType::Clear) && !ReplacesSurfaceRail(tile, replace)) || !_underground_rail.At(tile).empty() || !_corridors.At(tile).empty();
					profile.push_back({tile, distance + k, a.z16, speed, gradient, curve, std::max(1, speed * static_cast<int>(layout.tracks) / 4), ground, unit + civil, obstacle, index});
				}
				if (k == span) break;
			}
			distance += span;
			bool reuse = false;
			for (uint32_t old : replace) {
				const auto *installed = _alignments.Get(old);
				if (installed != nullptr && SameTrack(*installed, piece)) {
					reuse = true;
					if (s.previous == 0 ? installed->spec.previous == 0 : plan.retained.contains(s.previous) && plan.retained.at(s.previous) == installed->spec.previous) plan.retained.emplace(piece.id, old);
					break;
				}
			}
			plan.total += cost;
			if (!reuse) plan.cost += cost;
			const auto &end = path.back();
			s.previous = piece.id;
			s.tile = end.Tile();
			s.heading = end.angle / 128;
			s.z16 = end.z16;
			plan.ids.push_back(piece.id);
			plan.geometry.Insert(std::move(piece));
		}
		int last = 0;
		for (auto &sample : profile) {
			sample.speed = std::min(sample.speed, last + 20);
			last = sample.speed;
		}
		last = 0;
		for (auto &sample : profile | std::views::reverse) {
			sample.speed = std::min(sample.speed, last + 25);
			sample.capacity = std::max(1, sample.speed * static_cast<int>(layout.tracks) / 4);
			last = sample.speed;
		}
	}
	if (plan.conflict == INVALID_TILE) PlanSurfaceRail(plan, layout.legs.size(), previous);
	plan.valid = plan.conflict == INVALID_TILE && _alignments.CanReplace(owner, replace, plan.geometry);
	return plan;
}

void TransferRailProjects(Owner from, Owner to)
{
	for (auto it = _rail_projects.begin(); it != _rail_projects.end();) {
		auto current = it++;
		if (current->second.owner != from) continue;
		if (to == INVALID_OWNER)
			_rail_projects.erase(current);
		else
			current->second.owner = to;
	}
}

CommandCost ManageRailDesign(DoCommandFlags flags, TileIndex tile, uint32_t id, uint32_t revision, uint8_t op, uint32_t value, const std::string &text)
{
	const auto action = static_cast<ProjectAction>(op);
	const bool execute = flags.Test(DoCommandFlag::Execute);
	auto it = _rail_projects.find(id);
	if (id && (it == _rail_projects.end() || it->second.owner != _current_company || it->second.revision != revision)) return CMD_ERROR;
	if (action == ProjectAction::DesignAdopt) {
		auto *piece = _alignments.Get(value);
		if (id || !piece || piece->owner != _current_company || piece->spec.tile != tile || piece->spec.block || piece->spec.platform || piece->spec.previous || piece->spec.way != AlignmentWay::Rail || piece->spec.grade != 0 || _rail_projects.size() >= Investment::MAX_PROJECTS || _next_rail_project == UINT32_MAX) return CMD_ERROR;
		for (const auto &[key, project] : _rail_projects)
			if (std::ranges::find(project.installed, value) != project.installed.end()) return CMD_ERROR;
		RailProject adopted{_next_rail_project, _current_company};
		adopted.layout = RailLayout::FromTrack(*piece);
		adopted.installed.push_back(value);
		auto plan = PlanRailDesign(adopted.layout, _current_company, &adopted);
		if (!plan.valid) return CMD_ERROR;
		if (execute) {
			InstallSurfaceRail(adopted, std::move(plan.surface), adopted.installed);
			_rail_projects.emplace(_next_rail_project++, std::move(adopted));
		}
		return CommandCost();
	}
	if (action == ProjectAction::DesignDelete) {
		if (!id) return CMD_ERROR;
		if (execute) _rail_projects.erase(it);
	} else {
		const bool build = action == ProjectAction::DesignBuild;
		if (!build && action != ProjectAction::DesignSave) return CMD_ERROR;
		if (!id && (_rail_projects.size() >= Investment::MAX_PROJECTS || _next_rail_project == UINT32_MAX)) return CMD_ERROR;
		auto d = RailLayout::Decode(text);
		if (!d || d->anchor != tile || !IsValidTile(tile)) return CMD_ERROR;
		RailProject project = id ? it->second : RailProject{_next_rail_project, _current_company};
		if (build) {
			if (!CanBuildProject()) return CommandCost(STR_IP_PAUSE);
			auto plan = PlanRailDesign(*d, _current_company, &project);
			if (!plan.valid || plan.cost != Money(value)) return CommandCost(STR_IP_STALE);
			if (!ProjectHasFunds(Company::Get(_current_company)->money, 0, plan.cost)) return CommandCost(STR_IP_CASH);
			if (execute) {
				_alignments.InstallDesign(project.installed, std::move(plan.geometry), plan.retained);
				for (auto &key : plan.ids)
					if (plan.retained.contains(key)) key = plan.retained.at(key);
				auto old = std::move(project.installed);
				project.installed = std::move(plan.ids);
				project.layout = *d;
				InstallSurfaceRail(project, std::move(plan.surface), old);
				project.paid += plan.cost;
			}
		} else if (!project.installed.empty()) {
			auto detached = project.layout;
			detached.Detach();
			if (detached != *d) return CMD_ERROR;
		}
		if (execute) {
			if (!id) ++_next_rail_project;
			project.layout = std::move(*d);
			++project.revision;
			_rail_projects.insert_or_assign(project.id, std::move(project));
		}
		if (build) return CommandCost(ExpensesType::Construction, Money(value));
	}
	return CommandCost();
}
