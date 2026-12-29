/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_design.h Shared rail design for the profile, plan view and template library. */

#ifndef RAIL_DESIGN_H
#define RAIL_DESIGN_H

#include "surface_rail.h"
#include "zoom_type.h"

struct Investment;
struct Corridor;

/** Heights are relative to the anchor in sixteenths of a level. */
struct RailLeg {
	AlignmentShape shape = AlignmentShape::Line;
	int length = 10;
	int radius = 5;
	bool left = false;
	bool locked = false;
	std::array<int, 8> heights{};
	bool operator==(const RailLeg &) const = default;
};

struct RailLayout {
	static constexpr uint MAX_LEGS = 24;
	static constexpr uint SLOTS = 32;
	TileIndex anchor = INVALID_TILE;
	int z = 0;
	uint heading = 0;
	uint tracks = 1;
	uint spacing = 1;
	bool mirror = false;
	bool traffic = false;
	uint slot = 0;
	uint version = 0;
	std::vector<RailLeg> legs{};

	bool operator==(const RailLayout &) const = default;
	bool Valid() const;
	int Offset(uint lane) const { return static_cast<int>(lane * this->spacing) * (this->mirror != this->traffic ? -1 : 1); }
	bool ToStages(Investment &project) const;
	void Reflect(bool x);
	void Detach() { this->slot = this->version = 0; }
	bool SetHeight(uint leg, uint lane, int height);
	bool Split(uint leg);
	bool Merge(uint leg);
	bool Smooth(uint leg, uint lane);
	bool Modernise();
	std::vector<uint32_t> Pack() const;
	std::string Encode() const;
	static std::optional<RailLayout> Decode(std::string_view text);
	static std::optional<RailLayout> Unpack(std::span<const uint32_t> words);
	static std::optional<RailLayout> FromInvestment(const Investment &p);
	static RailLayout FromCorridor(const Corridor &c);
	static RailLayout FromTrack(const TrackAlignment &track);
};

struct DesignHistory {
	RailLayout layout{};
	std::vector<RailLayout> undo{}, redo{};
	bool Edit(RailLayout next);
	bool Step(bool forward);
};

struct RailProject {
	uint32_t id;
	CompanyID owner;
	uint32_t revision = 1;
	RailLayout layout{};
	std::vector<uint32_t> installed{};
	Money paid = 0;
};

struct ProfileSample {
	TileIndex tile;
	int distance, z, speed, slope, curvature, capacity, ground;
	Money cost;
	bool obstacle;
	uint leg;
};

struct DesignPlan {
	AlignmentMap geometry{};
	SurfacePlan surface{};
	Money cost = 0;
	Money total = 0;
	bool valid = false;
	TileIndex conflict = INVALID_TILE;
	std::vector<std::vector<ProfileSample>> lanes{};
	std::vector<uint32_t> ids{};
	std::map<uint32_t, uint32_t> retained{};
};
DesignPlan PlanRailDesign(const RailLayout &layout, CompanyID owner, const RailProject *previous = nullptr);
extern std::map<uint32_t, RailProject> _rail_projects;
extern uint32_t _next_rail_project;
void TransferRailProjects(Owner from, Owner to);
CommandCost ManageRailDesign(DoCommandFlags flags, TileIndex tile, uint32_t id, uint32_t revision, uint8_t op, uint32_t value, const std::string &text);
struct RailLibrary {
	std::map<uint, RailLayout> slots{};
	bool Read(const std::string &path);
	bool Store(const std::string &path, uint slot, const RailLayout &layout);
	bool Refresh(RailLayout &instance) const;
};
void ShowRailDesign(const Investment *source = nullptr);
void DrawRailDesign(ZoomLevel zoom);

#endif /* RAIL_DESIGN_H */
