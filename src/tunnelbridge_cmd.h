/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file tunnelbridge_cmd.h Command definitions related to tunnels and bridges. */

#ifndef TUNNELBRIDGE_CMD_H
#define TUNNELBRIDGE_CMD_H

#include "bridge_type.h"
#include "command_type.h"
#include "rail_type.h"
#include "road_type.h"
#include "transport_type.h"

enum class UndergroundMode : uint8_t {
	Build, ///< Require clear space.
	Join, ///< Extend a collinear section at its endpoint.
	Cross, ///< Cross another section without a connection.
};

CommandCost CmdBuildUndergroundRail(DoCommandFlags flags, TileIndex start, TileIndex end, int32_t z16, UndergroundMode mode);
CommandCost CmdRemoveUndergroundRail(DoCommandFlags flags, TileIndex start, uint32_t id);
CommandCost CmdBuildUndergroundPortals(DoCommandFlags flags, TileIndex start, uint32_t id);

DEF_CMD_TRAIT(Commands::BuildUndergroundRail, CmdBuildUndergroundRail, {}, CommandType::LandscapeConstruction)
DEF_CMD_TRAIT(Commands::RemoveUndergroundRail, CmdRemoveUndergroundRail, {}, CommandType::LandscapeConstruction)
DEF_CMD_TRAIT(Commands::BuildUndergroundPortals, CmdBuildUndergroundPortals, {}, CommandType::LandscapeConstruction)

CommandCost CmdBuildAlignment(DoCommandFlags flags, TileIndex tile, uint32_t previous, uint32_t block, int32_t z16, uint8_t heading, uint8_t shape, uint8_t radius, uint16_t length, int8_t grade, uint8_t way, bool left, bool platform, uint8_t route);
CommandCost CmdRemoveAlignment(DoCommandFlags flags, TileIndex tile, uint32_t id);
CommandCost CmdSetAlignmentRoute(DoCommandFlags flags, TileIndex tile, uint32_t id, uint8_t route);

DEF_CMD_TRAIT(Commands::BuildAlignment, CmdBuildAlignment, {}, CommandType::LandscapeConstruction)
DEF_CMD_TRAIT(Commands::RemoveAlignment, CmdRemoveAlignment, {}, CommandType::LandscapeConstruction)
DEF_CMD_TRAIT(Commands::SetAlignmentRoute, CmdSetAlignmentRoute, {}, CommandType::LandscapeConstruction)

CommandCost CmdManageCorridor(DoCommandFlags flags, TileIndex tile, TileIndex end, uint32_t settings, uint32_t id, uint8_t action, uint32_t value);
DEF_CMD_TRAIT(Commands::ManageCorridor, CmdManageCorridor, {}, CommandType::LandscapeConstruction)

CommandCost CmdManageInvestment(DoCommandFlags flags, TileIndex tile, uint32_t id, uint32_t revision, uint8_t action, uint32_t value, const std::string &text);
DEF_CMD_TRAIT(Commands::ManageInvestment, CmdManageInvestment, {}, CommandType::CompanySetting)

enum class UrbanAction : uint8_t {
	Station,
	Remove,
	Entrance,
	Signals,
	Priority,
	Group,
	Line,
	Fleet,
	ShortTurn,
	MoveNode,
	Interval,
	Vehicle,
	Hold,
};

CommandCost CmdManageUrbanRail(DoCommandFlags flags, TileIndex tile, uint32_t block, uint8_t action, uint32_t value, uint32_t option);
DEF_CMD_TRAIT(Commands::ManageUrbanRail, CmdManageUrbanRail, {}, CommandType::LandscapeConstruction)

CommandCost CmdBuildBridge(DoCommandFlags flags, TileIndex tile_end, TileIndex tile_start, TransportType transport_type, BridgeType bridge_type, RailType railtype, RoadType roadtype);
CommandCost CmdBuildTunnel(DoCommandFlags flags, TileIndex start_tile, TransportType transport_type, RailType railtype, RoadType roadtype);

DEF_CMD_TRAIT(Commands::BuildBridge, CmdBuildBridge, CommandFlags({CommandFlag::Deity, CommandFlag::Auto, CommandFlag::NoWater}), CommandType::LandscapeConstruction)
DEF_CMD_TRAIT(Commands::BuildTunnel, CmdBuildTunnel, CommandFlags({CommandFlag::Deity, CommandFlag::Auto}),                       CommandType::LandscapeConstruction)

void CcBuildBridge(Commands, const CommandCost &result, TileIndex end_tile, TileIndex tile_start, TransportType transport_type, BridgeType, RailType, RoadType);

#endif /* TUNNELBRIDGE_CMD_H */
