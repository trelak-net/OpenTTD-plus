/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file bridge_signal.h Signals on rail bridges and straight rail ramps. */

#ifndef BRIDGE_SIGNAL_H
#define BRIDGE_SIGNAL_H

#include "signal_type.h"
#include "tile_type.h"
#include "track_type.h"
#include <map>

struct Train;

struct BridgeSignal {
	SignalType type;
	SignalVariant variant;
	uint8_t directions; ///< Bit 0 towards the south head, bit 1 towards the north head.
};

/** A bridge owns its signals. The tile below can have a separate railway. */
struct BridgeSignalSpan {
	TileIndex north, south;
	std::map<TileIndex, BridgeSignal> signals;
	bool north_busy = false, south_busy = false; ///< Occupancy outside the bridge, updated by the signal traversal.

	uint Count() const;
	bool Allows(TileIndex entrance) const;
	bool Free(TileIndex entrance, TileIndex signal, const Train *train = nullptr) const;
};

extern std::map<TileIndex, BridgeSignalSpan> _bridge_signals;
BridgeSignalSpan *GetBridgeSignals(TileIndex head);
bool IsSignalledBridgeEntrance(TileIndex tile, Trackdir td);
bool RestoreBridgeSignal(TileIndex north, TileIndex tile, BridgeSignal signal);
void DrawBridgeSignals(TileIndex head, TileIndex tile);

#endif /* BRIDGE_SIGNAL_H */
