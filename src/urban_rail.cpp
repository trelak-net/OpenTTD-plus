/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file urban_rail.cpp Operation of platform sectors, signals and underground services. */

#include "stdafx.h"
#include "urban_rail.h"
#include "alignment.h"
#include "cargotype.h"
#include "pathfinder/yapf/yapf_cache.h"
#include "company_base.h"
#include "command_func.h"
#include "company_func.h"
#include "gfx_func.h"
#include "group.h"
#include "pbs.h"
#include "station_base.h"
#include "station_func.h"
#include "train.h"
#include "tile_cmd.h"
#include "track_func.h"
#include "tunnelbridge_map.h"
#include "vehicle_func.h"
#include "viewport_func.h"
#include "window_func.h"

#include "table/strings.h"

#include "safeguards.h"

std::map<uint32_t, UrbanStation> _urban_stations;

UrbanStation *UrbanAt(uint32_t block)
{
	auto it = _urban_stations.find(block);
	return it == _urban_stations.end() ? nullptr : &it->second;
}

UrbanStation *UrbanAtPortal(TileIndex tile)
{
	if (_urban_stations.empty()) return nullptr;
	const auto *section = _underground_rail.AtPortal(tile);
	return section == nullptr ? nullptr : UrbanAt(section->id);
}

TileIndex UrbanStation::Centre() const
{
	const auto &s = this->Section();
	return s.first + TileIndex(s.Step() * (s.Length() / 2));
}

uint32_t UrbanStation::Span() const
{
	const auto *piece = _alignments.Block(this->block);
	return piece == nullptr ? (this->Section().Length() - 1) * TILE_SIZE : static_cast<uint32_t>(piece->Active().size() - 1);
}

/** Distance from the first end of the track, also on the diverging route. */
uint32_t UrbanStation::Position(const Train &train) const
{
	if (train.alignment_step != 0) return train.alignment_step - 1;
	const auto &s = this->Section();
	int pos = s.AlongX() ? train.x_pos - static_cast<int>(TileX(s.first) * TILE_SIZE) : train.y_pos - static_cast<int>(TileY(s.first) * TILE_SIZE);
	pos -= TILE_SIZE / 2;
	const int length = (s.Length() - 1) * TILE_SIZE;
	return pos >= length ? this->Span() : std::max(pos, 0);
}

/** Six tiles on each side of the midpoint must be clear of both throats on every route. */
bool UrbanStation::ValidPlatform(const TrackAlignment *piece) const
{
	if (this->Section().Length() < 17 || this->Section().Length() > 513) return false;
	if (piece == nullptr) return true;
	if (piece->spec.grade != 0) return false;
	for (const auto &path : piece->paths) {
		const size_t centre = (path.size() - 1) / 2;
		if (centre < HALF + 8) return false;
		for (size_t i = centre - HALF; i <= centre + HALF; ++i) {
			if (path[i].angle != path.front().angle || path[i].limit != UINT16_MAX || path[i].z16 != path.front().z16) return false;
		}
	}
	return true;
}

const PlatformRequest *UrbanStation::Occupant(uint32_t sector) const
{
	for (const auto &[id, r] : this->requests) {
		if ((r.sectors & sector) != 0) return &r;
	}
	return nullptr;
}

void UrbanStation::CheckCycles()
{
	/* A request has at most one immediate blocker. Mark the cycle, excluding any queue leading to it. */
	for (auto &[id, r] : this->requests) {
		auto next = r.blocker;
		for (size_t n = 0; n < this->requests.size() && next != UINT32_MAX; ++n) {
			if (next == id) {
				r.aspect = UrbanAspect::Deadlock;
				break;
			}
			auto it = this->requests.find(next);
			if (it == this->requests.end()) break;
			next = it->second.blocker;
		}
	}
}

/** Reserve from the entrance through the selected sector. An arriving short train takes the far half first. */
void UrbanStation::Dispatch()
{
	std::vector<PlatformRequest *> queue;
	for (auto &[id, r] : this->requests) {
		r.blocker = UINT32_MAX;
		if (r.sectors != 0) {
			r.aspect = r.arrived ? UrbanAspect::Occupied : UrbanAspect::Reserved;
			continue;
		}
		if (r.length > 2 * HALF) {
			r.aspect = UrbanAspect::TooLong;
		} else if (this->group != UINT32_MAX && r.group != this->group) {
			r.aspect = UrbanAspect::Group;
		} else {
			if (r.wait != UINT32_MAX) ++r.wait;
			queue.push_back(&r);
		}
	}
	std::ranges::sort(queue, [](auto a, auto b) {
		if (a->Rank() != b->Rank()) return a->Rank() > b->Rank();
		if (a->wait != b->wait) return a->wait > b->wait;
		return a->id < b->id;
	});
	for (auto *r : queue) {
		const uint32_t near = r->forward ? 1 : 2;
		const uint32_t far = 3 ^ near;
		const auto *first = this->Occupant(near);
		const auto *last = this->Occupant(far);
		if (this->terminal && r->length <= HALF && first == nullptr) {
			r->sectors = near;
			r->aspect = UrbanAspect::Reserved;
			continue;
		}
		if (first == nullptr && last == nullptr) {
			r->sectors = r->length > HALF ? 3 : far;
		} else if (first == nullptr && last != nullptr && last->forward == r->forward && last->arrived && r->length <= HALF) {
			r->sectors = near;
		} else {
			r->blocker = (first != nullptr ? first : last)->id;
			r->aspect = UrbanAspect::Waiting;
			continue;
		}
		r->aspect = UrbanAspect::Reserved;
	}
	/* A follower cannot pull away through a train still occupying the exit half. */
	for (auto &[id, r] : this->requests) {
		if (this->terminal) continue;
		if (!r.arrived || r.dwell != 0 || r.sectors != (r.forward ? 1U : 2U)) continue;
		if (const auto *ahead = this->Occupant(3 ^ r.sectors)) {
			r.blocker = ahead->id;
			r.aspect = UrbanAspect::Waiting;
		}
	}
	this->CheckCycles();
}

/** The approach decision also supplies the vehicle window status. */
StringID UrbanEntryError(const Train &train, TileIndex portal)
{
	const auto *hub = UrbanAtPortal(portal);
	if (hub == nullptr) return STR_NULL;
	const bool stop = train.current_order.ShouldStopAtStation(&train, hub->station);
	if (!stop && hub->terminal) return STR_URBAN_TERMINAL;
	const bool long_train = train.gcache.cached_total_length > 2 * UrbanStation::HALF;
	if (long_train && stop) return STR_URBAN_LENGTH;
	if (hub->group != UINT32_MAX && hub->group != train.group_id.base()) return STR_URBAN_DENIED;
	for (const auto &[id, other] : hub->requests) {
		if (id != train.index.base() && (long_train || other.length > 2 * UrbanStation::HALF)) return STR_URBAN_PATH;
	}
	if (!long_train) return STR_NULL;

	const auto &s = hub->Section();
	const bool forward = portal == s.Entry();
	const auto exit = forward ? s.Exit() : s.Entry();
	for (TileIndex end : {s.Entry(), s.Exit()}) {
		if (HasVehicleOnTile(end, [&](const Vehicle *v) { return v->type == VehicleType::Train && v->First() != &train; })) return STR_URBAN_PATH;
	}
	const auto dir = ReverseDiagDir(GetTunnelBridgeDirection(exit));
	const auto next = TileAddByDiagDir(exit, dir);
	if (!IsValidTile(next) || IsTileType(next, TileType::House) || IsTileType(next, TileType::Industry) || !IsTileOwner(next, train.owner)) return STR_URBAN_PATH;
	const auto status = GetTileTrackStatus(next, TransportType::Rail, RoadTramType::Invalid, ReverseDiagDir(dir));
	const auto reachable = status.trackdirs & DiagdirReachesTrackdirs(dir);
	if (reachable.None() || status.signals.Any(reachable) || EnsureNoVehicleOnGround(next).Failed()) return STR_URBAN_PATH;
	for (auto track : GetReservedTrackbits(next)) {
		if (GetTrainForReservation(next, track) != &train) return STR_URBAN_PATH;
	}
	return STR_NULL;
}

/** Commit both halves at the portal boundary. A transit has no platform stop position. */
bool AdmitUrbanTrain(Train &train, TileIndex portal)
{
	auto *hub = UrbanAtPortal(portal);
	if (hub == nullptr) return true;
	if (UrbanEntryError(train, portal) != STR_NULL) {
		train.cur_speed = train.subspeed = 0;
		train.progress = 255;
		return false;
	}
	if (train.gcache.cached_total_length > 2 * UrbanStation::HALF) {
		const auto id = train.index.base();
		auto &r = hub->requests.try_emplace(id, PlatformRequest{id, train.gcache.cached_total_length, portal == hub->Section().Entry(), train.group_id.base()}).first->second;
		r.sectors = 3;
		r.aspect = UrbanAspect::Reserved;
	}
	return true;
}

static int DistanceToStop(const UrbanStation &hub, const PlatformRequest &r, const Train &front)
{
	const int half = hub.Span() / 2;
	const int pos = hub.Position(front);
	int offset = r.sectors == (r.forward ? 1U : 2U) ? 0 : static_cast<int>(UrbanStation::HALF);
	if (r.sectors != 3) offset -= (UrbanStation::HALF - r.length) / 2;
	const int nose = (front.gcache.cached_veh_length + 1) / 2;
	return (r.forward ? half - pos : pos - half) + offset - nose;
}

int UrbanTrainSpeed(const Train *train)
{
	const auto *front = train->GetMovingFront();
	const auto *hub = UrbanAtPortal(front->tile);
	if (hub == nullptr || front->track != Track::Wormhole) return UINT16_MAX;
	auto it = hub->requests.find(train->index.base());
	if (it == hub->requests.end() || it->second.sectors == 0) return 0;
	if (it->second.arrived || it->second.length > 2 * UrbanStation::HALF) return UINT16_MAX;
	return std::max(12, 2 * DistanceToStop(*hub, it->second, *front));
}

bool AtUrbanStation(const Vehicle *front, StationID station)
{
	if (_urban_stations.empty() || front->type != VehicleType::Train) return false;
	const auto *hub = UrbanAtPortal(front->GetMovingFront()->tile);
	return hub != nullptr && hub->station == station && hub->requests.contains(front->index.base());
}

/** Called before movement, including the second update of a train tick. */
bool UrbanTrainStop(Train *train)
{
	const auto *front = train->GetMovingFront();
	if (front->track != Track::Wormhole) return false;
	auto *hub = UrbanAtPortal(front->tile);
	if (hub == nullptr) return false;
	const uint32_t id = train->index.base();
	auto &r = hub->requests.try_emplace(id, PlatformRequest{id, train->gcache.cached_total_length, front->tile == hub->Section().Entry(), train->group_id.base()}).first->second;
	if (r.length > 2 * UrbanStation::HALF) {
		if (r.sectors == 3) return false;
		/* A legacy train can already be waiting just inside the portal. */
		return !AdmitUrbanTrain(*train, front->tile);
	}
	if (r.sectors == 0) {
		r.group = train->group_id.base();
		train->cur_speed = train->subspeed = 0;
		return true;
	}
	if (!r.arrived) {
		const int distance = DistanceToStop(*hub, r, *front);
		if (distance > 0) {
			if (distance <= 64) r.aspect = UrbanAspect::Approach;
			return false;
		}
		r.arrived = true;
		r.aspect = UrbanAspect::Occupied;
		if (train->current_order.ShouldStopAtStation(train, hub->station)) {
			r.dwell = UrbanStation::DWELL;
			train->last_station_visited = hub->station;
			train->BeginLoading();
			return true;
		}
	}
	if (r.dwell != 0 || r.blocker != UINT32_MAX) {
		train->cur_speed = train->subspeed = 0;
		return true;
	}
	r.departed = true;
	return false;
}

bool TurnAtUrbanStation(const Train *train)
{
	const Train *front = train->GetMovingFront();
	if (front->track != Track::Wormhole) return false;
	const auto *hub = UrbanAtPortal(front->tile);
	if (hub == nullptr) return false;
	auto it = hub->requests.find(train->index.base());
	if (it == hub->requests.end()) return false;
	if (it->second.sectors == 0 && it->second.length > 2 * UrbanStation::HALF) {
		/* A legacy train already at the mouth must either obtain a safe transit
		 * or back out with its original order still active. */
		return UrbanEntryError(*train, front->tile) != STR_NULL;
	}
	if (!hub->terminal || !it->second.departed) return false;
	Direction dir = front->GetMovingDirection();
	return it->second.forward == (dir == Direction::SW || dir == Direction::SE);
}

void RestoreUrbanSpread(Station &station)
{
	for (const auto &[id, hub] : _urban_stations) {
		if (hub.station != station.index) continue;
		station.spread.Add(hub.Centre());
		for (auto entrance : hub.entrances) station.spread.Add(entrance);
	}
}

void UpdateUrbanCatchment(Station &station)
{
	for (const auto &[id, hub] : _urban_stations) {
		if (hub.station != station.index) continue;
		for (TileIndex entrance : hub.entrances) {
			for (TileIndex tile : TileArea(entrance, 1, 1).Expand(station.GetCatchmentRadius())) station.catchment_tiles.Add(tile);
		}
	}
}

/** One shared track with a siding at the first terminal. The short service turns at the transfer platform. */
uint32_t UrbanStation::MetroPosition() const
{
	if (this->running == 0) return 0;
	uint32_t end = this->Span() / (this->lines[this->running - 1].short_turn ? 2 : 1);
	return std::min(this->progress, 2 * end - this->progress);
}

void UrbanStation::TickMetro()
{
	if (this->lines.empty()) return;
	for (auto &line : this->lines) {
		if (line.delay > 0) --line.delay;
	}
	if (this->running == 0) {
		if (this->hold) return;
		for (uint i = 0; i < this->lines.size(); ++i) {
			uint idx = (this->next_line + i) % this->lines.size();
			auto &line = this->lines[idx];
			if (line.delay != 0) continue;
			this->running = idx + 1;
			this->next_line = (idx + 1) % this->lines.size();
			this->pause = 37;
			break;
		}
		return;
	}
	if (this->pause > 0) {
		--this->pause;
		return;
	}
	auto &line = this->lines[this->running - 1];
	line.phase += line.Speed();
	if (line.phase < 240) return;
	line.phase -= 240;
	const uint32_t end = this->Span() / (line.short_turn ? 2 : 1);
	++this->progress;
	if (this->progress == 2 * end) {
		++line.trips;
		this->onboard = 0;
		line.delay = line.interval / line.fleet;
		this->running = this->progress = 0;
	} else if (this->MetroPosition() == this->Span() / 2) {
		this->pause = 74;
		const auto passengers = GetCargoTypeByLabel(CT_PASSENGERS);
		if (passengers != INVALID_CARGO) {
			auto &goods = Station::Get(this->station)->goods[passengers];
			if (goods.HasData()) {
				auto boarded = goods.GetData().cargo.BoardMetroTransfers(this->station, 80 - this->onboard);
				this->onboard += boarded;
				this->transfers += boarded;
				if (boarded != 0) SetWindowDirty(WindowClass::StationView, this->station);
			}
		}
	} else if (this->progress == end) {
		this->onboard = 0;
		this->pause = 74;
	}
}

void UrbanRailTick()
{
	for (auto &[id, hub] : _urban_stations) {
		const auto &s = hub.Section();
		if (s.portals) {
			std::erase_if(hub.requests, [&](const auto &item) {
				const Train *train = Train::GetIfValid(VehicleID(item.first));
				if (train == nullptr || !train->IsFrontEngine()) return true;
				for (const Train *part = train; part != nullptr; part = part->Next()) {
					if (_underground_rail.AtPortal(part->tile) == &s) return false;
				}
				return true;
			});
			for (auto &[key, r] : hub.requests) {
				if (r.dwell > 0) --r.dwell;
			}
			if (!hub.requests.empty()) hub.Dispatch();
		} else if (!hub.lines.empty()) {
			const auto before = hub.MetroPosition();
			hub.TickMetro();
			if (before != hub.MetroPosition()) {
				auto dirty = [&](uint32_t p) {
					const int index = (p + TILE_SIZE / 2) / TILE_SIZE;
					for (int i = std::max(0, index - 2); i <= std::min(index + 2, static_cast<int>(s.Length()) - 1); ++i) MarkTileDirtyByTile(s.first + TileIndex(i * s.Step()));
				};
				dirty(before);
				dirty(hub.MetroPosition());
			}
		}
	}
}

static void UpdateStation(Station &station)
{
	station.spread.Clear();
	RestoreUrbanSpread(station);
	if (station.spread.IsEmpty()) {
		station.train_station.Clear();
		station.facilities.Reset(StationFacility::Train);
		station.AfterStationTileSetChange(false, StationType::Rail);
	} else {
		station.AfterStationTileSetChange(true, StationType::Rail);
	}
}

void RemoveUrbanOwner(Owner owner)
{
	std::set<StationID> stations;
	std::erase_if(_urban_stations, [&](const auto &item) {
		if (item.second.Section().owner != owner) return false;
		stations.insert(item.second.station);
		return true;
	});
	for (auto id : stations) UpdateStation(*Station::Get(id));
}

static bool Locked(const UndergroundSection &s)
{
	return s.portals && (HasTunnelBridgeReservation(s.Entry()) || HasTunnelBridgeReservation(s.Exit()) || TunnelBridgeIsFree(s.Entry(), s.Exit()).Failed());
}

/** An unconnected tunnel has its own metro track. Tracks with portals use the native railway. */
static CommandCost BuildUrban(DoCommandFlags flags, const UndergroundSection &s, bool signals, bool throat)
{
	if (UrbanAt(s.id) != nullptr || Locked(s)) return CommandCost(STR_URBAN_BUSY);
	UrbanStation hub{s.id};
	hub.signals = signals;
	const auto *piece = _alignments.Block(s.id);
	if (!hub.ValidPlatform(piece)) return CommandCost(STR_URBAN_BAD);
	CommandCost cost(ExpensesType::Construction, _price[Price::BuildStationRail] * 12 + (signals ? 2 * _price[Price::BuildSignals] : Money(0)));
	std::optional<TrackAlignment> throat_plan;
	if (throat) {
		if (piece != nullptr || !s.portals) return CommandCost(STR_URBAN_BAD);
		AlignmentSpec spec{s.first, 0, s.id, s.z16, static_cast<uint8_t>(s.AlongX() ? 0 : 2), AlignmentShape::ThreeWay};
		TrackAlignment plan{spec, s.owner, _alignments.NextID()};
		auto quote = _alignments.Plan(plan);
		if (quote.Failed() || !hub.ValidPlatform(&plan)) return CommandCost(STR_URBAN_BAD);
		cost.AddCost(std::move(quote));
		cost.AddCost(_price[Price::BuildStationRail] * 24);
		throat_plan = std::move(plan);
	}
	Station *station = nullptr;
	for (const auto &[id, other] : _urban_stations) {
		if (other.Section().owner == s.owner && other.Centre() == hub.Centre()) station = Station::Get(other.station);
	}
	if (station == nullptr) {
		auto result = CreateUrbanStation(flags, hub.Centre(), station);
		if (result.Failed()) return result;
	}
	if (flags.Test(DoCommandFlag::Execute)) {
		if (throat_plan) _alignments.Insert(std::move(*throat_plan));
		hub.station = station->index;
		_urban_stations.emplace(s.id, std::move(hub));
		UpdateStation(*station);
	}
	return cost;
}

static CommandCost ChangeUrban(DoCommandFlags flags, UrbanStation &hub, TileIndex tile, UrbanAction action, uint32_t value, uint32_t option)
{
	const auto &s = hub.Section();
	const bool execute = flags.Test(DoCommandFlag::Execute);
	Station *station = Station::Get(hub.station);
	CommandCost cost(ExpensesType::Construction);
	switch (action) {
		case UrbanAction::Remove:
			if (Locked(s) || !hub.requests.empty() || hub.running != 0) return CommandCost(STR_URBAN_BUSY);
			if (execute) {
				_urban_stations.erase(s.id);
				UpdateStation(*station);
			}
			break;
		case UrbanAction::Entrance: {
			if (!IsValidTile(tile) || DistanceMax(hub.Centre(), tile) > 5) return CommandCost(STR_URBAN_ENTRY_ERR);
			auto it = std::ranges::find(hub.entrances, tile);
			if (it == hub.entrances.end()) {
				if (hub.entrances.size() >= 4) return CommandCost(STR_URBAN_ENTRY_ERR);
				cost.AddCost(_price[Price::BuildStationRail]);
				if (execute) hub.entrances.push_back(tile);
			} else if (execute) {
				hub.entrances.erase(it);
			}
			if (execute) UpdateStation(*station);
			break;
		}
		case UrbanAction::Signals:
			if (value > 1 || Locked(s) || !hub.requests.empty() || hub.running != 0) return CommandCost(STR_URBAN_BUSY);
			if (value != 0 && !hub.signals) cost.AddCost(2 * _price[Price::BuildSignals]);
			if (execute) hub.signals = value != 0;
			break;
		case UrbanAction::Priority: {
			auto it = hub.requests.find(option);
			if (it == hub.requests.end() || value < 1 || value > 5) return CMD_ERROR;
			if (execute) it->second.priority = value;
			break;
		}
		case UrbanAction::Group:
			if (value != UINT32_MAX && value != DEFAULT_GROUP.base()) {
				if (value >= Group::GetPoolSize()) return CMD_ERROR;
				const Group *group = Group::GetIfValid(GroupID(value));
				if (group == nullptr || group->owner != s.owner || group->vehicle_type != VehicleType::Train) return CMD_ERROR;
			}
			if (execute) hub.group = value;
			break;
		case UrbanAction::Hold:
			if (s.portals || value > 1) return CMD_ERROR;
			if (execute) hub.hold = value != 0;
			break;
		case UrbanAction::Line:
			if (s.portals || value > 2 || hub.lines.size() >= UrbanStation::MAX_LINES) return CommandCost(STR_URBAN_INCOMPATIBLE);
			cost.AddCost(_price[Price::BuildStationRail] * 8);
			if (execute) hub.lines.push_back(MetroLine{value});
			break;
		case UrbanAction::ShortTurn:
		case UrbanAction::Interval:
		case UrbanAction::Fleet:
		case UrbanAction::MoveNode:
		case UrbanAction::Vehicle: {
			if (s.portals && action == UrbanAction::ShortTurn) {
				if (Locked(s) || !hub.requests.empty() || value > 1) return CommandCost(STR_URBAN_BUSY);
				if (execute) hub.terminal = value != 0;
				break;
			}
			if (option >= hub.lines.size()) return CMD_ERROR;
			auto &line = hub.lines[option];
			if (action == UrbanAction::ShortTurn) {
				if (hub.running == option + 1 || value > 1) return CommandCost(STR_URBAN_BUSY);
				if (execute) line.short_turn = value != 0;
			} else if (action == UrbanAction::Interval) {
				if (value < 74 || value > 1480) return CMD_ERROR;
				if (execute) line.interval = value;
			} else if (action == UrbanAction::Fleet) {
				if (value < 1 || value > 3) return CommandCost(STR_URBAN_INCOMPATIBLE);
				if (value > line.fleet) cost.AddCost(_price[Price::BuildStationRail] * 8 * (value - line.fleet));
				if (execute) line.fleet = value;
			} else if (action == UrbanAction::MoveNode) {
				if (value > 4) return CMD_ERROR;
				if (execute) line.node = value;
			} else {
				if (value > 2 || hub.running == option + 1) return CommandCost(STR_URBAN_INCOMPATIBLE);
				if (execute) {
					line.type = value;
					line.phase = 0;
				}
			}
			break;
		}
		default:
			return CMD_ERROR;
	}
	return cost;
}

CommandCost CmdManageUrbanRail(DoCommandFlags flags, TileIndex tile, uint32_t block, uint8_t action, uint32_t value, uint32_t option)
{
	const auto *s = _underground_rail.Get(block);
	if (s == nullptr || !Company::IsValidID(_current_company) || s->owner != _current_company) return CMD_ERROR;
	const auto kind = static_cast<UrbanAction>(action);
	if (tile != s->first && kind != UrbanAction::Entrance) return CMD_ERROR;
	auto *hub = UrbanAt(block);
	if (kind == UrbanAction::Station && (value > 1 || option > 1)) return CMD_ERROR;
	if (kind != UrbanAction::Station && hub == nullptr) return CMD_ERROR;
	auto result = kind == UrbanAction::Station ? BuildUrban(flags, *s, value != 0, option != 0) : ChangeUrban(flags, *hub, tile, kind, value, option);
	if (result.Succeeded() && flags.Test(DoCommandFlag::Execute)) {
		if (s->portals) YapfNotifyTrackLayoutChange(s->Entry(), s->AlongX() ? Track::X : Track::Y);
		InvalidateWindowData(WindowClass::UndergroundRail, 0);
		MarkWholeScreenDirty();
	}
	return result;
}
