/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file investment.h Staged main line projects and incremental route calculation. */

#ifndef INVESTMENT_H
#define INVESTMENT_H

#include "corridor.h"

enum class ProjectAction : uint8_t {
	New,
	Copy,
	Delete,
	Rename,
	Point,
	Undo,
	Redo,
	Strategy,
	Level,
	Width,
	Exclude,
	Lock,
	Calculate,
	Cancel,
	Quote,
	Reserve,
	Keep,
	Automatic,
	Stage,
	All,
	Affordable,
	Speed,
	Visible,
	DesignQuote,
	DesignSave,
	DesignAdopt,
	DesignBuild,
	DesignDelete,
};
enum class RouteStrategy : uint8_t {
	Cheap,
	Fast,
	Flat,
	Underground,
	Balanced,
	End
};

struct ConstructionStage {
	CorridorSpec spec;
	Track curve = Track::Invalid;
	TileIndex corner = INVALID_TILE;
	Money cost = 0;
	Money credit = 0;
	uint32_t built = 0;
	bool locked = false;
	std::vector<uint32_t> terrain{};
	uint Length() const { return this->spec.Length() + (this->corner != INVALID_TILE); }
	bool Contains(TileIndex tile) const;

	/** Visit sites in the same order for pricing, conflict checks and reservations. */
	void ForEachSite(auto proc) const
	{
		for (uint i = 0; i < this->spec.Length(); ++i) {
			for (uint lane = 0; lane < this->spec.Width(); ++lane) proc(this->spec.At(i, this->spec.Offset(lane)));
		}
		if (this->corner != INVALID_TILE) proc(this->corner);
	}
};

struct Forecast {
	uint length = 0;
	uint seconds = 0;
	uint maximum = 0;
	uint average = 0;
	uint brakes = 0;
	uint demand = 0;
	Money net = 0;
	Money upkeep = 0;
	std::vector<uint> speeds{};
};

struct Investment {
	uint32_t id;
	CompanyID owner;
	uint32_t revision = 1;
	std::string name{};
	std::vector<TileIndex> points{};
	std::vector<TileIndex> redo{};
	std::vector<ConstructionStage> stages{};
	TileIndex excluded = INVALID_TILE;
	uint width = 1;
	uint speed = 160;
	RouteStrategy strategy = RouteStrategy::Balanced;
	int level = 0; ///< 0 automatic, 1 ground, 2 viaduct, 3 tunnel.
	Money keep = 0;
	bool automatic = false;
	bool visible = true;
	uint done = 0;
	bool failed = false;
	TileIndex obstacle = INVALID_TILE;

	static constexpr uint MAX_POINTS = 24;
	static constexpr uint MAX_LENGTH = 8192;
	static constexpr uint MAX_PROJECTS = 256;
	Money Cost(bool remaining) const;
	Money Credit() const;
	Money Fee() const;
	bool Editable() const { return this->done == 0 && this->Credit() == 0; }
	Forecast Predict() const;
};

struct RouteCalculation {
	uint32_t revision;
	uint step = 0;
	int64_t score = INT64_MAX;
	TileIndex conflict = INVALID_TILE;
	std::vector<ConstructionStage> best{};
	static constexpr uint OPTIONS = 4;
};

extern std::map<uint32_t, Investment> _investments;
extern std::map<uint32_t, RouteCalculation> _calculations;
extern uint32_t _next_investment;
void ClearInvestments();
void TransferInvestments(Owner from, Owner to);
void UpdateInvestments();
bool CanBuildProject();
bool ProjectHasFunds(Money cash, Money keep, Money price);
bool ReservedSpace(TileIndex tile, int low, int high);
void IndexReservations();
TileIndex ProjectConflict(const Investment &p);
void ShowInvestmentWindow(uint32_t selected = 0);
void DrawInvestments(ZoomLevel zoom);

#endif /* INVESTMENT_H */
