/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file corridor_gui.cpp Main line construction and deck inspection. */

#include "stdafx.h"
#include "corridor.h"
#include "rail_design.h"
#include "investment.h"
#include "bridge_map.h"
#include "command_func.h"
#include "company_func.h"
#include "gfx_func.h"
#include "landscape.h"
#include "palette_func.h"
#include "strings_func.h"
#include "tilehighlight_func.h"
#include "track_func.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include "table/sprites.h"
#include "table/strings.h"
#include "safeguards.h"

enum CorridorWidgets : WidgetID {
	WID_MC_PICK,
	WID_MC_NEW,
	WID_MC_VIEW,
	WID_MC_RAIL,
	WID_MC_LEVEL,
	WID_MC_IN,
	WID_MC_OUT,
	WID_MC_GROUP,
	WID_MC_GAP,
	WID_MC_SPAN,
	WID_MC_SIGNALS,
	WID_MC_LOOP,
	WID_MC_MOVE,
	WID_MC_BRIDGE,
	WID_MC_LINE,
	WID_MC_LINK,
	WID_MC_BUILD,
	WID_MC_REMOVE,
	WID_MC_EXTEND,
	WID_MC_PANEL,
};

struct CorridorWindow : Window {
	WidgetID tool = WID_MC_PICK;
	uint32_t selected = 0;
	uint line = 0;
	bool all_levels = true;
	CorridorSpec spec{};
	TileIndex conflict = INVALID_TILE;
	StringID reason = STR_MC_CONFLICT;
	TileIndex lift = INVALID_TILE;
	uint pier = UINT32_MAX;
	std::optional<Corridor> preview;
	bool valid = false;

	CorridorWindow(WindowDesc &desc, WindowNumber number) : Window(desc) { this->InitNested(number); }

	void Close(int data = 0) override
	{
		this->Window::Close(data);
		MarkWholeScreenDirty();
	}

	void Activate(WidgetID mode)
	{
		SetObjectToPlaceWnd(mode == WID_MC_PICK ? SPR_CURSOR_QUERY : SPR_CURSOR_SWNE_TRACK, PAL_NONE, HT_RECT, this);
		this->tool = mode;
		this->pier = UINT32_MAX;
		this->lift = INVALID_TILE;
		if (mode != WID_MC_MOVE) {
			this->selected = 0;
			this->spec.first = this->spec.last = INVALID_TILE;
		}
		this->Refresh();
	}

	void Refresh()
	{
		const auto *section = _corridors.Get(this->selected);
		const bool edit = this->tool == WID_MC_NEW;
		this->valid = false;
		this->preview.reset();
		this->conflict = INVALID_TILE;
		if (edit && this->spec.last != INVALID_TILE) {
			this->preview.emplace(this->spec, _local_company, _corridors.next);
			auto quoted = PlanCorridor(*this->preview, this->conflict);
			this->valid = quoted.Succeeded();
			this->reason = quoted.GetErrorMessage() == STR_MC_SUPPORT ? STR_MC_SUPPORT : STR_MC_CONFLICT;
		}
		for (WidgetID i = WID_MC_RAIL; i <= WID_MC_LOOP; ++i) this->SetWidgetDisabledState(i, !edit);
		for (auto mode : {WID_MC_PICK, WID_MC_NEW, WID_MC_MOVE, WID_MC_BRIDGE}) this->SetWidgetLoweredState(mode, this->tool == mode);
		this->SetWidgetLoweredState(WID_MC_VIEW, this->all_levels);
		this->SetWidgetDisabledState(WID_MC_MOVE, section == nullptr || section->piers.empty());
		this->SetWidgetDisabledState(WID_MC_SIGNALS, !edit || this->spec.level != 0);
		this->SetWidgetDisabledState(WID_MC_LOOP, !edit || this->spec.level != 0);
		this->SetWidgetLoweredState(WID_MC_LOOP, this->spec.loop);
		this->SetWidgetLoweredState(WID_MC_SIGNALS, this->spec.signals && this->spec.level == 0);
		this->SetWidgetDisabledState(WID_MC_BUILD, !this->valid);
		this->SetWidgetDisabledState(WID_MC_REMOVE, section == nullptr);
		this->SetWidgetDisabledState(WID_MC_EXTEND, section == nullptr || section->spec.road || section->spec.Width() >= 8 || section->spec.Length() > 513);
		this->SetWidgetDisabledState(WID_MC_LINK, section == nullptr);
		this->SetWidgetLoweredState(WID_MC_LINK, section != nullptr && (section->lines & (1U << this->line)));
		this->SetDirty();
		MarkWholeScreenDirty();
	}

	std::string GetWidgetString(WidgetID w, StringID id) const override
	{
		const auto &s = this->spec;
		switch (w) {
			case WID_MC_IN:
				return GetString(STR_MC_IN, s.in);
			case WID_MC_OUT:
				return GetString(STR_MC_OUT, s.out);
			case WID_MC_GROUP:
				return GetString(STR_MC_GROUP, s.group);
			case WID_MC_GAP:
				return GetString(STR_MC_GAP, s.gap);
			case WID_MC_SPAN:
				return GetString(STR_MC_SPAN, s.span);
			case WID_MC_LEVEL:
				return GetString(STR_MC_LEVEL, s.level);
			case WID_MC_LINE:
				return GetString(STR_MC_LINE, this->line + 1);
			case WID_MC_RAIL:
				return GetString(s.road ? STR_MC_ROAD : STR_MC_RAIL);
			default:
				return this->Window::GetWidgetString(w, id);
		}
	}

	void OnInvalidateData([[maybe_unused]] int data, bool gui_scope) override
	{
		if (gui_scope) this->Refresh();
	}

	void OnRealtimeTick([[maybe_unused]] uint ms) override
	{
		if (this->lift != INVALID_TILE) this->SetWidgetDirty(WID_MC_PANEL);
	}

	void OnPlaceObjectAbort() override
	{
		this->tool = INVALID_WIDGET;
		this->Refresh();
	}

	void OnPlaceObject([[maybe_unused]] Point pt, TileIndex tile) override
	{
		auto &s = this->spec;
		if (this->tool == WID_MC_NEW) {
			if (s.first == INVALID_TILE || s.last != INVALID_TILE) {
				s.first = tile;
				s.last = INVALID_TILE;
			} else {
				s.last = tile;
				if (s.first > s.last) std::swap(s.first, s.last);
			}
		} else if (this->tool == WID_MC_BRIDGE) {
			Command<Commands::ManageCorridor>::Post(STR_MC_ERR, tile, tile, 0, 0, to_underlying(CorridorAction::Lift), 0);
			this->lift = tile;
		} else if (this->tool == WID_MC_MOVE) {
			const auto *c = _corridors.Get(this->selected);
			if (c == nullptr || !c->tracks.contains(tile)) return;
			uint pos = s.AlongX() ? TileX(tile) - TileX(s.first) : TileY(tile) - TileY(s.first);
			if (this->pier == UINT32_MAX) {
				if (c->PierAt(tile)) this->pier = pos;
			} else {
				Command<Commands::ManageCorridor>::Post(STR_MC_ERR, s.first, s.last, this->pier, c->id, to_underlying(CorridorAction::MovePier), pos);
				this->pier = UINT32_MAX;
			}
		} else {
			const auto old = this->selected;
			this->selected = 0;
			this->lift = _lift_bridges.contains(tile) ? tile : INVALID_TILE;
			for (auto id : _corridors.At(tile)) {
				const auto *c = _corridors.Get(id);
				if (c->owner != _local_company) continue;
				if (this->selected == 0 || id > old) this->selected = id;
				if (id > old) break;
			}
			if (const auto *c = _corridors.Get(this->selected)) s = c->spec;
		}
		this->Refresh();
	}

	void OnClick([[maybe_unused]] Point pt, WidgetID w, [[maybe_unused]] int count) override
	{
		auto cycle = [](int value, int low, int high) { return IsCtrlPressed() ? (value <= low ? high : value - 1) : (value >= high ? low : value + 1); };
		auto &s = this->spec;
		switch (w) {
			case WID_MC_PICK:
			case WID_MC_NEW:
			case WID_MC_MOVE:
			case WID_MC_BRIDGE:
				this->Activate(w);
				return;
			case WID_MC_VIEW:
				this->all_levels = !this->all_levels;
				break;
			case WID_MC_RAIL:
				s.road = !s.road;
				if (s.road) {
					s.level = std::max(s.level, 3);
					s.in = s.out = 1;
					s.loop = false;
				}
				break;
			case WID_MC_LEVEL:
				s.level = cycle(s.level, s.road ? 1 : -64, 64);
				if (s.level != 0) {
					s.out = s.in;
					s.loop = false;
				}
				break;
			case WID_MC_IN:
				s.in = cycle(s.in, 1, s.road ? 4 : 8);
				if (s.level != 0) s.out = s.in;
				break;
			case WID_MC_OUT:
				s.out = cycle(s.out, 1, s.road ? 4 : 8);
				if (s.level != 0) s.in = s.out;
				break;
			case WID_MC_GAP:
				s.gap = cycle(s.gap, 0, 8);
				break;
			case WID_MC_GROUP:
				s.group = cycle(s.group, 1, 8);
				break;
			case WID_MC_SPAN:
				s.span = cycle(s.span, 2, 12);
				break;
			case WID_MC_LOOP:
				s.loop = !s.loop;
				break;
			case WID_MC_SIGNALS:
				s.signals = !s.signals;
				break;
			case WID_MC_LINE:
				this->line = cycle(this->line, 0, 7);
				break;
			case WID_MC_LINK:
			case WID_MC_REMOVE:
			case WID_MC_BUILD: {
				auto action = w == WID_MC_LINK ? CorridorAction::Assign : w == WID_MC_REMOVE ? CorridorAction::Remove
																							 : CorridorAction::Build;
				auto next = _corridors.next;
				if (Command<Commands::ManageCorridor>::Post(STR_MC_ERR, s.first, s.last, s.Pack(), this->selected, to_underlying(action), this->line) && w != WID_MC_LINK) {
					this->tool = WID_MC_PICK;
					this->selected = w == WID_MC_BUILD ? next : 0;
				}
				break;
			}
			case WID_MC_EXTEND: {
				const auto *c = _corridors.Get(this->selected);
				if (!c) break;
				const auto &base = c->spec;
				RailLayout layout = RailLayout::FromCorridor(*c);
				layout.spacing = layout.tracks = 1;
				int offset = IsCtrlPressed() ? -1 : static_cast<int>(base.Offset(base.Width() - 1) + 1);
				int coord = static_cast<int>(base.AlongX() ? TileY(base.first) : TileX(base.first)) + offset;
				if (coord < 0 || coord >= static_cast<int>(base.AlongX() ? Map::SizeY() : Map::SizeX())) return;
				layout.anchor = base.AlongX() ? TileXY(TileX(base.first), coord) : TileXY(coord, TileY(base.first));
				auto next = _next_investment;
				if (Command<Commands::ManageInvestment>::Post(STR_RD_ERROR, layout.anchor, 0, 0, to_underlying(ProjectAction::DesignQuote), 0, layout.Encode())) ShowInvestmentWindow(next);
				return;
			}
			case WID_MC_PANEL:
				if (s.first != INVALID_TILE) ScrollMainWindowToTile(s.first, true);
				break;
		}
		this->Refresh();
	}

	void DrawWidget(const Rect &r, WidgetID w) const override
	{
		if (w != WID_MC_PANEL) return;
		GfxFillRect(r, PC_VERY_DARK_BLUE);
		auto label = [&](int row, const std::string &text) { DrawString(r.left, r.right, r.top + 5 + row * 16, text, TextColour::White, {AlignmentH::Centre}); };
		const auto *c = this->preview ? &*this->preview : _corridors.Get(this->selected);
		if (auto it = _lift_bridges.find(this->lift); it != _lift_bridges.end()) {
			label(0, GetString(STR_MC_LOCK, GetString(STR_MC_CLOSED + to_underlying(it->second.phase)), it->second.ticks));
		} else if (this->tool == WID_MC_BRIDGE) {
			label(0, GetString(STR_MC_LIFT));
		} else if (this->conflict != INVALID_TILE) {
			label(0, GetString(this->reason, TileX(this->conflict), TileY(this->conflict)));
			label(1, GetString(STR_MC_BAD));
		} else if (c == nullptr) {
			label(0, GetString(STR_MC_HINT));
		} else {
			label(0, this->tool == WID_MC_MOVE ? GetString(STR_MC_PIER) : GetString(STR_MC_TOTAL, c->spec.Length(), c->piers.size(), c->Cost()));
			label(1, GetString(STR_MC_QUOTE, c->track_cost, c->civil_cost));
		}
		uint length, sections;
		auto cost = _corridors.Total(_local_company, 1U << this->line, length, sections);
		label(2, GetString(STR_MC_INFO, this->line + 1, sections, length, cost));
		const int cx = (r.left + r.right) / 2;
		for (uint lane = 0; lane < this->spec.Width(); ++lane) {
			int x = cx + (2 * static_cast<int>(lane) - static_cast<int>(this->spec.Width()) + 1) * 18;
			auto col = lane / this->spec.group % 2 == 0 ? PC_LIGHT_BLUE : PC_ORANGE;
			GfxFillRect(x - 14, r.bottom - 12, x + 14, r.bottom - 7, col);
			if (lane % this->spec.group == 0) GfxFillRect(x - 14, r.bottom - 6, x - 11, r.bottom - 2, col);
		}
	}
};

// clang-format off
static constexpr std::initializer_list<NWidgetPart> _main_widgets = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::DarkGreen),
		NWidget(WWT_CAPTION, Colours::DarkGreen), SetStringTip(STR_MC_TITLE),
		NWidget(WWT_DEFSIZEBOX, Colours::DarkGreen),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::Grey),
		NWidget(NWID_VERTICAL), SetPIP(4, 2, 4), SetPadding(4),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_MC_PICK), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_PICK),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_MC_NEW), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_NEW),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_MC_VIEW), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_VIEW),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_MC_BRIDGE), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_BRIDGE),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MC_RAIL), SetMinimalSize(184, 20), SetFill(1, 1), SetStringTip(STR_MC_RAIL),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MC_LEVEL), SetMinimalSize(184, 20), SetFill(1, 1), SetStringTip(STR_MC_LEVEL, STR_MC_HELP),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MC_IN), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_IN, STR_MC_HELP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MC_OUT), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_OUT, STR_MC_HELP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MC_GROUP), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_GROUP, STR_MC_HELP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MC_GAP), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_GAP, STR_MC_HELP),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MC_SPAN), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_SPAN, STR_MC_HELP),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_MC_MOVE), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_MOVE),
				NWidget(WWT_TEXTBTN, Colours::Green, WID_MC_SIGNALS), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_SIGNALS),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_MC_LOOP), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_LOOP),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_MC_LINE), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_LINE),
				NWidget(WWT_TEXTBTN, Colours::LightBlue, WID_MC_LINK), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_LINK),
				NWidget(WWT_PUSHTXTBTN, Colours::Green, WID_MC_BUILD), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_BUILD),
				NWidget(WWT_PUSHTXTBTN, Colours::Red, WID_MC_REMOVE), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_MC_REMOVE),
			EndContainer(),
			NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_MC_EXTEND), SetMinimalSize(368, 20), SetFill(1, 1), SetStringTip(STR_RD_EXTEND, STR_RD_EXTTIP),
			NWidget(WWT_EMPTY, Colours::Invalid,WID_MC_PANEL), SetMinimalSize(368,73), SetFill(1,1),
		EndContainer(),
	EndContainer(),
};
static WindowDesc _main_desc(WindowPosition::Automatic, "main_lines", 0, 0, WindowClass::UndergroundRail, WindowClass::BuildToolbar, WindowDefaultFlag::Construction, _main_widgets);
// clang-format on

void ShowCorridorWindow()
{
	auto *w = AllocateWindowDescFront<CorridorWindow, true>(_main_desc, 1);
	w->Activate(WID_MC_PICK);
}

void DrawCorridors(ZoomLevel zoom)
{
	const auto *w = static_cast<const CorridorWindow *>(FindWindowById(WindowClass::UndergroundRail, 1));
	const int unit = std::max(1, UnScaleByZoom(2 * ZOOM_BASE, zoom));
	auto point = [&](TileIndex tile, int z) {
		auto p = RemapCoords(TileX(tile) * TILE_SIZE + 8, TileY(tile) * TILE_SIZE + 8, z * TILE_HEIGHT);
		return Point{UnScaleByZoom(p.x, zoom), UnScaleByZoom(p.y, zoom)};
	};
	auto draw = [&](const Corridor &c, bool preview) {
		const auto &s = c.spec;
		const bool selected = preview || (w && w->selected == c.id);
		if (s.level <= 0 && !selected && (!w || !w->all_levels || s.level == 0)) return;
		auto ink = preview && !w->valid ? PC_RED : selected ? PC_YELLOW
															: PC_LIGHT_BLUE;
		if (s.level == 0) {
			for (const auto &[tile, bits] : c.tracks) {
				if (!IsValidTile(tile)) continue;
				auto p = point(tile, GetTileMaxZ(tile));
				for (auto track : bits) {
					auto td = TrackToTrackdir(track);
					for (auto side : {TrackdirToExitdir(td), TrackdirToExitdir(ReverseTrackdir(td))}) {
						auto q = point(TileAddByDiagDir(tile, side), GetTileMaxZ(tile));
						GfxDrawLine(p.x, p.y, (p.x + q.x) / 2, (p.y + q.y) / 2, ink, unit);
					}
				}
			}
			return;
		}
		if (c.tracks.empty()) return;
		int z = std::max(s.level, 0);
		for (uint lane = 0; lane < s.Width(); ++lane) {
			auto offset = s.Offset(lane);
			auto a = point(s.At(0, offset), z);
			auto b = point(s.At(s.Length() - 1, offset), z);
			if (s.level > 0 && lane % s.group == 0) {
				for (uint pos : c.piers) {
					auto tile = s.At(pos, offset);
					auto p = point(tile, z);
					auto q = point(tile, GetTileMaxZ(tile));
					GfxDrawLine(p.x, p.y, q.x, q.y, PC_BLACK, 5 * unit);
					GfxDrawLine(p.x, p.y, q.x, q.y, PC_GREY, 4 * unit);
					GfxDrawLine(p.x - unit, p.y, q.x - unit, q.y, PC_WHITE, unit);
					auto edge = point(s.At(pos, s.Offset(std::min(lane + s.group, s.Width()) - 1)), z);
					GfxDrawLine(p.x, p.y + 3 * unit, edge.x, edge.y + 3 * unit, PC_DARK_GREY, 3 * unit);
				}
			}
			auto stripe = [&](int dy, PixelColour colour, int width) { GfxDrawLine(a.x, a.y + dy * unit, b.x, b.y + dy * unit, colour, std::max(1, width * unit)); };
			if (s.level > 0) {
				stripe(2, PC_BLACK, 11);
				stripe(1, PC_GREY, 10);
				stripe(0, PC_DARK_GREY, 9);
			}
			auto colour = selected ? ink : lane / s.group % 2 == 0 ? PC_LIGHT_BLUE
																   : PC_ORANGE;
			if (s.road) {
				stripe(-4, colour, 1);
				stripe(4, colour, 1);
				for (uint j = 0; j + 1 < s.Length(); j++) {
					auto p = point(s.At(j, offset), z);
					auto q = point(s.At(j + 1, offset), z);
					GfxDrawLine(p.x, p.y, (p.x + q.x) / 2, (p.y + q.y) / 2, PC_WHITE, unit);
				}
			} else {
				stripe(0, PC_BLACK, 5);
				stripe(-1, colour, 1);
				stripe(1, colour, 1);
			}
		}
	};
	for (const auto &[id, c] : _corridors.sections) draw(c, false);
	if (w && w->preview) draw(*w->preview, true);
	if (w && w->tool == WID_MC_NEW && w->spec.first != INVALID_TILE) {
		auto tile = w->conflict == INVALID_TILE ? w->spec.first : w->conflict;
		auto p = point(tile, GetTileMaxZ(tile));
		GfxFillRect(p.x - unit * 2, p.y - unit * 2, p.x + unit * 2, p.y + unit * 2, w->conflict == INVALID_TILE ? PC_YELLOW : PC_RED);
	}
	for (const auto &[tile, lift] : _lift_bridges) {
		auto p = point(tile, GetBridgeHeight(lift.north));
		const int dx = UnScaleByZoom(16 * ZOOM_BASE, zoom);
		const int dy = GetBridgeAxis(tile) == Axis::X ? -dx / 2 : dx / 2;
		uint amount = lift.phase == LiftPhase::Opening ? LiftBridge::LIFT_TICKS - lift.ticks : lift.phase == LiftPhase::Open ? LiftBridge::LIFT_TICKS
				: lift.phase == LiftPhase::Closing                                                                           ? lift.ticks
																															 : 0;
		for (int side : {-1, 1}) {
			auto x = p.x + side * dx;
			auto y = p.y + side * dy;
			if (amount > 0) GfxDrawLine(x, y, p.x + side * dx * static_cast<int>(amount) / 48, p.y + (side * dy - dx) * static_cast<int>(amount) / 48, PC_ORANGE, 5 * unit);
			GfxFillRect(x - unit, y - 2 * unit, x + unit, y, lift.phase == LiftPhase::Closed ? PC_GREEN : PC_RED);
		}
	}
}
