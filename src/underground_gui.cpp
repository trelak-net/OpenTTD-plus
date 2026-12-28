/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground_gui.cpp Absolute level selection and underground rail construction. */

#include "stdafx.h"
#include "underground_gui.h"
#include "underground.h"
#include "command_func.h"
#include "gfx_func.h"
#include "landscape.h"
#include "palette_func.h"
#include "strings_func.h"
#include "tilehighlight_func.h"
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
};

struct UndergroundRailWindow : Window {
	UndergroundOverlay overlay{};
	WidgetID tool = INVALID_WIDGET;
	std::string status;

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

	/** Recheck the selection after local edits and commands from other players. */
	void Refresh()
	{
		auto &view = this->overlay;
		view.valid = false;
		view.obstacle = INVALID_TILE;
		this->DisableWidget(WID_UR_REMOVE);
		this->SetWidgetDisabledState(WID_UR_DOWN, view.z16 == UNDERGROUND_MIN_Z);
		this->SetWidgetDisabledState(WID_UR_UP, view.z16 == UNDERGROUND_MAX_Z);
		for (WidgetID widget = WID_UR_PICK; widget <= WID_UR_CROSS; ++widget) this->SetWidgetLoweredState(widget, widget == this->tool);

		if (this->tool == WID_UR_PICK) {
			this->status = GetString(STR_UNDERGROUND_PICK_HINT);
			const auto *section = _underground_rail.Get(view.selected);
			if (section != nullptr && section->z16 == view.z16 && section->owner == _local_company) {
				const auto cost = Command<Commands::RemoveUndergroundRail>::Do({}, section->first, section->id);
				if (cost.Succeeded()) {
					const Money amount = cost.GetCost();
					this->status = amount < 0 ? GetString(STR_UNDERGROUND_REFUND, section->id, -amount) : GetString(STR_UNDERGROUND_SELECTED, section->id, amount);
					this->EnableWidget(WID_UR_REMOVE);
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
			case WID_UR_PICK:
			case WID_UR_LINE:
			case WID_UR_JOIN:
			case WID_UR_CROSS:
				this->Activate(widget);
				break;
			case WID_UR_DOWN:
			case WID_UR_UP: {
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
}

UndergroundOverlay *GetUndergroundOverlay()
{
	auto *w = static_cast<UndergroundRailWindow *>(FindWindowById(WindowClass::UndergroundRail, 0));
	return w == nullptr ? nullptr : &w->overlay;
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
	if (!_underground_rail.At(tile).empty() || tile == this->start || tile == this->end || this->InPlan(tile)) {
		this->visible.push_back(tile);
	}
}

/** Project the footprint onto the same surface tiles that the mouse picks. */
void UndergroundOverlay::Draw(ZoomLevel zoom)
{
	const int width = std::max(1, UnScaleByZoom(4 * ZOOM_BASE, zoom));
	auto project = [zoom](int x, int y) {
		Point p = RemapCoords2(x, y);
		return Point{UnScaleByZoom(p.x, zoom), UnScaleByZoom(p.y, zoom)};
	};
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
			GfxDrawLine(a.x, a.y, b.x, b.y, PC_BLACK, width + 2);
			GfxDrawLine(a.x, a.y, b.x, b.y, colour, width);
			if (tile == first || tile == last) marker(colour);
		};

		for (uint32_t id : _underground_rail.At(tile)) {
			const auto *section = _underground_rail.Get(id);
			if (section->z16 == this->z16) track(section->first, section->last, id == this->selected ? PC_YELLOW : PC_LIGHT_BLUE);
		}
		if (this->InPlan(tile)) {
			track(std::min(this->start, this->end), std::max(this->start, this->end), this->valid ? PC_GREEN : PC_RED);
		}
		if (tile == this->start || tile == this->end) marker(this->end == INVALID_TILE || this->valid ? PC_GREEN : PC_RED);
		if (tile == this->obstacle) marker(PC_ORANGE);
	}
	this->visible.clear();
}
