/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file bridge_signal.cpp Construction and section occupancy on rail bridges and ramps. */

#include "stdafx.h"
#include "bridge_signal.h"
#include "bridge_map.h"
#include "tunnelbridge_map.h"
#include "tunnelbridge.h"
#include "rail_cmd.h"
#include "rail_map.h"
#include "command_func.h"
#include "company_base.h"
#include "company_gui.h"
#include "train.h"
#include "vehicle_func.h"
#include "pathfinder/yapf/yapf_cache.h"
#include "table/strings.h"

#include "safeguards.h"

std::map<TileIndex, BridgeSignalSpan> _bridge_signals;

static TileIndex NorthHead(TileIndex head)
{
	const auto dir = GetTunnelBridgeDirection(head);
	return dir == AxisToDiagDir(DiagDirToAxis(dir)) ? head : GetOtherBridgeEnd(head);
}

BridgeSignalSpan *GetBridgeSignals(TileIndex head)
{
	if (_bridge_signals.empty() || !IsValidTile(head) || !IsBridgeTile(head)) return nullptr;
	auto it = _bridge_signals.find(NorthHead(head));
	return it == _bridge_signals.end() ? nullptr : &it->second;
}

bool IsSignalledBridgeEntrance(TileIndex tile, Trackdir td)
{
	return GetBridgeSignals(tile) != nullptr && TrackdirToExitdir(td) == GetTunnelBridgeDirection(tile);
}

uint BridgeSignalSpan::Count() const
{
	uint count = 0;
	for (const auto &[tile, signal] : this->signals) count += CountBits(signal.directions);
	return count;
}

bool BridgeSignalSpan::Allows(TileIndex entrance) const
{
	const int bit = entrance == this->north ? 1 : 2;
	for (const auto &[tile, signal] : this->signals) {
		if (signal.type != SignalType::Path && !(signal.directions & bit)) return false;
	}
	return true;
}

/** A signal protects the tiles past it, up to and including the next signal.
 * INVALID_TILE denotes the approach from the adjoining ground track. Vehicles
 * inside a span stay in the spatial index of one of its two heads. */
bool BridgeSignalSpan::Free(TileIndex entrance, TileIndex signal, const Train *train) const
{
	const bool forward = entrance == this->north;
	auto low = this->north, high = this->south;
	if (signal == INVALID_TILE) {
		if (!this->Allows(entrance)) return false;
		if (forward)
			high = this->signals.begin()->first;
		else
			low = this->signals.rbegin()->first;
	} else if (forward) {
		low = signal + TileOffsByDiagDir(GetTunnelBridgeDirection(entrance));
		auto next = this->signals.upper_bound(signal);
		if (next != this->signals.end())
			high = next->first;
		else if (this->south_busy)
			return false;
	} else {
		high = signal + TileOffsByDiagDir(GetTunnelBridgeDirection(entrance));
		auto next = this->signals.lower_bound(signal);
		if (next != this->signals.begin())
			low = std::prev(next)->first;
		else if (this->north_busy)
			return false;
	}

	for (TileIndex head : {this->north, this->south}) {
		for (const Vehicle *v : VehiclesOnTile(head)) {
			if (v->type != VehicleType::Train || v->First() == train) continue;
			/* Keep opposing traffic off the entire single track. */
			if (DirToDiagDir(Train::From(v)->GetMovingDirection()) != GetTunnelBridgeDirection(entrance)) return false;
			const auto tile = TileVirtXY(v->x_pos, v->y_pos);
			if (tile >= low && tile <= high) return false;
		}
	}
	return true;
}

static bool OnSpan(TileIndex tile, TileIndex north, TileIndex south)
{
	return tile >= north && tile <= south && (TileX(north) == TileX(south) ? TileX(tile) == TileX(north) : TileY(tile) == TileY(north));
}

bool RestoreBridgeSignal(TileIndex north, TileIndex tile, BridgeSignal signal)
{
	if (!IsValidTile(north) || !IsBridgeTile(north) || GetTunnelBridgeTransportType(north) != TransportType::Rail) return false;
	if (signal.type >= SignalType::End || signal.variant >= SignalVariant::End || signal.directions == 0 || signal.directions > (IsPbsSignal(signal.type) ? 2 : 3)) return false;
	const auto dir = GetTunnelBridgeDirection(north);
	if (dir != AxisToDiagDir(DiagDirToAxis(dir))) return false;
	auto it = _bridge_signals.find(north);
	if (it == _bridge_signals.end()) {
		auto south = north;
		do {
			south = TileAddByDiagDir(south, dir);
			if (!IsValidTile(south)) return false;
		} while (IsBridgeAbove(south) && GetBridgeAxis(south) == DiagDirToAxis(dir));
		if (!IsBridgeTile(south) || GetTunnelBridgeDirection(south) != ReverseDiagDir(dir) || GetTunnelBridgeTransportType(south) != TransportType::Rail) return false;
		it = _bridge_signals.try_emplace(north, north, south).first;
	}
	return OnSpan(tile, north, it->second.south) && it->second.signals.emplace(tile, signal).second;
}

static SignalVariant ToggleVariant(SignalVariant variant)
{
	return variant == SignalVariant::Electric ? SignalVariant::Semaphore : SignalVariant::Electric;
}

/** Edit one signal or drag along a single deck. Validate both endpoints before
 * changing the signal map. Never infer the structure from the ground track. */
static CommandCost EditBridgeSignals(DoCommandFlags flags, TileIndex start, TileIndex end, TileIndex head, SignalType type, SignalVariant variant, uint8_t spacing, bool remove, bool convert, bool ctrl, SignalType cycle_start, SignalType cycle_stop, uint8_t copy)
{
	if (type >= SignalType::End || variant >= SignalVariant::End || cycle_start > cycle_stop || cycle_stop >= SignalType::End || spacing == 0 || spacing > 20) return CMD_ERROR;
	if (!IsValidTile(head) || !IsBridgeTile(head) || GetTunnelBridgeTransportType(head) != TransportType::Rail) return CMD_ERROR;
	const auto other = GetOtherBridgeEnd(head);
	const auto [north, south] = std::minmax(head, other);
	if (!OnSpan(start, north, south) || !OnSpan(end, north, south)) return CMD_ERROR;
	auto check = CheckTileOwnership(head);
	if (check.Failed()) return check;
	check = TunnelBridgeIsFree(head, other);
	if (check.Failed()) return check;
	if (HasTunnelBridgeReservation(head) || HasTunnelBridgeReservation(other)) return CommandCost(STR_ERROR_TRAIN_IN_THE_WAY);

	auto it = _bridge_signals.find(north);
	BridgeSignalSpan span{north, south, {}};
	if (it != _bridge_signals.end()) span = it->second;
	const auto old_count = span.Count();
	const bool drag = start != end || copy != 0;
	const auto step = TileOffsByDiagDir(GetTunnelBridgeDirection(start <= end ? north : south));
	BridgeSignal value{type, ctrl && !drag ? ToggleVariant(variant) : variant, static_cast<uint8_t>(IsPbsSignal(type) ? (start <= end ? 1 : 2) : 3)};
	if (copy > (IsPbsSignal(type) ? 2 : 3)) return CMD_ERROR;
	if (copy != 0)
		value.directions = copy;
	else if (drag && span.signals.contains(start))
		value = span.signals.at(start);
	CommandCost cost(ExpensesType::Construction);
	uint distance = 0;
	for (auto tile = start;; tile += step, ++distance) {
		auto found = span.signals.find(tile);
		if (remove) {
			if (span.signals.erase(tile)) cost.AddCost(_price[Price::ClearSignals]);
		} else if (found == span.signals.end()) {
			if (convert) return CommandCost(STR_ERROR_THERE_ARE_NO_SIGNALS);
			if (distance % spacing == 0) {
				span.signals.emplace(tile, value);
				cost.AddCost(_price[Price::BuildSignals]);
			}
		} else if (!drag) {
			auto &cur = found->second;
			if (convert) {
				const auto replacement = ctrl ? ToggleVariant(cur.variant) : variant;
				if (cur.variant != replacement) cost.AddCost(_price[Price::ClearSignals] + _price[Price::BuildSignals]);
				cur.variant = replacement;
				if (!ctrl) cur.type = type;
			} else if (ctrl) {
				const auto next = static_cast<SignalType>(to_underlying(cur.type) + 1);
				cur.type = next < cycle_start || next > cycle_stop ? cycle_start : next;
			} else if (--cur.directions == 0) {
				cur.directions = IsPbsSignal(cur.type) ? 2 : 3;
			}
			if (IsPbsSignal(cur.type) && cur.directions == 3) cur.directions = 1;
		}
		if (tile == end) break;
	}
	if (remove && span.Count() == old_count) return CommandCost(STR_ERROR_THERE_ARE_NO_SIGNALS);
	if (flags.Test(DoCommandFlag::Execute)) {
		const auto owner = GetTileOwner(head);
		auto &total = Company::Get(owner)->infrastructure.signal;
		total = total - old_count + span.Count();
		if (span.signals.empty())
			_bridge_signals.erase(north);
		else
			_bridge_signals.insert_or_assign(north, std::move(span));
		DirtyCompanyInfrastructureWindows(owner);
		MarkBridgeDirty(head);
		for (auto t : {north, south}) {
			AddSideToSignalBuffer(t, DiagDirection::Invalid, owner);
			YapfNotifyTrackLayoutChange(t, DiagDirToDiagTrack(GetTunnelBridgeDirection(t)));
		}
	}
	return cost;
}

CommandCost CmdBridgeSignals(DoCommandFlags flags, TileIndex start, TileIndex end, TileIndex head, SignalType type, SignalVariant variant, uint8_t spacing, bool remove, bool convert, bool ctrl, SignalType cycle_start, SignalType cycle_stop)
{
	return EditBridgeSignals(flags, start, end, head, type, variant, spacing, remove, convert, ctrl, cycle_start, cycle_stop, 0);
}

/** Carry the spacing and direction of an approach track across a deck. */
CommandCost DragBridgeSignals(DoCommandFlags flags, TileIndex start, TileIndex end, TileIndex head, SignalType type, SignalVariant variant, uint8_t spacing, bool remove, uint8_t directions)
{
	return EditBridgeSignals(flags, start, end, head, type, variant, spacing, remove, false, false, SignalType::Block, SignalType::PathOneWay, directions);
}
