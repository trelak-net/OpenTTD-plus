/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground_gui.cpp Absolute level selection and underground rail construction. */

#include "stdafx.h"
#include "urban_rail.h"
#include "alignment.h"
#include "group.h"
#include "station_func.h"

#include <set>

#include "underground_gui.h"
#include "underground.h"
#include "command_func.h"
#include "core/random_func.hpp"
#include "gfx_func.h"
#include "landscape.h"
#include "palette_func.h"
#include "settings_type.h"
#include "strings_func.h"
#include "train.h"
#include "tunnelbridge_map.h"
#include "tilehighlight_func.h"
#include "vehicle_func.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include "table/sprites.h"
#include "table/strings.h"

#include "safeguards.h"

enum UndergroundWidgets : WidgetID {
	WID_UR_DOWN,
	WID_UR_LEVEL,
	WID_UR_UP,
	WID_UR_PICK,
	WID_UR_LINE,
	WID_UR_JOIN,
	WID_UR_CROSS,
	WID_UR_STATUS,
	WID_UR_BUILD,
	WID_UR_REMOVE,
	WID_UR_PORTALS,
	WID_UR_FOLLOW,
	WID_UR_AUTO,
	WID_UR_SURFACE,
	WID_UR_LAYER,
	WID_UR_CUT,
	WID_UR_XRAY,
	WID_UR_GEOMETRY,
	WID_UR_CONTINUE,
	WID_UR_ROUTE,
	WID_UR_PREV_SHAPE,
	WID_UR_SHAPE,
	WID_UR_NEXT_SHAPE,
	WID_UR_HEADING,
	WID_UR_SIDE,
	WID_UR_WAY,
	WID_UR_DEC_RADIUS,
	WID_UR_RADIUS,
	WID_UR_INC_RADIUS,
	WID_UR_DEC_SPAN,
	WID_UR_SPAN,
	WID_UR_INC_SPAN,
	WID_UR_DEC_GRADE,
	WID_UR_GRADE,
	WID_UR_INC_GRADE,
	WID_UR_FIT,
	WID_UR_PLATFORM,
	WID_UR_SPEED,
	WID_UR_DETAILS,
	WID_UR_STATION,
	WID_UR_ENTRY,
	WID_UR_SIGNALS,
	WID_UR_DEMOLISH,
	WID_UR_SERVICE,
	WID_UR_FLEET,
	WID_UR_GROUP,
	WID_UR_TURN,
	WID_UR_INTERVAL,
	WID_UR_NODE,
	WID_UR_HOLD,
	WID_UR_DIAGRAM,
};

static int FollowHeight(TileIndex portal, const Train &front)
{
	if (const auto *point = TrainAlignmentPoint(&front)) return point->z16;
	if (const auto *block = _underground_rail.AtPortal(portal)) return block->z16;
	return GetTileZ(portal) * Z16_LEVEL;
}

struct UndergroundRailWindow : Window {
	UndergroundOverlay overlay{};
	WidgetID tool = INVALID_WIDGET;
	std::string status;
	std::optional<Money> portal_cost;
	VehicleID train = VehicleID::Invalid();

	AlignmentSpec plan{};
	std::optional<TrackAlignment> preview;
	std::string details;
	std::string speed;

	bool auto_signals = true;
	uint32_t line = 0;
	uint32_t selected_train = UINT32_MAX;

	const PlatformRequest *SelectedRequest(const UrbanStation &hub) const
	{
		if (hub.requests.empty()) return nullptr;
		auto it = hub.requests.find(this->selected_train);
		return it == hub.requests.end() ? &hub.requests.begin()->second : &it->second;
	}

	uint32_t LineIndex(const UrbanStation &hub) const
	{
		return this->line < hub.lines.size() ? this->line : 0;
	}

	void UpdateUrban()
	{
		const auto *section = _underground_rail.Get(this->overlay.selected);
		const auto *hub = UrbanAt(this->overlay.selected);
		const bool metro = hub != nullptr && !hub->Section().portals;
		const bool trains = hub != nullptr && !metro && !hub->requests.empty();
		const bool service = metro && !hub->lines.empty();
		this->SetWidgetDisabledState(WID_UR_STATION, section == nullptr);
		this->SetWidgetDisabledState(WID_UR_ENTRY, hub == nullptr);
		this->SetWidgetLoweredState(WID_UR_ENTRY, this->tool == WID_UR_ENTRY);
		this->SetWidgetLoweredState(WID_UR_SIGNALS, hub == nullptr ? this->auto_signals : hub->signals);
		this->SetWidgetDisabledState(WID_UR_DEMOLISH, hub == nullptr);
		this->SetWidgetDisabledState(WID_UR_SERVICE, !service && !trains);
		this->SetWidgetDisabledState(WID_UR_FLEET, !service && !trains);
		this->SetWidgetDisabledState(WID_UR_GROUP, hub == nullptr || (metro && hub->lines.size() >= UrbanStation::MAX_LINES));
		this->SetWidgetDisabledState(WID_UR_TURN, hub == nullptr || (metro && !service));
		this->SetWidgetLoweredState(WID_UR_TURN, hub != nullptr && (metro ? service && hub->lines[this->LineIndex(*hub)].short_turn : hub->terminal));
		this->SetWidgetDisabledState(WID_UR_INTERVAL, !service);
		this->SetWidgetDisabledState(WID_UR_NODE, !service);
		this->SetWidgetDisabledState(WID_UR_HOLD, !service);
		this->SetWidgetLoweredState(WID_UR_HOLD, service && hub->hold);
		this->SetWidgetDisabledState(WID_UR_GEOMETRY, hub != nullptr);
		if (hub != nullptr) {
			this->DisableWidget(WID_UR_REMOVE);
			this->DisableWidget(WID_UR_PORTALS);
			this->status = GetString(this->tool == WID_UR_ENTRY ? STR_URBAN_ENTRY_TIP : STR_URBAN_SELECTED, hub->station, hub->entrances.size());
		}
	}

	std::string UrbanLabel(WidgetID widget) const
	{
		const auto *hub = UrbanAt(this->overlay.selected);
		const bool metro = hub != nullptr && !hub->Section().portals;
		const auto *r = hub == nullptr ? nullptr : this->SelectedRequest(*hub);
		const auto *l = !metro || hub->lines.empty() ? nullptr : &hub->lines[this->LineIndex(*hub)];
		switch (widget) {
			case WID_UR_SERVICE:
				if (metro) return GetString(STR_URBAN_LINE, this->LineIndex(*hub) + 1);
				return GetString(STR_URBAN_VEHICLE, r == nullptr ? "—" : fmt::format("{}", r->id));
			case WID_UR_FLEET:
				if (metro) return GetString(STR_URBAN_FLEET, l == nullptr ? 0 : l->fleet);
				return GetString(STR_URBAN_PRIORITY, r == nullptr ? 3 : r->priority);
			case WID_UR_GROUP:
				if (metro) return GetString(STR_URBAN_ADD);
				return GetString(STR_URBAN_GROUP, hub == nullptr || hub->group == UINT32_MAX ? "*" : fmt::format("{}", hub->group));
			case WID_UR_INTERVAL:
				return GetString(STR_URBAN_INTERVAL, l == nullptr ? 222 : l->interval);
			default:
				return {};
		}
	}

	void ClickUrban(WidgetID widget)
	{
		const auto *section = _underground_rail.Get(this->overlay.selected);
		const auto *hub = UrbanAt(this->overlay.selected);
		if (widget == WID_UR_SIGNALS && hub == nullptr) {
			this->auto_signals = !this->auto_signals;
			this->Refresh();
			return;
		}
		if (section == nullptr) return;
		auto post = [&](UrbanAction action, uint32_t value = 0, uint32_t option = 0) {
			return Command<Commands::ManageUrbanRail>::Post(STR_URBAN_ERROR, section->first, section->id, to_underlying(action), value, option);
		};
		if (widget == WID_UR_STATION) {
			if (hub != nullptr) {
				ShowStationViewWindow(hub->station);
			} else if (post(UrbanAction::Station, this->auto_signals, IsCtrlPressed())) {
				if (const auto *piece = _alignments.Block(section->id)) this->overlay.geometry = piece->id;
			}
			this->Refresh();
			return;
		}
		if (hub == nullptr) return;
		const auto idx = this->LineIndex(*hub);
		const auto *l = hub->lines.empty() ? nullptr : &hub->lines[idx];
		const auto *r = this->SelectedRequest(*hub);
		switch (widget) {
			case WID_UR_ENTRY:
				this->tool = this->tool == WID_UR_ENTRY ? WID_UR_PICK : WID_UR_ENTRY;
				break;
			case WID_UR_SIGNALS:
				post(UrbanAction::Signals, !hub->signals);
				break;
			case WID_UR_DEMOLISH:
				if (post(UrbanAction::Remove)) this->tool = WID_UR_PICK;
				break;
			case WID_UR_SERVICE:
				if (r != nullptr) {
					auto it = hub->requests.upper_bound(r->id);
					this->selected_train = it == hub->requests.end() ? hub->requests.begin()->first : it->first;
				} else if (l != nullptr) {
					if (IsCtrlPressed())
						post(UrbanAction::Vehicle, (l->type + 1) % 3, idx);
					else
						this->line = (idx + 1) % hub->lines.size();
				}
				break;
			case WID_UR_FLEET:
				if (l != nullptr) post(UrbanAction::Fleet, l->fleet % 3 + 1, idx);
				if (r != nullptr) post(UrbanAction::Priority, r->priority % 5 + 1, r->id);
				break;
			case WID_UR_GROUP:
				if (section->portals) {
					uint32_t next = UINT32_MAX;
					for (const auto *group : Group::Iterate()) {
						if (group->owner != _local_company || group->vehicle_type != VehicleType::Train) continue;
						if (hub->group == UINT32_MAX || group->index.base() > hub->group) {
							next = group->index.base();
							break;
						}
					}
					if (next == UINT32_MAX && hub->group != DEFAULT_GROUP.base()) next = DEFAULT_GROUP.base();
					post(UrbanAction::Group, next);
				} else {
					this->line = static_cast<uint32_t>(hub->lines.size());
					post(UrbanAction::Line, IsCtrlPressed() ? 2 : 1);
				}
				break;
			case WID_UR_TURN:
				post(UrbanAction::ShortTurn, section->portals ? !hub->terminal : l != nullptr && !l->short_turn, idx);
				break;
			case WID_UR_INTERVAL:
				if (l != nullptr) post(UrbanAction::Interval, l->interval % 740 + 74, idx);
				break;
			case WID_UR_NODE:
				if (l != nullptr) post(UrbanAction::MoveNode, (l->node + 1) % 5, idx);
				break;
			case WID_UR_HOLD:
				post(UrbanAction::Hold, !hub->hold);
				break;
			case WID_UR_DIAGRAM:
				ScrollMainWindowToTile(hub->Centre(), true);
				break;
		}
		this->Refresh();
	}

	void DrawUrban(const Rect &r) const
	{
		const auto *hub = UrbanAt(this->overlay.selected);
		GfxFillRect(r, PC_VERY_DARK_BLUE);
		if (hub == nullptr) {
			DrawString(r, GetString(STR_ALIGNMENT_HINT), TextColour::Silver, {AlignmentH::Centre, AlignmentV::Middle});
			return;
		}
		const int cx = (r.left + r.right) / 2;
		const int y = r.top + 15;
		const int a = r.left + 20;
		const int b = r.right - 20;
		auto node = [&](int x, int h) {
			GfxFillRect(x - 4, h - 4, x + 4, h + 4, PC_WHITE);
			GfxFillRect(x - 2, h - 2, x + 2, h + 2, PC_VERY_DARK_BLUE);
		};
		if (!hub->Section().portals) {
			for (size_t i = 0; i < hub->lines.size(); ++i) {
				const auto &l = hub->lines[i];
				const int h = y - 5 + 10 * i;
				int x = cx + (l.node == 0 ? 0 : (static_cast<int>(l.node) * 2 - 5) * 15);
				GfxDrawLine(a, h, l.short_turn ? x : b, h, i == 0 ? PC_LIGHT_BLUE : PC_ORANGE, 4);
				node(a, h);
				node(x, h);
				if (!l.short_turn) node(b, h);
			}
			if (hub->lines.empty()) {
				DrawString(r, STR_URBAN_ADD, TextColour::White, {AlignmentH::Centre, AlignmentV::Middle});
			} else {
				const auto idx = this->LineIndex(*hub);
				const auto &l = hub->lines[idx];
				DrawString(r.left, r.right, y + 15, GetString(STR_URBAN_METRO, idx + 1, l.Speed(), l.trips, hub->transfers), TextColour::White, {AlignmentH::Centre});
			}
			return;
		}
		auto sector = [&](uint32_t mask, int x1, int x2) {
			const auto *p = hub->Occupant(mask);
			PixelColour colour = p == nullptr ? PC_GREEN : p->arrived ? PC_RED
																	  : PC_YELLOW;
			GfxFillRect(x1, y - 7, x2, y + 7, colour);
			auto text = fmt::format("{}   {}", mask == 1 ? "A" : "B", p == nullptr ? "—" : fmt::format("#{}", p->id));
			DrawString(x1, x2, y - 6, text, TextColour::White, {AlignmentH::Centre});
		};
		sector(1, a, cx - 3);
		sector(2, cx + 3, b);
		const auto *p = this->SelectedRequest(*hub);
		if (p == nullptr) {
			DrawString(r.left, r.right, y + 14, GetString(STR_URBAN_SUMMARY, 1, std::string("—"), std::string("—"), hub->entrances.size()), TextColour::White, {AlignmentH::Centre});
			return;
		}
		static constexpr StringID status[] = {STR_URBAN_FREE, STR_URBAN_SLOW, STR_URBAN_RESERVED, STR_URBAN_STOP, STR_URBAN_WAIT, STR_URBAN_DENIED, STR_URBAN_LONG, STR_URBAN_CYCLE};
		auto name = GetString(status[to_underlying(p->aspect)], p->blocker);
		auto text = fmt::format("#{}   {}    {}    P{}    {}/12", p->id, p->forward ? ">" : "<", name, p->Rank(), CeilDiv(p->length, TILE_SIZE));
		DrawString(r.left, r.right, y + 14, text, TextColour::White, {AlignmentH::Centre});
	}

	static std::string Height(int z)
	{
		return fmt::format("{}", static_cast<double>(z) / Z16_LEVEL);
	}

	const AlignmentSpec &DisplayedPlan() const
	{
		if (const auto *selected = _alignments.Get(this->overlay.geometry)) return selected->spec;
		if (const auto *section = _underground_rail.AtPortal(GetMainWindow()->viewport->followed_tunnel)) {
			if (const auto *piece = _alignments.Block(section->id)) return piece->spec;
		}
		return this->plan;
	}

	void Describe(const TrackAlignment &piece)
	{
		const auto &path = piece.Active();
		const auto length = fmt::format("{:.2f}", static_cast<double>(path.size() - 1) / TILE_SIZE);
		const auto a = path.front().z16;
		const auto b = path.back().z16;
		this->details = GetString(STR_ALIGNMENT_DETAILS, length, Height(a), Height(b), Height(b - a));
		const auto limit = std::ranges::min_element(path, {}, &AlignmentPoint::limit)->limit;
		this->speed = limit == UINT16_MAX ? "—" : fmt::format("{} km/h", limit);
	}

	void UpdateGeometry()
	{
		auto &view = this->overlay;
		view.preview = nullptr;
		this->preview.reset();
		this->details = GetString(STR_ALIGNMENT_DETAILS_EMPTY);
		this->speed.clear();
		const auto *chosen = _alignments.Get(view.geometry);
		const bool edit = this->tool == WID_UR_GEOMETRY;
		const auto &s = this->DisplayedPlan();
		this->SetWidgetLoweredState(WID_UR_GEOMETRY, edit);
		this->SetWidgetLoweredState(WID_UR_PLATFORM, s.platform);
		this->SetWidgetDisabledState(WID_UR_CONTINUE, chosen == nullptr || s.block != 0);
		this->SetWidgetDisabledState(WID_UR_ROUTE, AlignmentRouteCount(s.shape) < 2 || (!edit && chosen == nullptr));
		for (WidgetID widget = WID_UR_PREV_SHAPE; widget <= WID_UR_PLATFORM; ++widget) this->SetWidgetDisabledState(widget, !edit);
		this->SetWidgetDisabledState(WID_UR_HEADING, !edit || s.block != 0 || s.previous != 0);
		this->SetWidgetDisabledState(WID_UR_WAY, !edit || s.block != 0 || s.previous != 0);
		this->SetWidgetDisabledState(WID_UR_DEC_SPAN, !edit || s.block != 0 || s.length <= 1);
		this->SetWidgetDisabledState(WID_UR_INC_SPAN, !edit || s.block != 0 || s.length >= 512);
		this->SetWidgetDisabledState(WID_UR_PLATFORM, !edit || s.block != 0 || s.way != AlignmentWay::Rail);
		this->SetWidgetDisabledState(WID_UR_FIT, !edit || view.start == INVALID_TILE || s.shape == AlignmentShape::Line || s.shape == AlignmentShape::Classic || s.shape == AlignmentShape::Crossing);
		if (chosen != nullptr) {
			this->Describe(*chosen);
			const auto removal = Command<Commands::RemoveAlignment>::Do({}, s.tile, chosen->id);
			this->SetWidgetDisabledState(WID_UR_REMOVE, removal.Failed());
			const bool can_route = AlignmentRouteCount(s.shape) > 1 && Command<Commands::SetAlignmentRoute>::Do({}, s.tile, chosen->id, s.route).Succeeded();
			this->SetWidgetDisabledState(WID_UR_ROUTE, !can_route);
			if (removal.Succeeded()) {
				const Money cost = removal.GetCost();
				this->status = cost < 0 ? GetString(STR_UNDERGROUND_REFUND, chosen->id, -cost) : GetString(STR_UNDERGROUND_SELECTED, chosen->id, cost);
			} else {
				this->status = GetString(s.block == 0 ? STR_ALIGNMENT_REMOVE_END : STR_ALIGNMENT_LOCKED);
			}
			return;
		}
		if (const auto *section = _underground_rail.AtPortal(GetMainWindow()->viewport->followed_tunnel)) {
			if (const auto *piece = _alignments.Block(section->id)) this->Describe(*piece);
			return;
		}
		if (!edit || view.view == UndergroundView::Surface || GetMainWindow()->viewport->followed_tunnel != INVALID_TILE) return;
		this->status = GetString(STR_ALIGNMENT_HINT);
		if (view.start == INVALID_TILE) return;
		this->plan.tile = view.start;
		this->plan.z16 = view.z16;
		this->preview.emplace(TrackAlignment{this->plan, _local_company, _alignments.NextID()});
		const auto quote = _alignments.Plan(*this->preview);
		view.valid = quote.Succeeded();
		if (view.valid) {
			view.preview = &*this->preview;
			this->Describe(*this->preview);
			this->status = GetString(STR_UNDERGROUND_COST, quote.GetCost());
		} else {
			const auto error = quote.GetErrorMessage();
			this->status = GetString(error == INVALID_STRING_ID ? STR_ALIGNMENT_JOIN_ERROR : error);
		}
	}

	void ChooseBlock(const UndergroundSection &block)
	{
		auto &s = this->plan;
		s.block = block.id;
		s.previous = 0;
		s.heading = block.AlongX() ? 0 : 2;
		s.length = block.Length() - 1;
		s.platform = false;
		s.way = AlignmentWay::Rail;
		if (s.shape < AlignmentShape::Classic) s.shape = AlignmentShape::Right;
		s.grade = std::min<int8_t>(s.grade, 0);
		this->overlay.z16 = block.z16;
		this->overlay.start = block.first;
	}

	void BeginGeometry(bool extend)
	{
		const auto *section = _underground_rail.Get(this->overlay.selected);
		const auto *piece = _alignments.Get(this->overlay.geometry);
		this->ManualView(UndergroundView::Layer);
		this->Activate(WID_UR_GEOMETRY);
		if (extend && piece != nullptr) {
			const auto &end = piece->Active().back();
			this->plan = piece->spec;
			this->plan.previous = piece->id;
			this->plan.heading = end.angle / 128;
			this->overlay.start = end.Tile();
			this->overlay.z16 = end.z16;
		} else if (section != nullptr && section->portals && _alignments.Block(section->id) == nullptr) {
			this->ChooseBlock(*section);
		}
		this->Refresh();
	}

	void EditGeometry(WidgetID widget)
	{
		auto &s = this->plan;
		switch (widget) {
			case WID_UR_GEOMETRY:
			case WID_UR_CONTINUE:
				this->BeginGeometry(widget == WID_UR_CONTINUE);
				return;
			case WID_UR_ROUTE:
				if (const auto *piece = _alignments.Get(this->overlay.geometry)) {
					const auto &spec = piece->spec;
					Command<Commands::SetAlignmentRoute>::Post(STR_ALIGNMENT_LOCKED, spec.tile, piece->id, (spec.route + 1) % AlignmentRouteCount(spec.shape));
				} else {
					s.route = (s.route + 1) % AlignmentRouteCount(s.shape);
				}
				break;
			case WID_UR_PREV_SHAPE:
			case WID_UR_SHAPE:
			case WID_UR_NEXT_SHAPE: {
				const int count = to_underlying(AlignmentShape::Slip) + 1;
				do {
					s.shape = static_cast<AlignmentShape>((to_underlying(s.shape) + (widget == WID_UR_PREV_SHAPE ? count - 1 : 1)) % count);
				} while (s.block != 0 && s.shape > AlignmentShape::Line && s.shape < AlignmentShape::Classic);
				s.route = 0;
				break;
			}
			case WID_UR_SIDE:
				s.left = !s.left;
				break;
			case WID_UR_PLATFORM:
				s.platform = !s.platform;
				break;
			case WID_UR_HEADING:
				s.heading = (s.heading + 1) % 8;
				break;
			case WID_UR_WAY:
				s.way = static_cast<AlignmentWay>((to_underlying(s.way) + 1) % 3);
				s.platform = false;
				break;
			case WID_UR_INC_RADIUS:
			case WID_UR_DEC_RADIUS:
				s.radius = std::clamp(s.radius + (widget == WID_UR_INC_RADIUS ? 1 : -1), 2, 32);
				break;
			case WID_UR_INC_SPAN:
			case WID_UR_DEC_SPAN:
				s.length = std::clamp(s.length + (widget == WID_UR_INC_SPAN ? 1 : -1) * (IsCtrlPressed() ? 10 : 1), 1, 512);
				break;
			case WID_UR_DEC_GRADE:
			case WID_UR_INC_GRADE: {
				static constexpr std::array<int8_t, 11> grades{-1, -2, -4, -8, -16, 0, 16, 8, 4, 2, 1};
				auto i = std::ranges::find(grades, s.grade) - grades.begin();
				s.grade = grades[std::clamp<int>(i + (widget == WID_UR_INC_GRADE ? 1 : -1), 0, s.block != 0 ? 5 : 10)];
				break;
			}
			case WID_UR_FIT:
				for (int r = 32; r >= 2; --r) {
					TrackAlignment candidate{s, _local_company, _alignments.NextID()};
					candidate.spec.radius = r;
					if (_alignments.Plan(candidate).Succeeded()) {
						s.radius = r;
						break;
					}
				}
				break;
		}
		this->Refresh();
	}

	UndergroundRailWindow(WindowDesc &desc, WindowNumber number) : Window(desc)
	{
		this->overlay.z16 = UNDERGROUND_MAX_Z;
		this->InitNested(number);
	}

	void Close(int data = 0) override
	{
		this->Window::Close(data);
		MarkWholeScreenDirty();
	}

	UndergroundMode Mode() const
	{
		if (this->tool == WID_UR_JOIN) return UndergroundMode::Join;
		if (this->tool == WID_UR_CROSS) return UndergroundMode::Cross;
		return UndergroundMode::Build;
	}

	VehicleID TrainInSection() const
	{
		const auto *section = _underground_rail.Get(this->overlay.selected);
		if (section != nullptr && section->portals) {
			for (TileIndex tile : {section->Entry(), section->Exit()}) {
				for (const Vehicle *v : VehiclesOnTile(tile)) {
					if (v->type == VehicleType::Train) return v->First()->index;
				}
			}
		}
		return VehicleID::Invalid();
	}

	void SetFollowView(TileIndex portal)
	{
		auto &view = this->overlay;
		if (portal == INVALID_TILE) {
			view.view = UndergroundView::Surface;
			view.z16 = UNDERGROUND_MAX_Z;
		} else {
			view.view = UndergroundView::Layer;
			view.z16 = FollowHeight(portal, *Train::Get(GetMainWindow()->viewport->follow_vehicle)->GetMovingFront());
		}
		this->ClearSelection();
	}

	void ManualView(UndergroundView mode)
	{
		auto &vp = *GetMainWindow()->viewport;
		vp.suspend_tunnel_follow = vp.follow_vehicle != VehicleID::Invalid();
		UpdateUndergroundFollow(vp);
		this->overlay.view = mode;
		this->ClearSelection();
	}

	void OnRealtimeTick([[maybe_unused]] uint delta_ms) override
	{
		const auto &vp = *GetMainWindow()->viewport;
		if (UrbanAt(this->overlay.selected) != nullptr) {
			const auto *piece = _alignments.Get(this->overlay.geometry);
			if (piece != nullptr && AlignmentRouteCount(piece->spec.shape) > 1) {
				const bool locked = Command<Commands::SetAlignmentRoute>::Do({}, piece->spec.tile, piece->id, piece->spec.route).Failed();
				if (locked != this->IsWidgetDisabled(WID_UR_ROUTE)) {
					this->SetWidgetDisabledState(WID_UR_ROUTE, locked);
					this->SetWidgetDirty(WID_UR_ROUTE);
				}
			}
			this->UpdateUrban();
			this->SetWidgetDirty(WID_UR_DIAGRAM);
			this->SetWidgetDirty(WID_UR_SERVICE);
			this->SetWidgetDirty(WID_UR_FLEET);
		}
		const bool no_train = this->train == VehicleID::Invalid() && vp.follow_vehicle == VehicleID::Invalid();
		if (this->train != this->TrainInSection() || this->IsWidgetDisabled(WID_UR_FOLLOW) != no_train ||
				this->IsWidgetLowered(WID_UR_AUTO) != _settings_client.gui.follow_train_tunnels) {
			this->Refresh();
		}
	}

	std::string GetWidgetString(WidgetID widget, StringID stringid) const override
	{
		const auto &s = this->DisplayedPlan();
		if (widget == WID_UR_SERVICE || widget == WID_UR_FLEET || widget == WID_UR_GROUP || widget == WID_UR_INTERVAL) return this->UrbanLabel(widget);
		if (widget == WID_UR_SHAPE) return GetString(STR_ALIGNMENT_LINE + to_underlying(s.shape));
		if (widget == WID_UR_HEADING) {
			static constexpr std::array<const char *, 8> dir{"+X", "+X +Y", "+Y", "−X +Y", "−X", "−X −Y", "−Y", "+X −Y"};
			return dir[s.heading];
		}
		if (widget == WID_UR_SIDE) return GetString(s.left ? STR_ALIGNMENT_LEFT : STR_ALIGNMENT_RIGHT);
		if (widget == WID_UR_WAY) return GetString(STR_ALIGNMENT_WAY_RAIL + to_underlying(s.way));
		if (widget == WID_UR_ROUTE) return GetString(STR_ALIGNMENT_ROUTE, s.route + 1, AlignmentRouteCount(s.shape));
		if (widget == WID_UR_PORTALS && this->portal_cost.has_value()) return GetString(STR_UNDERGROUND_PORTALS_COST, *this->portal_cost);
		return this->Window::GetWidgetString(widget, stringid);
	}

	/** Recheck the selection after local edits and commands from other players. */
	void Refresh()
	{
		auto &view = this->overlay;
		view.valid = false;
		view.obstacle = INVALID_TILE;
		this->DisableWidget(WID_UR_REMOVE);
		this->portal_cost.reset();
		this->DisableWidget(WID_UR_PORTALS);
		const auto &vp = *GetMainWindow()->viewport;
		const bool surface = view.view == UndergroundView::Surface;
		this->train = this->TrainInSection();
		this->SetWidgetDisabledState(WID_UR_FOLLOW, this->train == VehicleID::Invalid() && vp.follow_vehicle == VehicleID::Invalid());
		this->SetWidgetLoweredState(WID_UR_AUTO, _settings_client.gui.follow_train_tunnels);
		this->SetWidgetLoweredState(WID_UR_FOLLOW, vp.followed_tunnel != INVALID_TILE);
		for (WidgetID widget = WID_UR_SURFACE; widget <= WID_UR_XRAY; ++widget) this->SetWidgetLoweredState(widget, widget - WID_UR_SURFACE == to_underlying(view.view));
		this->SetWidgetDisabledState(WID_UR_DOWN, view.z16 == UNDERGROUND_MIN_Z);
		this->SetWidgetDisabledState(WID_UR_UP, view.z16 >= _settings_game.construction.map_height_limit * Z16_LEVEL);
		for (WidgetID widget = WID_UR_PICK; widget <= WID_UR_CROSS; ++widget) this->SetWidgetLoweredState(widget, widget == this->tool);

		if (surface) {
			this->status = GetString(STR_UNDERGROUND_SURFACE_HINT);
		} else if (vp.followed_tunnel != INVALID_TILE) {
			this->status = GetString(STR_UNDERGROUND_FOLLOWING, fmt::format("{}", static_cast<double>(view.z16) / Z16_LEVEL));
		} else if (this->tool == WID_UR_PICK) {
			this->status = GetString(STR_UNDERGROUND_PICK_HINT);
			const auto *section = _underground_rail.Get(view.selected);
			if (section != nullptr && section->z16 == view.z16 && section->owner == _local_company) {
				if (!section->portals) {
					const auto quote = Command<Commands::BuildUndergroundPortals>::Do({}, section->first, section->id);
					if (quote.Succeeded()) this->portal_cost = quote.GetCost();
					this->EnableWidget(WID_UR_PORTALS);
				}
				const auto cost = Command<Commands::RemoveUndergroundRail>::Do({}, section->first, section->id);
				if (cost.Succeeded()) {
					const Money amount = cost.GetCost();
					this->status = amount < 0 ? GetString(STR_UNDERGROUND_REFUND, section->id, -amount) : GetString(STR_UNDERGROUND_SELECTED, section->id, amount);
					this->EnableWidget(WID_UR_REMOVE);
				} else if (section->portals) {
					this->status = GetString(this->train != VehicleID::Invalid() ? STR_UNDERGROUND_OCCUPIED : STR_UNDERGROUND_CONNECTED, section->id);
				}
			}
		} else if (view.end != INVALID_TILE) {
			UndergroundSection plan{_underground_rail.NextID(), std::min(view.start, view.end), std::max(view.start, view.end), view.z16, _local_company};
			auto cost = _underground_rail.Check(plan, this->Mode(), &view.obstacle);
			view.valid = cost.Succeeded();
			if (view.valid) {
				this->status = GetString(STR_UNDERGROUND_COST, cost.GetCost());
			} else {
				const StringID error = cost.GetErrorMessage();
				this->status = GetString(error == INVALID_STRING_ID ? STR_UNDERGROUND_GEOMETRY : error);
			}
		} else if (view.start != INVALID_TILE) {
			this->status = GetString(STR_UNDERGROUND_END_HINT);
		} else {
			switch (this->tool) {
				case WID_UR_LINE:
					this->status = GetString(STR_UNDERGROUND_LINE_HINT);
					break;
				case WID_UR_JOIN:
					this->status = GetString(STR_UNDERGROUND_JOIN_HINT);
					break;
				case WID_UR_CROSS:
					this->status = GetString(STR_UNDERGROUND_CROSS_HINT);
					break;
				default:
					this->status = GetString(STR_UNDERGROUND_INACTIVE);
					break;
			}
		}
		this->UpdateGeometry();
		this->UpdateUrban();
		this->SetWidgetDisabledState(WID_UR_BUILD, !view.valid);
		this->SetDirty();
		MarkWholeScreenDirty();
	}

	void ClearSelection()
	{
		if (this->tool == WID_UR_ENTRY) this->tool = WID_UR_PICK;
		this->overlay.start = this->overlay.end = INVALID_TILE;
		this->overlay.selected = this->overlay.geometry = 0;
		this->plan.previous = this->plan.block = 0;
		this->Refresh();
	}

	void Activate(WidgetID widget)
	{
		SetObjectToPlaceWnd(widget == WID_UR_PICK ? SPR_CURSOR_QUERY : SPR_CURSOR_SWNE_TRACK, PAL_NONE, HT_RECT, this);
		this->tool = widget;
		this->ClearSelection();
	}

	void OnInvalidateData([[maybe_unused]] int data, bool gui_scope) override
	{
		if (gui_scope) this->Refresh();
	}

	void OnPlaceObjectAbort() override
	{
		this->tool = INVALID_WIDGET;
		this->ClearSelection();
	}

	void OnPlaceObject([[maybe_unused]] Point pt, TileIndex tile) override
	{
		auto &view = this->overlay;
		if (view.view == UndergroundView::Surface) return;
		if (GetMainWindow()->viewport->followed_tunnel != INVALID_TILE) this->ManualView(UndergroundView::Layer);
		if (this->tool == WID_UR_ENTRY) {
			Command<Commands::ManageUrbanRail>::Post(STR_URBAN_ERROR, tile, view.selected, to_underlying(UrbanAction::Entrance), 0, 0);
			this->tool = WID_UR_PICK;
			this->Refresh();
			return;
		}
		if (this->tool == WID_UR_GEOMETRY) {
			view.start = tile;
			this->plan.previous = this->plan.block = 0;
			for (uint32_t id : _underground_rail.At(tile)) {
				const auto *block = _underground_rail.Get(id);
				if (block != nullptr && block->portals && block->z16 == view.z16 && block->owner == _local_company && _alignments.Block(id) == nullptr) this->ChooseBlock(*block);
			}
		} else if (this->tool == WID_UR_PICK) {
			const uint32_t previous = view.geometry;
			view.geometry = 0;
			for (uint32_t id : _alignments.At(tile)) {
				const auto *piece = _alignments.Get(id);
				if (piece == nullptr || piece->owner != _local_company || !piece->InLevel(view.z16)) continue;
				if (view.geometry == 0) view.geometry = id;
				if (id > previous) {
					view.geometry = id;
					break;
				}
			}
			if (const auto *piece = _alignments.Get(view.geometry)) {
				view.selected = piece->spec.block;
				this->Refresh();
				return;
			}
			/* IDs in the tile index are in creation order. Wrap at the last match. */
			uint32_t first = 0;
			for (uint32_t id : _underground_rail.At(tile)) {
				const auto *section = _underground_rail.Get(id);
				if (section->z16 != view.z16 || section->owner != _local_company) continue;
				if (first == 0) first = id;
				if (id > view.selected) {
					first = id;
					break;
				}
			}
			const auto *portal = _underground_rail.AtPortal(tile);
			if (portal != nullptr && portal->z16 == view.z16 && portal->owner == _local_company) first = portal->id;
			view.selected = first;
		} else if (view.start == INVALID_TILE || view.valid) {
			view.start = tile;
			view.end = INVALID_TILE;
		} else {
			view.end = tile;
		}
		this->Refresh();
	}

	void OnClick([[maybe_unused]] Point pt, WidgetID widget, [[maybe_unused]] int click_count) override
	{
		auto &view = this->overlay;
		if (widget >= WID_UR_STATION && widget <= WID_UR_DIAGRAM) {
			this->ClickUrban(widget);
			return;
		}
		if (widget >= WID_UR_GEOMETRY && widget <= WID_UR_PLATFORM) {
			this->EditGeometry(widget);
			return;
		}
		switch (widget) {
			case WID_UR_SURFACE:
			case WID_UR_LAYER:
			case WID_UR_CUT:
			case WID_UR_XRAY:
				this->ManualView(static_cast<UndergroundView>(widget - WID_UR_SURFACE));
				break;
			case WID_UR_PORTALS: {
				const auto *section = _underground_rail.Get(view.selected);
				if (section != nullptr && section->z16 == view.z16) {
					Command<Commands::BuildUndergroundPortals>::Post(STR_ERROR_CAN_T_BUILD_TUNNEL_HERE, section->first, section->id);
					this->Refresh();
				}
				break;
			}
			case WID_UR_AUTO:
			case WID_UR_FOLLOW: {
				auto &vp = *GetMainWindow()->viewport;
				if (widget == WID_UR_AUTO) {
					_settings_client.gui.follow_train_tunnels = !_settings_client.gui.follow_train_tunnels;
				} else {
					VehicleID id = this->TrainInSection();
					if (id != VehicleID::Invalid()) vp.follow_vehicle = id;
					_settings_client.gui.follow_train_tunnels = true;
				}
				vp.suspend_tunnel_follow = false;
				UpdateUndergroundFollow(vp);
				this->Refresh();
				break;
			}
			case WID_UR_PICK:
			case WID_UR_LINE:
			case WID_UR_JOIN:
			case WID_UR_CROSS:
				this->ManualView(view.view == UndergroundView::Surface ? UndergroundView::Layer : view.view);
				this->Activate(widget);
				break;
			case WID_UR_DOWN:
			case WID_UR_UP: {
				this->ManualView(view.view == UndergroundView::Surface ? UndergroundView::Layer : view.view);
				int step = IsCtrlPressed() ? 1 : Z16_LEVEL;
				view.z16 = std::clamp(view.z16 + (widget == WID_UR_DOWN ? -step : step), UNDERGROUND_MIN_Z, _settings_game.construction.map_height_limit * Z16_LEVEL);
				this->ClearSelection();
				break;
			}
			case WID_UR_BUILD:
				if (this->tool == WID_UR_GEOMETRY) {
					const auto s = this->plan;
					if (view.valid && Command<Commands::BuildAlignment>::Post(STR_ERROR_CAN_T_BUILD_RAILROAD_TRACK, s.tile, s.previous, s.block, s.z16, s.heading, to_underlying(s.shape), s.radius, s.length, s.grade, to_underlying(s.way), s.left, s.platform, s.route)) {
						this->Activate(WID_UR_PICK);
					}
					break;
				}
				if (view.valid && Command<Commands::BuildUndergroundRail>::Post(STR_ERROR_CAN_T_BUILD_RAILROAD_TRACK, view.start, view.end, view.z16, this->Mode())) {
					this->ClearSelection();
				}
				break;
			case WID_UR_REMOVE: {
				if (const auto *piece = _alignments.Get(view.geometry)) {
					if (Command<Commands::RemoveAlignment>::Post(STR_ERROR_CAN_T_REMOVE_RAILROAD_TRACK, piece->spec.tile, piece->id)) this->ClearSelection();
					break;
				}
				const auto *section = _underground_rail.Get(view.selected);
				if (section != nullptr && section->z16 == view.z16 && Command<Commands::RemoveUndergroundRail>::Post(STR_ERROR_CAN_T_REMOVE_RAILROAD_TRACK, section->first, section->id)) {
					this->ClearSelection();
				}
				break;
			}
		}
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		const auto &s = this->DisplayedPlan();
		if (widget == WID_UR_DIAGRAM) {
			this->DrawUrban(r);
			return;
		}
		if (widget == WID_UR_RADIUS) {
			DrawString(r, fmt::format("R{}", s.radius), TextColour::Black, {AlignmentH::Centre, AlignmentV::Middle});
		} else if (widget == WID_UR_SPAN) {
			DrawString(r, GetString(STR_ALIGNMENT_LENGTH, s.length), TextColour::Black, {AlignmentH::Centre, AlignmentV::Middle});
		} else if (widget == WID_UR_GRADE) {
			const auto grade = s.grade == 0 ? GetString(STR_ALIGNMENT_FLAT) : fmt::format("{}1:{}", s.grade < 0 ? "−" : "+", std::abs(s.grade));
			DrawString(r, grade, TextColour::Black, {AlignmentH::Centre, AlignmentV::Middle});
		} else if (widget == WID_UR_SPEED || widget == WID_UR_DETAILS) {
			DrawString(r, widget == WID_UR_SPEED ? this->speed : this->details, TextColour::Black, {AlignmentH::Centre, AlignmentV::Middle});
		} else if (widget == WID_UR_LEVEL) {
			const auto z = this->overlay.z16;
			DrawString(r, GetString(STR_UNDERGROUND_LEVEL, fmt::format("{}", static_cast<double>(z) / Z16_LEVEL), z), TextColour::Black, {AlignmentH::Centre, AlignmentV::Middle});
		} else if (widget == WID_UR_STATUS) {
			DrawString(r, this->status, TextColour::Black, {AlignmentH::Centre, AlignmentV::Middle});
		}
	}
};

// clang-format off
static constexpr NWidgetPart _nested_underground_widgets[] = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::DarkGreen),
		NWidget(WWT_CAPTION, Colours::DarkGreen), SetStringTip(STR_UNDERGROUND_TITLE, STR_TOOLTIP_WINDOW_TITLE_DRAG_THIS),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::Grey),
		NWidget(NWID_VERTICAL), SetPIP(4, 3, 4), SetPadding(0, 4, 0, 4),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_DOWN), SetMinimalSize(35, 18), SetSpriteTip(SPR_ARROW_DOWN, STR_UNDERGROUND_DEPTH),
				NWidget(WWT_EMPTY, Colours::Invalid, WID_UR_LEVEL), SetFill(1, 1), SetToolTip(STR_UNDERGROUND_DEPTH),
				NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_UP), SetMinimalSize(35, 18), SetSpriteTip(SPR_ARROW_UP, STR_UNDERGROUND_DEPTH),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_UR_SURFACE), SetFill(1, 1), SetMinimalSize(80, 16), SetStringTip(STR_UNDERGROUND_SURFACE),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_UR_LAYER), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_LAYER),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_UR_CUT), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_CUT),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_UR_XRAY), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_XRAY),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_UR_PICK), SetFill(1, 1), SetMinimalSize(72, 16), SetStringTip(STR_UNDERGROUND_PICK),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_UR_LINE), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_LINE),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_UR_JOIN), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_JOIN),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_UR_CROSS), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_CROSS),
			EndContainer(),
			NWidget(WWT_EMPTY, Colours::Invalid, WID_UR_STATUS), SetFill(1, 0), SetMinimalSize(295, 17), SetMinimalTextLines(1, 2),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Green, WID_UR_BUILD), SetFill(1, 1), SetMinimalSize(80, 16), SetStringTip(STR_UNDERGROUND_BUILD),
				NWidget(WWT_PUSHTXTBTN, Colours::Red, WID_UR_REMOVE), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_REMOVE),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_PORTALS), SetFill(1, 1), SetMinimalSize(104, 16), SetStringTip(STR_UNDERGROUND_PORTALS, STR_UNDERGROUND_PORTALS_TIP),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_UR_FOLLOW), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_FOLLOW, STR_UNDERGROUND_FOLLOW_TIP),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_UR_AUTO), SetFill(1, 1), SetStringTip(STR_UNDERGROUND_AUTO, STR_UNDERGROUND_AUTO_TIP),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_UR_GEOMETRY), SetFill(1, 1), SetStringTip(STR_ALIGNMENT_TOOL, STR_ALIGNMENT_TOOL_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_UR_CONTINUE), SetFill(1, 1), SetStringTip(STR_ALIGNMENT_CONTINUE),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_UR_ROUTE), SetFill(1, 1), SetStringTip(STR_ALIGNMENT_ROUTE, STR_ALIGNMENT_ROUTE_TIP),
			EndContainer(),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_PREV_SHAPE), SetMinimalSize(22, 16), SetSpriteTip(SPR_ARROW_LEFT),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_SHAPE), SetMinimalSize(112, 16), SetFill(1, 1), SetStringTip(STR_ALIGNMENT_LINE),
				NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_NEXT_SHAPE), SetMinimalSize(22, 16), SetSpriteTip(SPR_ARROW_RIGHT),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_HEADING), SetMinimalSize(55, 16), SetStringTip(STR_ALIGNMENT_LINE),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_SIDE), SetMinimalSize(57, 16), SetStringTip(STR_ALIGNMENT_RIGHT),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_WAY), SetMinimalSize(72, 16), SetStringTip(STR_ALIGNMENT_WAY_RAIL),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(NWID_HORIZONTAL),
					NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_DEC_RADIUS), SetMinimalSize(20, 16), SetSpriteTip(SPR_ARROW_LEFT),
					NWidget(WWT_EMPTY, Colours::Invalid, WID_UR_RADIUS), SetMinimalSize(65, 16), SetFill(1, 1),
					NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_INC_RADIUS), SetMinimalSize(20, 16), SetSpriteTip(SPR_ARROW_RIGHT),
				EndContainer(),
				NWidget(NWID_HORIZONTAL),
					NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_DEC_SPAN), SetMinimalSize(20, 16), SetSpriteTip(SPR_ARROW_LEFT),
					NWidget(WWT_EMPTY, Colours::Invalid, WID_UR_SPAN), SetMinimalSize(65, 16), SetFill(1, 1),
					NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_INC_SPAN), SetMinimalSize(20, 16), SetSpriteTip(SPR_ARROW_RIGHT),
				EndContainer(),
				NWidget(NWID_HORIZONTAL),
					NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_DEC_GRADE), SetMinimalSize(20, 16), SetSpriteTip(SPR_ARROW_LEFT),
					NWidget(WWT_EMPTY, Colours::Invalid, WID_UR_GRADE), SetMinimalSize(65, 16), SetFill(1, 1),
					NWidget(WWT_PUSHIMGBTN, Colours::Grey, WID_UR_INC_GRADE), SetMinimalSize(20, 16), SetSpriteTip(SPR_ARROW_RIGHT),
				EndContainer(),
			EndContainer(),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_FIT), SetMinimalSize(80, 16), SetFill(1, 1), SetStringTip(STR_ALIGNMENT_FIT, STR_ALIGNMENT_FIT_TIP),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_UR_PLATFORM), SetMinimalSize(80, 16), SetFill(1, 1), SetStringTip(STR_ALIGNMENT_PLATFORM),
				NWidget(WWT_EMPTY, Colours::Invalid, WID_UR_SPEED), SetMinimalSize(130, 16), SetFill(1, 1),
			EndContainer(),
			NWidget(WWT_EMPTY, Colours::Invalid, WID_UR_DETAILS), SetMinimalSize(352, 16), SetFill(1, 1),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_UR_STATION), SetMinimalSize(86, 17), SetFill(1, 1), SetStringTip(STR_URBAN_BUILD, STR_URBAN_TOOLTIP),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_UR_ENTRY), SetFill(1, 1), SetStringTip(STR_URBAN_ENTRY, STR_URBAN_ENTRY_TIP),
				NWidget(WWT_TEXTBTN, Colours::Green, WID_UR_SIGNALS), SetFill(1, 1), SetStringTip(STR_URBAN_AUTO),
				NWidget(WWT_PUSHTXTBTN, Colours::Red, WID_UR_DEMOLISH), SetFill(1, 1), SetStringTip(STR_URBAN_REMOVE),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_SERVICE), SetMinimalSize(86, 17), SetFill(1, 1), SetStringTip(STR_URBAN_BUILD),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_FLEET), SetFill(1, 1), SetStringTip(STR_URBAN_BUILD),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_GROUP), SetFill(1, 1), SetStringTip(STR_URBAN_ADD, STR_URBAN_GROUP_TIP),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_UR_TURN), SetFill(1, 1), SetStringTip(STR_URBAN_TURN),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_INTERVAL), SetMinimalSize(112, 16), SetFill(1, 1), SetStringTip(STR_URBAN_BUILD),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_UR_NODE), SetFill(1, 1), SetStringTip(STR_URBAN_SHIFT),
				NWidget(WWT_TEXTBTN, Colours::Orange, WID_UR_HOLD), SetFill(1, 1), SetStringTip(STR_URBAN_HOLD, STR_URBAN_HOLD_TIP),
			EndContainer(),
			NWidget(WWT_EMPTY, Colours::Invalid, WID_UR_DIAGRAM), SetMinimalSize(352, 48), SetFill(1, 1),
		EndContainer(),
	EndContainer(),
};

static WindowDesc _underground_desc(
	WindowPosition::Automatic, {}, 0, 0,
	WindowClass::UndergroundRail, WindowClass::BuildToolbar,
	WindowDefaultFlag::Construction,
	_nested_underground_widgets
);

// clang-format on

void ShowUndergroundRailWindow()
{
	auto *w = AllocateWindowDescFront<UndergroundRailWindow, true>(_underground_desc, 0);
	w->Activate(WID_UR_PICK);
	const auto portal = GetMainWindow()->viewport->followed_tunnel;
	if (portal != INVALID_TILE) w->SetFollowView(portal);
}

static UndergroundRailWindow *GetRailWindow()
{
	return static_cast<UndergroundRailWindow *>(FindWindowById(WindowClass::UndergroundRail, 0));
}

/** The moving front determines the layer. The game keeps the entrance tile for each hidden car. */
static TileIndex FollowedPortal(const ViewportData &vp)
{
	if (!_settings_client.gui.follow_train_tunnels || vp.suspend_tunnel_follow) return INVALID_TILE;
	const Vehicle *v = Vehicle::GetIfValid(vp.follow_vehicle);
	if (v == nullptr || v->type != VehicleType::Train) return INVALID_TILE;
	const Train *front = Train::From(v)->GetMovingFront();
	if (front->track != Track::Wormhole || !front->vehstatus.Test(VehState::Hidden) || !IsTunnelTile(front->tile)) return INVALID_TILE;
	return front->tile;
}

/** Update client view state only. The same game can run without a viewport. */
void UpdateUndergroundFollow(ViewportData &vp)
{
	if (vp.follow_vehicle == VehicleID::Invalid()) vp.suspend_tunnel_follow = false;
	TileIndex portal = FollowedPortal(vp);
	if (portal != INVALID_TILE && _underground_rail.AtPortal(portal) == nullptr) {
		/* The classic tunnel is drawn at the portal height, below the ridge.
		 * Hidden vehicles do not invalidate their own sprite bounds. */
		for (const Vehicle *part = Vehicle::Get(vp.follow_vehicle)->First(); part != nullptr; part = part->Next()) {
			if (part->tile == portal) MarkTileDirtyByTile(TileVirtXY(part->x_pos, part->y_pos), 0, GetTileZ(portal));
		}
	}
	if (portal == vp.followed_tunnel) {
		if (auto *w = GetRailWindow(); w != nullptr && portal != INVALID_TILE) {
			const int z16 = FollowHeight(portal, *Train::Get(vp.follow_vehicle)->GetMovingFront());
			if (w->overlay.z16 != z16) {
				w->overlay.z16 = z16;
				w->Refresh();
			}
		}
		return;
	}
	vp.followed_tunnel = portal;
	if (auto *w = GetRailWindow(); w != nullptr && !vp.suspend_tunnel_follow) {
		w->SetFollowView(portal);
	}
	MarkWholeScreenDirty();
}

UndergroundOverlay *GetUndergroundOverlay(const Viewport &vp)
{
	const Window *main = FindWindowById(WindowClass::MainWindow, 0);
	if (main == nullptr || main->viewport.get() != &vp) return nullptr;

	/* Automatic tracking also works when the construction window is closed. */
	static UndergroundOverlay automatic;
	auto *w = GetRailWindow();
	auto &view = w == nullptr ? automatic : w->overlay;
	view.classic_entry = view.classic_exit = INVALID_TILE;
	const TileIndex portal = main->viewport->followed_tunnel;
	if (portal != INVALID_TILE && IsTunnelTile(portal) && Train::GetIfValid(main->viewport->follow_vehicle) != nullptr) {
		view.view = UndergroundView::Layer;
		/* The construction window updates the level and the status text together before drawing. */
		if (w == nullptr) view.z16 = FollowHeight(portal, *Train::Get(main->viewport->follow_vehicle)->GetMovingFront());
		if (_underground_rail.AtPortal(portal) == nullptr) {
			view.classic_entry = portal;
			view.classic_exit = GetOtherTunnelEnd(portal);
		}
	} else if (w == nullptr || view.view == UndergroundView::Surface) {
		if (_alignments.Pieces().empty()) return nullptr;
		view.view = UndergroundView::Surface;
	}
	return &view;
}

bool UndergroundOverlay::InPlan(TileIndex tile) const
{
	if (this->end == INVALID_TILE || this->start == this->end) return false;
	if (tile < std::min(this->start, this->end) || tile > std::max(this->start, this->end)) return false;
	return (TileX(tile) == TileX(this->start) && TileX(tile) == TileX(this->end)) ||
			(TileY(tile) == TileY(this->start) && TileY(tile) == TileY(this->end));
}

/** Collect occupied tiles and the current plan in the visible part of the landscape. */
void UndergroundOverlay::Collect(TileIndex tile)
{
	if (!IsValidTile(tile)) return;
	if (this->view == UndergroundView::Cutaway || !_alignments.At(tile).empty() || !_underground_rail.At(tile).empty() || _underground_rail.AtPortal(tile) != nullptr || tile == this->start || tile == this->end || this->InPlan(tile)) {
		this->visible.push_back(tile);
	}
}

namespace {

/** Project lateral offsets before rounding so the gauge follows the tangent through a curve. */
struct RailCrossSection {
	Point centre;
	Point normal;
	int scale;

	RailCrossSection(const AlignmentPoint &p, ZoomLevel zoom) : scale(ScaleByZoom(AlignmentPoint::UNIT, zoom))
	{
		const auto n = p.Normal();
		this->centre = RemapCoords(p.x, p.y, p.z16 * AlignmentPoint::UNIT * static_cast<int>(TILE_HEIGHT) / Z16_LEVEL);
		this->normal = RemapCoords(n.x, n.y, 0);
	}

	Point At(int offset) const
	{
		return {RoundDivSU(this->centre.x + offset * this->normal.x, this->scale), RoundDivSU(this->centre.y + offset * this->normal.y, this->scale)};
	}
};

/** Draw the installed track in layers. At turnouts the rails of both routes must stay visible. */
void DrawSurfaceRail(const TrackAlignment &piece, ZoomLevel zoom, const Rect &rect)
{
	struct Span {
		RailCrossSection a, b;
	};
	std::vector<Span> spans;
	const int unit = UnScaleByZoom(ZOOM_BASE, zoom);
	const Rect clip = rect.Expand(UnScaleByZoom(32 * ZOOM_BASE, zoom));
	auto line = [](Point a, Point b, PixelColour colour, int width, int dy = 0) {
		GfxDrawLine(a.x, a.y + dy, b.x, b.y + dy, colour, width);
	};
	for (const auto &path : piece.paths) {
		/* The generator samples once per movement unit. Space the sleepers three units apart. */
		for (size_t i = 0; i + 1 < path.size(); i += 3) {
			const auto &p = path[i];
			const auto &q = path[std::min(i + 3, path.size() - 1)];
			if (p.z16 < GetTileZ(p.Tile()) * Z16_LEVEL || q.z16 < GetTileZ(q.Tile()) * Z16_LEVEL) continue;
			const RailCrossSection a(p, zoom);
			const Point centre = a.At(0);
			if (i % 12 == 0 && p.z16 > GetTileMaxZ(p.Tile()) * Z16_LEVEL) {
				const Point ground = RemapCoords2(p.X(), p.Y());
				const Point foot{UnScaleByZoom(ground.x, zoom), UnScaleByZoom(ground.y, zoom)};
				line(foot, centre, GREY_SCALE(4), UnScaleByZoom(6 * ZOOM_BASE, zoom));
				line(foot, centre, GREY_SCALE(8), UnScaleByZoom(3 * ZOOM_BASE, zoom));
			}
			if (!clip.Contains(centre)) continue;
			const RailCrossSection b(q, zoom);
			if (piece.spec.platform) line(centre, b.At(0), PC_LIGHT_YELLOW, UnScaleByZoom(20 * ZOOM_BASE, zoom));
			if (zoom > ZoomLevel::Detail) {
				line(centre, b.At(0), GREY_SCALE(3), UnScaleByZoom(16 * ZOOM_BASE, zoom));
				line(centre, b.At(0), PC_GREY, 1);
				continue;
			}
			spans.push_back({a, b});
		}
	}

	for (const auto &[a, b] : spans) {
		const std::array bed{a.At(-5), a.At(5), b.At(5), b.At(-5)};
		GfxFillPolygon(bed, GREY_SCALE(7));
		for (int side : {-1, 1}) line(a.At(side * 5), b.At(side * 5), GREY_SCALE(5), unit);
		if (zoom > ZoomLevel::Normal) continue;

		/* Anchor the ballast texture to the track, independent of scrolling and game randomness. */
		Randomizer gravel;
		gravel.SetSeed(TileHash(a.centre.x, a.centre.y));
		for (int offset = -5; offset <= 5; ++offset) {
			const Point p = a.At(offset);
			const Point q = b.At(offset);
			for (int i = 0; i < 3; ++i) {
				const uint32_t bits = gravel.Next();
				const int t = GB(bits, 24, 8);
				const int x = p.x + (q.x - p.x) * t / 256;
				const int y = p.y + (q.y - p.y) * t / 256;
				GfxFillRect(x, y, x + unit - 1, y + unit - 1, GREY_SCALE(4 + GB(bits, 15, 3)));
			}
		}
	}
	for (const auto &[a, b] : spans) {
		line(a.At(-4), a.At(4), PixelColour{0x48}, UnScaleByZoom(3 * ZOOM_BASE, zoom));
		line(a.At(-4), a.At(4), PixelColour{0x23}, unit, -unit);
	}
	for (int side : {-1, 1}) {
		for (const auto &[a, b] : spans) line(a.At(side * 2), b.At(side * 2), GREY_SCALE(3), UnScaleByZoom(3 * ZOOM_BASE, zoom));
		if (zoom < ZoomLevel::Normal) {
			for (const auto &[a, b] : spans) line(a.At(side * 2), b.At(side * 2), GREY_SCALE(7), unit * 2, -unit / 2);
		}
		for (const auto &[a, b] : spans) line(a.At(side * 2), b.At(side * 2), GREY_SCALE(13), unit, -unit);
	}
}
} // namespace

/** Project the footprint onto the same surface tiles that the mouse picks. */
void UndergroundOverlay::Draw(ZoomLevel zoom)
{
	const bool cut = this->view == UndergroundView::Cutaway;
	const bool surface = this->view == UndergroundView::Surface;
	std::set<uint32_t> geometry_ids;
	std::set<uint32_t> stations;
	const auto &dpi = *_cur_dpi;
	const Rect rect{dpi.left, dpi.top, dpi.left + dpi.width - 1, dpi.top + dpi.height - 1};
	if (cut) {
		GfxFillRect(rect, PC_VERY_DARK_BLUE);
	} else if (!surface) {
		GfxFillRect(rect, PALETTE_TO_TRANSPARENT, FillRectMode::Recolour);
	}

	const int width = std::max(1, UnScaleByZoom(6 * ZOOM_BASE, zoom));
	std::set<TileIndex> mouths;
	auto project = [zoom](int x, int y) {
		Point p = RemapCoords2(x, y);
		return Point{UnScaleByZoom(p.x, zoom), UnScaleByZoom(p.y, zoom)};
	};
	if (cut) {
		for (TileIndex tile : this->visible) {
			const int x = TileX(tile) * TILE_SIZE;
			const int y = TileY(tile) * TILE_SIZE;
			const Point p = project(x, y);
			for (Point q : {project(x + TILE_SIZE, y), project(x, y + TILE_SIZE)}) {
				GfxDrawLine(p.x, p.y, q.x, q.y, PC_DARK_BLUE);
			}
		}
	}
	auto rails = [width](Point a, Point b, PixelColour colour) {
		GfxDrawLine(a.x, a.y, b.x, b.y, PC_BLACK, width + 2);
		GfxDrawLine(a.x, a.y, b.x, b.y, colour, width);
		if (width >= 3) GfxDrawLine(a.x, a.y, b.x, b.y, PC_BLACK, width / 2);
	};
	if (this->classic_entry != INVALID_TILE) {
		auto centre = [&](TileIndex tile) {
			Point p = RemapCoords(TileX(tile) * TILE_SIZE + 8, TileY(tile) * TILE_SIZE + 8, GetTilePixelZ(tile));
			return Point{UnScaleByZoom(p.x, zoom), UnScaleByZoom(p.y, zoom)};
		};
		rails(centre(this->classic_entry), centre(this->classic_exit), PC_LIGHT_BLUE);
		mouths.insert({this->classic_entry, this->classic_exit});
	}
	for (TileIndex tile : this->visible) {
		for (auto id : _alignments.At(tile)) geometry_ids.insert(id);
		if (surface) continue;
		const int x = TileX(tile) * TILE_SIZE + TILE_SIZE / 2;
		const int y = TileY(tile) * TILE_SIZE + TILE_SIZE / 2;
		const Point centre = project(x, y);
		auto marker = [&](PixelColour colour) {
			GfxFillRect(centre.x - width - 1, centre.y - width - 1, centre.x + width + 1, centre.y + width + 1, PC_BLACK);
			GfxFillRect(centre.x - width, centre.y - width, centre.x + width, centre.y + width, colour);
		};
		auto track = [&](TileIndex first, TileIndex last, PixelColour colour) {
			const bool along_x = TileY(first) == TileY(last);
			const int dx = along_x ? TILE_SIZE / 2 : 0;
			const int dy = along_x ? 0 : TILE_SIZE / 2;
			const Point a = tile == first ? centre : project(x - dx, y - dy);
			const Point b = tile == last ? centre : project(x + dx, y + dy);
			rails(a, b, colour);
			if (tile == first || tile == last) marker(colour);
		};

		auto draw_section = [&](const UndergroundSection &section) {
			if (const auto *piece = _alignments.Block(section.id)) {
				geometry_ids.insert(piece->id);
				if (!piece->InLevel(this->z16) && this->view != UndergroundView::XRay) return;
				if (tile == section.Entry() || tile == section.Exit()) {
					const auto end = tile == section.Entry() ? section.first : section.last;
					const auto next = project(TileX(end) * TILE_SIZE + 8, TileY(end) * TILE_SIZE + 8);
					rails(centre, next, PC_LIGHT_BLUE);
					marker(PC_LIGHT_BLUE);
				}
				return;
			}
			const bool active = section.z16 == this->z16;
			if (!active && this->view != UndergroundView::XRay) return;
			PixelColour colour = section.id == this->selected ? PC_YELLOW : PC_LIGHT_BLUE;
			if (!active) colour = section.z16 < this->z16 ? PC_ORANGE : PC_GREEN;
			if (section.portals) {
				track(section.Entry(), section.Exit(), colour);
				mouths.insert({section.Entry(), section.Exit()});
			} else {
				track(section.first, section.last, colour);
			}
		};
		if (!_urban_stations.empty()) {
			for (auto block : _underground_rail.At(tile)) {
				if (UrbanAt(block) != nullptr) stations.insert(block);
			}
		}
		for (uint32_t id : _underground_rail.At(tile)) draw_section(*_underground_rail.Get(id));
		if (const auto *section = _underground_rail.AtPortal(tile)) draw_section(*section);
		if (this->InPlan(tile)) {
			track(std::min(this->start, this->end), std::max(this->start, this->end), this->valid ? PC_GREEN : PC_RED);
		}
		if (tile == this->start || tile == this->end) marker(this->end == INVALID_TILE || this->valid ? PC_GREEN : PC_RED);
		if (tile == this->obstacle) marker(PC_ORANGE);
	}
	/* Draw complete paths from the sparse tile index. Draw the selected route last where branches overlap. */
	auto draw_geometry = [&](const TrackAlignment &piece, bool preview) {
		const auto &s = piece.spec;
		if (surface && s.way == AlignmentWay::Rail) {
			DrawSurfaceRail(piece, zoom, rect);
			return;
		}
		const bool active = piece.InLevel(this->z16);
		if (!preview && !active && !surface && this->view != UndergroundView::XRay) return;
		if (const auto *block = _underground_rail.Get(s.block); block != nullptr && !surface) mouths.insert({block->Entry(), block->Exit()});
		auto screen = [&](const AlignmentPoint &p) {
			if (!surface) return project(p.X(), p.Y());
			const auto xy = RemapCoords(p.X(), p.Y(), p.Z());
			return Point{UnScaleByZoom(xy.x, zoom), UnScaleByZoom(xy.y, zoom)};
		};
		auto draw_path = [&](const AlignmentPath &path, bool enabled) {
			PixelColour colour = enabled ? PC_LIGHT_BLUE : PC_GREY;
			if (enabled && !active) colour = path.front().z16 < this->z16 ? PC_ORANGE : PC_GREEN;
			if (enabled && piece.id == this->geometry) colour = PC_YELLOW;
			if (enabled && preview) colour = PC_GREEN;
			if (surface) colour = enabled ? PC_WHITE : PC_GREY;
			const bool road = s.way == AlignmentWay::Road;
			const int weight = road ? width * 2 : width;
			auto shown = [&](const AlignmentPoint &p) { return !surface || p.z16 >= GetTileZ(p.Tile()) * Z16_LEVEL; };
			/* Separate passes keep the ballast, sleepers and rails continuous across the short chords. */
			for (int pass = 0; pass < 3; ++pass) {
				for (size_t i = 0; i + 1 < path.size(); i += 3) {
					const auto &p = path[i];
					if (!shown(p)) continue;
					const auto &q = path[std::min(i + 3, path.size() - 1)];
					const auto a = screen(p);
					const auto b = screen(q);
					if (pass == 0) {
						if (surface && i % 12 == 0) {
							auto base = project(p.X(), p.Y());
							GfxDrawLine(base.x, base.y, a.x, a.y, PC_DARK_GREY, width);
						}
						if (s.platform) GfxDrawLine(a.x, a.y, b.x, b.y, PC_LIGHT_YELLOW, 3 * weight);
						GfxDrawLine(a.x, a.y, b.x, b.y, PC_BLACK, weight + 2);
					} else if (pass == 1) {
						GfxDrawLine(a.x, a.y, b.x, b.y, road ? PC_DARK_GREY : colour, weight);
					} else if (road) {
						if (i % 6 == 0) GfxDrawLine(a.x, a.y, b.x, b.y, colour, 1);
					} else if (weight >= 3) {
						GfxDrawLine(a.x, a.y, b.x, b.y, s.way == AlignmentWay::Tram ? PC_WHITE : PC_BLACK, weight / 2);
					}
				}
			}
			for (const auto *p : {&path.front(), &path.back()}) {
				if (!shown(*p)) continue;
				const Point a = screen(*p);
				GfxFillRect(a.x - width, a.y - width, a.x + width, a.y + width, colour);
			}
		};
		for (size_t i = 0; i < piece.paths.size(); ++i) {
			if (i != s.route) draw_path(piece.paths[i], s.shape == AlignmentShape::Crossing);
		}
		draw_path(piece.Active(), true);
	};
	for (uint32_t id : geometry_ids) draw_geometry(*_alignments.Get(id), false);
	if (this->preview != nullptr && !surface) draw_geometry(*this->preview, true);
	/* Draw the platform edge beside the rail. The two signal heads face the two approaches. */
	for (uint32_t id : stations) {
		const auto *hub = UrbanAt(id);
		if (hub == nullptr) continue;
		const auto &s = hub->Section();
		if (this->view != UndergroundView::XRay && s.z16 != this->z16) continue;
		const auto *piece = _alignments.Block(id);
		auto point = [&](int pos) {
			if (piece != nullptr) {
				const auto &p = piece->Active().at(pos);
				return project(p.X(), p.Y());
			}
			int x = TileX(s.first) * TILE_SIZE + 8;
			int y = TileY(s.first) * TILE_SIZE + 8;
			return project(x + (s.AlongX() ? pos : 0), y + (s.AlongX() ? 0 : pos));
		};
		const int centre = hub->Span() / 2;
		const int half = UrbanStation::HALF;
		const int scale = std::max(1, width / 2);
		for (int side : {-1, 1}) {
			const auto *r = hub->Occupant(side < 0 ? 1 : 2);
			const PixelColour stripe = r == nullptr ? PC_LIGHT_BLUE : r->arrived ? PC_ORANGE
																				 : PC_YELLOW;
			auto a = point(centre + side);
			auto b = point(centre + side * half);
			const int off = scale * 5;
			GfxDrawLine(a.x, a.y + off, b.x, b.y + off, PC_BLACK, scale * 5 + 2);
			GfxDrawLine(a.x, a.y + off, b.x, b.y + off, PC_GREY, scale * 5);
			GfxDrawLine(a.x, a.y + off - scale, b.x, b.y + off - scale, stripe, scale);
			for (int i = 0; i < 6; ++i) {
				const auto p = point(centre + side * (i * 16 + 8));
				GfxDrawLine(p.x, p.y + off - scale * 2, p.x, p.y + off + scale * 2, PC_DARK_GREY);
			}
			if (hub->signals) {
				auto p = point(centre + side * (half + 8));
				const int h = scale * 4;
				const int k = std::max(2, scale);
				GfxDrawLine(p.x, p.y, p.x, p.y - h, PC_BLACK, k);
				GfxFillRect(p.x - k - 1, p.y - h - k - 1, p.x + k + 1, p.y - h + k + 1, PC_BLACK);
				PixelColour aspect = PC_GREEN;
				if (r != nullptr) aspect = r->arrived ? PC_RED : PC_YELLOW;
				if (!s.portals && hub->running != 0) aspect = hub->pause > 0 ? PC_RED : PC_YELLOW;
				for (const auto &[key, request] : hub->requests) {
					if (request.forward != (side < 0)) continue;
					if (request.sectors == 0) {
						aspect = PC_RED;
						break;
					}
					if (!request.arrived && r == nullptr) aspect = PC_YELLOW;
				}
				GfxFillRect(p.x - k, p.y - h - k, p.x + k, p.y - h + k, aspect);
			}
		}
		for (TileIndex tile : hub->entrances) {
			const auto p = project(TileX(tile) * TILE_SIZE + 8, TileY(tile) * TILE_SIZE + 8);
			const int k = std::max(3, scale * 2);
			GfxFillRect(p.x - k - 1, p.y - k - 1, p.x + k + 1, p.y + k + 1, PC_BLACK);
			GfxFillRect(p.x - k, p.y - k, p.x + k, p.y + k, PC_WHITE);
			GfxDrawLine(p.x - k, p.y + k, p.x + k, p.y - k, PC_GREEN, scale);
		}
		if (hub->running != 0) {
			const int pos = hub->MetroPosition();
			const int length = hub->Span() / (hub->lines[hub->running - 1].short_turn ? 2 : 1);
			for (int car = -1; car <= 1; ++car) {
				const int middle = std::clamp(pos, 12, length - 12) + car * 8;
				auto a = point(middle - 3);
				auto b = point(middle + 3);
				GfxDrawLine(a.x, a.y, b.x, b.y, PC_BLACK, 4 * scale + 2);
				GfxDrawLine(a.x, a.y, b.x, b.y, hub->running == 1 ? PC_LIGHT_BLUE : PC_ORANGE, 4 * scale);
				GfxDrawLine(a.x, a.y - scale, b.x, b.y - scale, PC_WHITE, 2 * scale);
				auto left = point(middle - 2);
				auto right = point(middle + 2);
				GfxDrawLine(left.x, left.y, right.x, right.y, PC_VERY_DARK_BLUE, scale);
				auto door = point(middle);
				GfxDrawLine(door.x, door.y - scale / 2, door.x, door.y + scale, PC_WHITE, std::max(1, scale / 2));
			}
		}
	}
	this->visible.clear();

	/* A hidden car stays indexed at its entrance. Its XY advances every movement step. */
	for (TileIndex mouth : mouths) {
		for (const Vehicle *v : VehiclesOnTile(mouth)) {
			if (v->type != VehicleType::Train || (!cut && !v->vehstatus.Test(VehState::Hidden))) continue;
			Point p = project(v->x_pos, v->y_pos);
			if (mouth == this->classic_entry || mouth == this->classic_exit) {
				const Point pos = RemapCoords(v->x_pos, v->y_pos, v->z_pos);
				p = {UnScaleByZoom(pos.x, zoom), UnScaleByZoom(pos.y, zoom)};
			}
			VehicleSpriteSeq seq{};
			v->GetImage(AlignmentDirection(Train::From(v)), EngineImageType::OnMap, &seq);
			PaletteID pal = v->vehstatus.Test(VehState::DefaultPalette) ? GetVehiclePalette(v) : PAL_NONE;
			for (uint i = 0; i < seq.count; ++i) {
				const auto &sprite = seq.seq[i];
				DrawSprite(sprite.sprite, sprite.pal == PAL_NONE ? pal : sprite.pal, p.x, p.y, nullptr, zoom);
			}
		}
	}
}
