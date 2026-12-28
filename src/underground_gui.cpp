/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground_gui.cpp Absolute level selection and underground rail construction. */

#include "stdafx.h"

#include <set>

#include "underground_gui.h"
#include "underground.h"
#include "command_func.h"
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
};

struct UndergroundRailWindow : Window {
	UndergroundOverlay overlay{};
	WidgetID tool = INVALID_WIDGET;
	std::string status;
	std::optional<Money> portal_cost;
	VehicleID train = VehicleID::Invalid();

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
			const auto *section = _underground_rail.AtPortal(portal);
			view.z16 = section == nullptr ? GetTileZ(portal) * Z16_LEVEL : section->z16;
		}
		this->ClearSelection();
	}

	void ManualView(UndergroundView mode)
	{
		auto &vp = *GetMainWindow()->viewport;
		vp.suspend_tunnel_follow = vp.follow_vehicle != VehicleID::Invalid();
		UpdateUndergroundFollow(vp);
		this->overlay.view = mode;
		this->overlay.z16 = std::min(this->overlay.z16, UNDERGROUND_MAX_Z);
		this->ClearSelection();
	}

	void OnRealtimeTick([[maybe_unused]] uint delta_ms) override
	{
		const auto &vp = *GetMainWindow()->viewport;
		const bool no_train = this->train == VehicleID::Invalid() && vp.follow_vehicle == VehicleID::Invalid();
		if (this->train != this->TrainInSection() || this->IsWidgetDisabled(WID_UR_FOLLOW) != no_train ||
				this->IsWidgetLowered(WID_UR_AUTO) != _settings_client.gui.follow_train_tunnels) {
			this->Refresh();
		}
	}

	std::string GetWidgetString(WidgetID widget, StringID stringid) const override
	{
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
		this->SetWidgetDisabledState(WID_UR_UP, view.z16 == UNDERGROUND_MAX_Z);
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
		this->SetWidgetDisabledState(WID_UR_BUILD, !view.valid);
		this->SetDirty();
		MarkWholeScreenDirty();
	}

	void ClearSelection()
	{
		this->overlay.start = this->overlay.end = INVALID_TILE;
		this->overlay.selected = 0;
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
		if (this->tool == WID_UR_PICK) {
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
				view.z16 = std::clamp(view.z16 + (widget == WID_UR_DOWN ? -step : step), UNDERGROUND_MIN_Z, UNDERGROUND_MAX_Z);
				this->ClearSelection();
				break;
			}
			case WID_UR_BUILD:
				if (view.valid && Command<Commands::BuildUndergroundRail>::Post(STR_ERROR_CAN_T_BUILD_RAILROAD_TRACK, view.start, view.end, view.z16, this->Mode())) {
					this->ClearSelection();
				}
				break;
			case WID_UR_REMOVE: {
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
		if (widget == WID_UR_LEVEL) {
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
	if (portal == vp.followed_tunnel) return;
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
	if (portal != INVALID_TILE && IsTunnelTile(portal)) {
		if (const auto *section = _underground_rail.AtPortal(portal)) {
			view.z16 = section->z16;
		} else {
			view.z16 = GetTileZ(portal) * Z16_LEVEL;
			view.classic_entry = portal;
			view.classic_exit = GetOtherTunnelEnd(portal);
		}
	} else if (w == nullptr || view.view == UndergroundView::Surface) {
		return nullptr;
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
	if (this->view == UndergroundView::Cutaway || !_underground_rail.At(tile).empty() || _underground_rail.AtPortal(tile) != nullptr || tile == this->start || tile == this->end || this->InPlan(tile)) {
		this->visible.push_back(tile);
	}
}

/** Project the footprint onto the same surface tiles that the mouse picks. */
void UndergroundOverlay::Draw(ZoomLevel zoom)
{
	const bool cut = this->view == UndergroundView::Cutaway;
	const auto &dpi = *_cur_dpi;
	const Rect rect{dpi.left, dpi.top, dpi.left + dpi.width - 1, dpi.top + dpi.height - 1};
	if (cut) {
		GfxFillRect(rect, PC_VERY_DARK_BLUE);
	} else {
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
		for (uint32_t id : _underground_rail.At(tile)) draw_section(*_underground_rail.Get(id));
		if (const auto *section = _underground_rail.AtPortal(tile)) draw_section(*section);
		if (this->InPlan(tile)) {
			track(std::min(this->start, this->end), std::max(this->start, this->end), this->valid ? PC_GREEN : PC_RED);
		}
		if (tile == this->start || tile == this->end) marker(this->end == INVALID_TILE || this->valid ? PC_GREEN : PC_RED);
		if (tile == this->obstacle) marker(PC_ORANGE);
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
			v->GetImage(v->direction, EngineImageType::OnMap, &seq);
			PaletteID pal = v->vehstatus.Test(VehState::DefaultPalette) ? GetVehiclePalette(v) : PAL_NONE;
			for (uint i = 0; i < seq.count; ++i) {
				const auto &sprite = seq.seq[i];
				DrawSprite(sprite.sprite, sprite.pal == PAL_NONE ? pal : sprite.pal, p.x, p.y, nullptr, zoom);
			}
		}
	}
}
