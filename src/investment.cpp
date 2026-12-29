/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file investment.cpp Route alternatives, protected space, quotations and construction. */

#include "stdafx.h"
#include <ranges>
#include "investment.h"
#include "rail_design.h"
#include "bridge_map.h"
#include "cheat_type.h"
#include "command_func.h"
#include "core/backup_type.hpp"
#include "company_base.h"
#include "company_func.h"
#include "gfx_func.h"
#include "industry.h"
#include "landscape.h"
#include "network/network.h"
#include "newgrf_object.h"
#include "track_func.h"
#include "openttd.h"
#include "rail_cmd.h"
#include "rail_map.h"
#include "town.h"
#include "string_func.h"
#include "window_func.h"

#include "table/strings.h"
#include "safeguards.h"

std::map<uint32_t, Investment> _investments;
std::map<uint32_t, RouteCalculation> _calculations;
uint32_t _next_investment = 1;

struct SpaceRight {
	uint32_t project;
	int z;
};
static std::unordered_map<TileIndex, std::vector<SpaceRight>> _space_rights;
static uint32_t _building_project = 0;

bool ReservedSpace(TileIndex tile, int low, int high)
{
	if (_space_rights.empty()) return false;
	auto it = _space_rights.find(tile);
	if (it == _space_rights.end()) return false;
	for (auto [id, z] : it->second) {
		if (id != _building_project && low < z + Z16_LEVEL && high > z - Z16_LEVEL) return true;
	}
	return false;
}

bool ConstructionStage::Contains(TileIndex tile) const
{
	if (tile == this->corner) return true;
	if (tile < this->spec.first) return false;
	const auto &s = this->spec;
	for (uint i = 0; i < s.Width(); ++i) {
		const auto first = s.At(0, s.Offset(i));
		const auto last = s.At(s.Length() - 1, s.Offset(i));
		if (tile >= first && tile <= last && (s.AlongX() ? TileY(first) == TileY(tile) : TileX(first) == TileX(tile))) return true;
	}
	return false;
}

void IndexReservations()
{
	_space_rights.clear();
	for (const auto &[id, p] : _investments) {
		for (const auto &stage : p.stages) {
			if (stage.credit == 0 || stage.built != 0) continue;
			stage.ForEachSite([&](TileIndex tile) {
				_space_rights[tile].push_back({id, stage.spec.Height16(tile)});
			});
		}
	}
}

void ClearInvestments()
{
	ClearSurfaceRail();
	_rail_projects.clear();
	_next_rail_project = 1;
	_investments.clear();
	_space_rights.clear();
	_calculations.clear();
	_next_investment = 1;
}

void TransferInvestments(Owner from, Owner to)
{
	TransferRailProjects(from, to);
	for (auto it = _investments.begin(); it != _investments.end();) {
		auto current = it++;
		if (current->second.owner != from) continue;
		_calculations.erase(current->first);
		if (to == INVALID_OWNER)
			_investments.erase(current);
		else
			current->second.owner = to;
	}
	IndexReservations();
}

bool CanBuildProject()
{
	if (_pause_mode.None()) return true;
	auto blocking = _pause_mode;
	blocking.Reset(PauseMode::Normal);
	blocking.Reset(PauseMode::CommandDuringPause);
	return _cheats.build_project.value && _pause_mode.Test(PauseMode::Normal) && blocking.None();
}

bool ProjectHasFunds(Money cash, Money keep, Money price)
{
	return keep >= 0 && price >= 0 && cash >= keep && cash - keep >= price;
}

Money Investment::Cost(bool remaining) const
{
	Money total = 0;
	for (const auto &stage : this->stages) {
		if (remaining && stage.built != 0) continue;
		total += stage.cost - (remaining ? stage.credit : Money(0));
	}
	return total;
}

Money Investment::Credit() const
{
	Money total = 0;
	for (const auto &stage : this->stages) total += stage.credit;
	return total;
}

/** One tile is 100 metres in the estimate. Use integer speeds and a braking pass from the destination. */
Forecast Investment::Predict() const
{
	Forecast f;
	for (const auto &stage : this->stages) {
		uint limit = std::min(this->speed, stage.spec.level > 0 ? 200U : stage.spec.level < 0 ? 160U
																							  : 120U);
		f.speeds.insert(f.speeds.end(), stage.spec.Length(), limit);
		if (stage.corner != INVALID_TILE) f.speeds.push_back(60);
	}
	f.length = f.speeds.size();
	if (f.length == 0) return f;
	uint next = 0;
	for (auto &speed : f.speeds | std::views::reverse) {
		speed = std::min(speed, next + 25);
		next = speed;
	}
	uint last = 0;
	uint ms = 0;
	bool slowing = false;
	for (auto &speed : f.speeds) {
		speed = std::min(speed, last + 20);
		if (speed < last && !slowing) ++f.brakes;
		slowing = speed < last;
		last = speed;
		f.maximum = std::max(f.maximum, speed);
		ms += 360000 / speed;
	}
	f.seconds = CeilDiv(ms, 1000U);
	f.average = 360 * f.length / f.seconds;
	for (const auto *town : Town::Iterate()) {
		for (auto tile : this->points) {
			if (DistanceMax(town->xy, tile) > 12) continue;
			f.demand += town->cache.population / 4;
			break;
		}
	}
	for (const auto *industry : Industry::Iterate()) {
		for (auto tile : this->points) {
			if (DistanceMax(industry->location.tile, tile) > 12) continue;
			for (const auto &cargo : industry->produced) f.demand += cargo.history[LAST_MONTH].production;
			break;
		}
	}
	f.upkeep = this->Cost(false) / 50;
	const uint capacity = 80 * 365 * 3600 / (2 * f.seconds + 120);
	f.net = Money(std::min(f.demand, capacity)) * f.length / 2 - f.upkeep - this->Cost(false) / 20 - Money(this->speed) * 10;
	return f;
}

/** Check complete stages without installing any part of the route. */
static bool QuoteStage(Investment &p, ConstructionStage &stage, Corridor &c, TileIndex &error, bool accept, std::vector<RailOperation> *operations = nullptr)
{
	c.spec = stage.spec;
	c.owner = p.owner;
	AutoRestoreBackup current(_current_company, p.owner);
	AutoRestoreBackup exempt(_building_project, p.id);
	if (PlanCorridor(c, error, operations).Failed()) return false;
	Money cost = c.Cost();
	if (stage.corner != INVALID_TILE) {
		error = stage.corner;
		const int height = stage.spec.Height16(stage.corner);
		if (CheckRailSpace(stage.corner, height, height, SpaceUse::Route)) return false;
		if (!IsTileType(stage.corner, TileType::Clear) || GetTileSlope(stage.corner) != SLOPE_FLAT || CorridorPier(stage.corner)) return false;
		RailOperation corner{RailOperation::Kind::Rail, stage.corner, stage.curve};
		auto price = corner.Quote();
		if (price.Failed()) return false;
		if (operations) operations->push_back(corner);
		cost += corner.price;
	}
	if (cost < stage.credit) return false;
	error = INVALID_TILE;
	std::vector<uint32_t> terrain;
	stage.ForEachSite([&](TileIndex tile) {
		const auto state = static_cast<uint32_t>(GetTileMaxZ(tile)) | (static_cast<uint32_t>(GetTileSlope(tile)) << 8) | (static_cast<uint32_t>(GetTileType(tile)) << 16) | (IsBridgeAbove(tile) ? 1U << 24 : 0);
		if (!accept && (terrain.size() >= stage.terrain.size() || stage.terrain[terrain.size()] != state)) error = tile;
		terrain.push_back(state);
	});
	if (accept) {
		stage.cost = cost;
		stage.terrain = std::move(terrain);
	} else if (stage.cost != cost)
		error = stage.spec.first;
	return error == INVALID_TILE;
}

static bool QuoteRoute(Investment &p, TileIndex &error, bool accept)
{
	std::set<TileIndex> sites;
	uint length = 0;
	for (auto &stage : p.stages) {
		error = stage.spec.first;
		if (stage.built != 0) {
			const auto *built = _corridors.Get(stage.built);
			if (built == nullptr || built->owner != p.owner || built->spec.first != stage.spec.first || built->spec.last != stage.spec.last || built->spec.Pack() != stage.spec.Pack()) return false;
			if (stage.spec.level == 0) {
				for (const auto &[tile, tracks] : built->tracks) {
					error = tile;
					if (!MatchesSurfaceTrack(tile, p.owner, tracks)) return false;
				}
			}
			if (stage.corner != INVALID_TILE && !MatchesSurfaceTrack(stage.corner, p.owner, stage.curve)) {
				error = stage.corner;
				return false;
			}
			continue;
		}
		length += stage.Length();
		if (length > Investment::MAX_LENGTH) return false;
		Corridor c{stage.spec, p.owner, _corridors.next};
		if (!QuoteStage(p, stage, c, error, accept)) return false;
		stage.ForEachSite([&](TileIndex t) {
			if (!sites.insert(t).second || (stage.spec.level == 0 && p.excluded == t)) error = t;
		});
		if (error != INVALID_TILE) return false;
	}
	error = INVALID_TILE;
	return !p.stages.empty();
}

TileIndex ProjectConflict(const Investment &p)
{
	if (p.stages.empty()) return INVALID_TILE;
	auto copy = p;
	TileIndex error = INVALID_TILE;
	return QuoteRoute(copy, error, false) ? INVALID_TILE : (error == INVALID_TILE ? p.stages.front().spec.first : error);
}

/** Preserve the order of control points. Trim straight runs at bends to leave room for a native corner. */
static bool RouteOption(Investment &p, uint option, TileIndex &error)
{
	if (p.points.size() < 2) return false;
	const int z = option < 2 ? 0 : option == 2 ? -1
											   : 3;
	if (p.level != 0 && (p.level == 1 ? z != 0 : p.level == 2 ? z != 3
															  : z != -1)) return false;
	std::vector<TileIndex> knots{p.points.front()};
	for (size_t i = 1; i < p.points.size(); ++i) {
		auto a = knots.back(), b = p.points[i];
		if (a == b) return false;
		if (TileX(a) != TileX(b) && TileY(a) != TileY(b)) {
			knots.push_back(option == 1 ? TileXY(TileX(a), TileY(b)) : TileXY(TileX(b), TileY(a)));
		}
		knots.push_back(b);
	}
	const auto old = p.stages;
	p.stages.clear();
	for (size_t i = 1; i < knots.size(); ++i) {
		const auto a = knots[i - 1], b = knots[i];
		error = a;
		const bool x = TileY(a) == TileY(b);
		const auto dir = x ? (a < b ? DiagDirection::SW : DiagDirection::NE) : (a < b ? DiagDirection::SE : DiagDirection::NW);
		bool bend = i + 1 < knots.size() && x != (TileY(b) == TileY(knots[i + 1]));
		if (bend && (z != 0 || p.width != 1)) return false;
		if (DistanceManhattan(a, b) < 1U + (i > 1) + bend) return false;
		const auto start = i == 1 ? a : TileAddByDiagDir(a, dir);
		const auto end = bend ? TileAddByDiagDir(b, ReverseDiagDir(dir)) : b;
		CorridorSpec spec{std::min(start, end), std::max(start, end)};
		spec.in = spec.out = p.width;
		spec.level = z;
		spec.signals = false;
		ConstructionStage stage{spec};
		if (bend) {
			const auto d = knots[i + 1];
			auto exit = x ? (d > b ? DiagDirection::SE : DiagDirection::NW) : (d > b ? DiagDirection::SW : DiagDirection::NE);
			auto bits = DiagdirReachesTracks(dir) & DiagdirReachesTracks(ReverseDiagDir(exit));
			if (bits.Count() != 1) return false;
			stage.curve = *bits.begin();
			stage.corner = b;
		}
		if (i <= old.size() && old[i - 1].locked) {
			const auto &keep = old[i - 1];
			if (keep.spec.first != spec.first || keep.spec.last != spec.last || keep.spec.Pack() != spec.Pack() || keep.curve != stage.curve) return false;
			stage.locked = true;
		}
		p.stages.push_back(std::move(stage));
	}
	for (size_t i = p.stages.size(); i < old.size(); ++i)
		if (old[i].locked) return false;
	return QuoteRoute(p, error, true);
}

static int64_t Score(const Investment &p)
{
	const int64_t cost = p.Cost(false).base();
	const int64_t seconds = p.Predict().seconds;
	const auto z = p.stages.front().spec.level;
	switch (p.strategy) {
		case RouteStrategy::Cheap:
			return cost;
		case RouteStrategy::Fast:
			return seconds * 1000000 + cost;
		case RouteStrategy::Flat:
			return std::abs(z) * 1000000LL + cost;
		case RouteStrategy::Underground:
			return cost + (z < 0 ? 0 : 1000000000);
		default:
			return seconds * 50 + cost;
	}
}

static Money ReservationFee(const ConstructionStage &stage)
{
	Money land = ObjectSpec::Get(OBJECT_OWNED_LAND)->GetBuildCost();
	return std::min(stage.cost, std::max(Money(1), land * stage.Length() * stage.spec.Width() / (stage.spec.level == 0 ? 1 : 4)));
}

Money Investment::Fee() const
{
	Money total = 0;
	for (const auto &stage : this->stages)
		if (!stage.built && stage.credit == 0) total += ReservationFee(stage);
	return total;
}

/** A batch is one command. Check capacity, common funds and all sites before the first change. */
static CommandCost Commission(Investment &p, ProjectAction action, bool execute)
{
	if (!CanBuildProject()) return CommandCost(STR_IP_PAUSE);
	if (p.stages.empty() || p.done >= p.stages.size() || _calculations.contains(p.id) || p.failed) return CMD_ERROR;
	const Company *company = Company::Get(p.owner);
	if (action == ProjectAction::Reserve) {
		if (ProjectConflict(p) != INVALID_TILE) return CommandCost(STR_IP_STALE);
		const Money fee = p.Fee();
		if (fee == 0 || !ProjectHasFunds(company->money, p.keep, fee)) return CommandCost(STR_IP_CASH);
		if (execute) {
			for (auto &s : p.stages)
				if (!s.built && s.credit == 0) s.credit = ReservationFee(s);
		}
		return CommandCost(ExpensesType::Construction, fee);
	}

	/* Validate the completed dependency chain and exactly the requested unit.
	 * An obstacle in a later stage only limits an explicit budget prefix. */
	if (p.done != 0) {
		auto completed = p;
		completed.stages.resize(p.done);
		if (ProjectConflict(completed) != INVALID_TILE) return CommandCost(STR_IP_STALE);
	}
	Money cost = 0;
	std::vector<CorridorWork> batch;
	std::set<TileIndex> sites;
	uint clear = 0, cells = 0, underground = 0, blocks = 0, length = 0;
	for (size_t i = p.done; i < p.stages.size(); ++i) {
		auto &stage = p.stages[i];
		const Money due = stage.cost - stage.credit;
		const auto id = _corridors.next + static_cast<uint32_t>(batch.size());
		CorridorWork work{{stage.spec, p.owner, id, 1U << ((p.id - 1) % 8)}};
		auto &c = work.section;
		auto validate = [&]() -> CommandCost {
			if (!ProjectHasFunds(company->money, p.keep, cost + due)) return CommandCost(STR_IP_CASH);
			TileIndex conflict;
			if (id < _corridors.next || !QuoteStage(p, stage, c, conflict, false, &work.operations)) return CommandCost(STR_IP_STALE);
			length += stage.Length();
			bool duplicate = false;
			stage.ForEachSite([&](TileIndex tile) {
				if (!sites.insert(tile).second || (c.spec.level == 0 && tile == p.excluded)) duplicate = true;
			});
			if (duplicate || length > Investment::MAX_LENGTH) return CommandCost(STR_IP_STALE);
			cells += c.tracks.size();
			if (c.spec.level == 0) clear += c.tracks.size() + (stage.corner != INVALID_TILE);
			if (c.spec.level < 0) {
				underground += c.tracks.size();
				blocks += c.spec.Width();
			}
			if (clear > (company->clear_limit >> 16)) return CommandCost(STR_ERROR_CLEARING_LIMIT_REACHED);
			if (cells > CorridorMap::MAX_CELLS - _corridors.cells || !_underground_rail.HasRoom(underground) || blocks > UINT32_MAX - _underground_rail.NextID() || blocks + _underground_rail.Sections().size() > UndergroundRailMap::MAX_SECTIONS) return CommandCost(STR_UNDERGROUND_LIMIT);
			return CommandCost();
		};
		auto result = validate();
		if (result.Failed()) {
			if (action == ProjectAction::Affordable && !batch.empty()) break;
			return result;
		}
		cost += due;
		batch.push_back(std::move(work));
		if (action == ProjectAction::Stage) break;
	}
	if (execute) {
		AutoRestoreBackup exempt(_building_project, p.id);
		const auto first = _corridors.next;
		auto built = InstallCorridors(batch);
		if (built.Failed()) return built;
		for (uint i = 0; i < batch.size(); ++i) p.stages[p.done++].built = first + i;
		if (p.done == p.stages.size()) p.automatic = false;
	}
	return CommandCost(ExpensesType::Construction, cost);
}

static CommandCost ChangeProject(Investment &p, TileIndex tile, ProjectAction action, uint32_t value, const std::string &text, bool execute)
{
	auto &points = p.points;
	if (action == ProjectAction::Stage || action == ProjectAction::All || action == ProjectAction::Affordable || action == ProjectAction::Reserve) return Commission(p, action, execute);
	if (action == ProjectAction::Keep) {
		if (value > 1000000000U) return CMD_ERROR;
		p.keep = value;
	} else if (action == ProjectAction::Automatic) {
		if (p.done == p.stages.size() || p.failed || _calculations.contains(p.id)) return CMD_ERROR;
		p.automatic = !p.automatic;
	} else if (action == ProjectAction::Rename) {
		if (text.empty() || text.size() > 64 || text.find('\0') != std::string::npos || !StrValid({text.c_str(), text.size() + 1})) return CMD_ERROR;
		p.name = text;
	} else if (action == ProjectAction::Visible) {
		p.visible = !p.visible;
	} else if (action == ProjectAction::Speed) {
		if (value != 100 && value != 160 && value != 200) return CMD_ERROR;
		p.speed = value;
	} else if (action == ProjectAction::Quote) {
		TileIndex error;
		if (!QuoteRoute(p, error, true)) return CommandCost(STR_IP_STALE);
		p.failed = false;
		p.obstacle = INVALID_TILE;
		p.automatic = false;
	} else {
		if (!p.Editable()) return CMD_ERROR;
		p.automatic = false;
		p.failed = false;
		p.obstacle = INVALID_TILE;
		if (action == ProjectAction::Cancel && !_calculations.contains(p.id)) return CMD_ERROR;
		if (action == ProjectAction::Point || action == ProjectAction::Undo || action == ProjectAction::Redo || action == ProjectAction::Width || action == ProjectAction::Level) {
			if (std::ranges::any_of(p.stages, &ConstructionStage::locked)) return CMD_ERROR;
			if (action == ProjectAction::Point) {
				if (!IsValidTile(tile) || points.size() >= Investment::MAX_POINTS || (!points.empty() && points.back() == tile)) return CMD_ERROR;
				points.push_back(tile);
				p.redo.clear();
			} else if (action == ProjectAction::Undo) {
				if (points.empty()) return CMD_ERROR;
				p.redo.push_back(points.back());
				points.pop_back();
			} else if (action == ProjectAction::Redo) {
				if (p.redo.empty()) return CMD_ERROR;
				points.push_back(p.redo.back());
				p.redo.pop_back();
			} else if (action == ProjectAction::Width) {
				if (value < 1 || value > 8) return CMD_ERROR;
				p.width = value;
			} else {
				if (value > 3) return CMD_ERROR;
				p.level = value;
			}
			p.stages.clear();
		} else if (action == ProjectAction::Exclude) {
			if (!IsValidTile(tile)) return CMD_ERROR;
			p.excluded = p.excluded == tile ? INVALID_TILE : tile;
		} else if (action == ProjectAction::Lock) {
			auto it = std::ranges::find_if(p.stages, [&](const auto &s) { return s.Contains(tile); });
			if (it == p.stages.end()) return CMD_ERROR;
			it->locked = !it->locked;
		} else if (action == ProjectAction::Strategy) {
			if (value >= to_underlying(RouteStrategy::End)) return CMD_ERROR;
			p.strategy = static_cast<RouteStrategy>(value);
		} else if (action == ProjectAction::Calculate) {
			if (points.size() < 2) return CMD_ERROR;
		} else if (action != ProjectAction::Cancel)
			return CMD_ERROR;
	}
	return CommandCost();
}

/** Convert only when MAIN can reproduce every lane at the requested absolute Z16. */
bool RailLayout::ToStages(Investment &p) const
{
	if (!this->Valid() || !IsValidTile(this->anchor) || this->heading % 2 || this->z % Z16_LEVEL || this->legs.size() >= Investment::MAX_POINTS) return false;
	const RailAxis axis{this->anchor, this->heading};
	const int edge = this->Offset(this->tracks - 1);
	const auto first = axis.At(0, edge);
	if (!IsValidTile(first)) return false;
	const int offset = first < this->anchor ? edge : 0;
	p.width = this->tracks;
	p.points = {axis.At(0, offset)};
	p.stages.clear();
	int distance = 0;
	bool surface = true;
	for (const auto &leg : this->legs) {
		if (leg.shape != AlignmentShape::Line || std::ranges::any_of(std::span(leg.heights).first(p.width), [](int z) { return z != 0; })) return false;
		const int begin = distance + (distance != 0);
		distance += leg.length;
		const auto start = axis.At(begin, offset), end = axis.At(distance, offset);
		if (start == end || !IsValidTile(start) || !IsValidTile(end)) return false;
		p.points.push_back(end);
		CorridorSpec spec{std::min(start, end), std::max(start, end)};
		spec.in = spec.out = p.width;
		spec.signals = false;
		if (this->spacing > 1) {
			spec.group = 1;
			spec.gap = this->spacing - 1;
		}
		for (uint lane = 0; lane < p.width; ++lane) {
			for (int i = begin; i <= distance; ++i) {
				const TileIndex tile = axis.At(i, this->Offset(lane));
				const uint target = offset == 0 ? lane : p.width - 1 - lane;
				if (!IsValidTile(tile) || tile != spec.At(start < end ? i - begin : distance - i, spec.Offset(target))) return false;
				if (GetTileSlope(tile) != SLOPE_FLAT || spec.Height16(tile) != this->z) surface = false;
			}
		}
		p.stages.push_back({spec});
		p.stages.back().locked = leg.locked;
	}
	if (!surface && this->z == 0) return false;
	p.level = surface ? 1 : this->z < 0 ? 3
										: 2;
	for (auto &stage : p.stages) stage.spec.level = surface ? 0 : this->z / Z16_LEVEL;
	return true;
}

CommandCost CmdManageInvestment(DoCommandFlags flags, TileIndex tile, uint32_t id, uint32_t revision, uint8_t op, uint32_t value, const std::string &text)
{
	if (!Company::IsValidID(_current_company) || _networking) return CMD_ERROR;
	const auto action = static_cast<ProjectAction>(op);
	if (action >= ProjectAction::DesignSave) return ManageRailDesign(flags, tile, id, revision, op, value, text);
	if (action == ProjectAction::DesignQuote) {
		auto layout = RailLayout::Decode(text);
		if (!layout || layout->anchor != tile || _investments.size() >= Investment::MAX_PROJECTS || _next_investment == UINT32_MAX) return CMD_ERROR;
		Investment p{_next_investment, _current_company};
		p.name = fmt::format("P{}", p.id);
		if (!layout->ToStages(p)) return CommandCost(STR_RD_CONVERSION);
		TileIndex error;
		if (!QuoteRoute(p, error, true)) return CommandCost(STR_MC_BLOCKED);
		if (flags.Test(DoCommandFlag::Execute)) {
			_investments.emplace(_next_investment++, std::move(p));
			InvalidateWindowData(WindowClass::UndergroundRail, 2);
			MarkWholeScreenDirty();
		}
		return CommandCost();
	}
	auto it = _investments.find(id);
	if (action != ProjectAction::New && (it == _investments.end() || it->second.owner != _current_company || it->second.revision != revision)) return CMD_ERROR;
	const bool execute = flags.Test(DoCommandFlag::Execute);
	CommandCost result;
	if (action == ProjectAction::New || action == ProjectAction::Copy) {
		if (_investments.size() >= Investment::MAX_PROJECTS || _next_investment == UINT32_MAX) return CMD_ERROR;
		if (execute) {
			Investment p{_next_investment++, _current_company};
			p.name = fmt::format("P{}", p.id);
			if (action == ProjectAction::Copy) {
				const auto &source = it->second;
				p.points = source.points;
				p.width = source.width;
				p.level = source.level;
				p.speed = source.speed;
				p.strategy = source.strategy;
				p.excluded = source.excluded;
				p.keep = source.keep;
				p.stages = source.stages;
				for (auto &stage : p.stages) {
					stage.built = 0;
					stage.credit = 0;
				}
			}
			_investments.emplace(p.id, std::move(p));
		}
	} else if (action == ProjectAction::Delete) {
		if (execute) {
			_calculations.erase(id);
			_investments.erase(it);
			IndexReservations();
		}
	} else {
		auto copy = it->second;
		result = ChangeProject(copy, tile, action, value, text, execute);
		if (result.Failed()) return result;
		if (execute) {
			++copy.revision;
			_calculations.erase(id);
			if ((action == ProjectAction::Calculate || action == ProjectAction::Strategy || action == ProjectAction::Exclude) && copy.points.size() >= 2) _calculations.emplace(id, RouteCalculation{copy.revision});
			it->second = std::move(copy);
			if (action == ProjectAction::Reserve || action == ProjectAction::Stage || action == ProjectAction::All || action == ProjectAction::Affordable) IndexReservations();
		}
	}
	if (execute) {
		InvalidateWindowData(WindowClass::UndergroundRail, 2);
		MarkWholeScreenDirty();
	}
	return result;
}

/** Evaluate one alternative per loop, also during a normal pause. A stale result cannot replace a newer draft. */
void UpdateInvestments()
{
	if (_networking || _game_mode != GameMode::Normal) return;
	for (auto it = _calculations.begin(); it != _calculations.end();) {
		auto current = it++;
		auto &job = current->second;
		auto &p = _investments.at(current->first);
		if (job.revision != p.revision) {
			_calculations.erase(current);
			continue;
		}
		auto option = p;
		TileIndex error = INVALID_TILE;
		if (RouteOption(option, job.step, error)) {
			auto score = Score(option);
			if (score < job.score) {
				job.score = score;
				job.best = std::move(option.stages);
			}
		} else if (error != INVALID_TILE)
			job.conflict = error;
		if (++job.step < RouteCalculation::OPTIONS) continue;
		option.stages = std::move(job.best);
		p.failed = option.stages.empty() || !QuoteRoute(option, error, false);
		if (!p.failed) p.stages = std::move(option.stages);
		p.obstacle = p.failed ? (error == INVALID_TILE ? job.conflict : error) : INVALID_TILE;
		++p.revision;
		_calculations.erase(current);
		InvalidateWindowData(WindowClass::UndergroundRail, 2);
		MarkWholeScreenDirty();
	}
	if (!CanBuildProject()) return;
	for (auto &[id, p] : _investments) {
		if (!p.automatic || p.done >= p.stages.size()) continue;
		const auto &stage = p.stages[p.done];
		if (!ProjectHasFunds(Company::Get(p.owner)->money, p.keep, stage.cost - stage.credit)) continue;
		AutoRestoreBackup owner(_current_company, p.owner);
		auto result = Command<Commands::ManageInvestment>::Do(DoCommandFlag::Execute, stage.spec.first, id, p.revision, to_underlying(ProjectAction::Stage), 0, "");
		if (result.Failed()) p.automatic = false;
	}
}
