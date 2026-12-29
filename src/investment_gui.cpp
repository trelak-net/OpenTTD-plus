/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file investment_gui.cpp Edit, compare and commission railway projects. */

#include "stdafx.h"
#include "investment.h"
#include "rail_design.h"
#include "textbuf_gui.h"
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

enum InvestmentWidgets : WidgetID {
	WID_IP_NEW,
	WID_IP_NEXT,
	WID_IP_RENAME,
	WID_IP_COPY,
	WID_IP_DELETE,
	WID_IP_ADD,
	WID_IP_UNDO,
	WID_IP_REDO,
	WID_IP_AVOID,
	WID_IP_LOCK,
	WID_IP_WIDTH,
	WID_IP_LEVEL,
	WID_IP_STRATEGY,
	WID_IP_VEHICLE,
	WID_IP_CALC,
	WID_IP_STOP,
	WID_IP_REPRICE,
	WID_IP_HIDE,
	WID_IP_PLAY,
	WID_IP_LIMIT,
	WID_IP_RESERVE,
	WID_IP_AUTO,
	WID_IP_BUILD,
	WID_IP_ALL,
	WID_IP_BUDGET,
	WID_IP_DESIGN,
	WID_IP_PANEL,
};

static PixelColour SpeedColour(uint v)
{
	return v < 60 ? PC_ORANGE : v < 110 ? PC_YELLOW
										: PC_GREEN;
}

struct InvestmentWindow : Window {
	using Action = ProjectAction;
	uint32_t selected = 0;
	WidgetID tool = INVALID_WIDGET;
	Forecast forecast{};
	TileIndex conflict = INVALID_TILE;
	uint elapsed = 0;
	bool playing = false;
	uint position = 0;
	uint travel_ms = 0;

	InvestmentWindow(WindowDesc &desc, WindowNumber number) : Window(desc)
	{
		this->Next();
		this->InitNested(number);
		this->Refresh();
	}

	void Close(int data = 0) override
	{
		this->Window::Close(data);
		MarkWholeScreenDirty();
	}

	const Investment *Current() const
	{
		const auto it = _investments.find(this->selected);
		return it == _investments.end() || it->second.owner != _local_company ? nullptr : &it->second;
	}

	void Next()
	{
		uint32_t first = 0;
		for (const auto &[id, p] : _investments) {
			if (p.owner != _local_company) continue;
			if (first == 0) first = id;
			if (id > this->selected) {
				first = id;
				break;
			}
		}
		this->selected = first;
	}

	void Refresh()
	{
		if (this->Current() == nullptr) this->Next();
		const auto *p = this->Current();
		const bool busy = p && _calculations.contains(p->id);
		const bool edit = p && p->Editable() && !busy;
		const bool route = p && !p->stages.empty();
		const bool locked = route && std::ranges::any_of(p->stages, &ConstructionStage::locked);
		const auto old = this->conflict;
		this->conflict = route ? ProjectConflict(*p) : INVALID_TILE;
		if (p && p->failed && p->obstacle != INVALID_TILE) this->conflict = p->obstacle;
		if (this->conflict != old) MarkWholeScreenDirty();
		this->forecast = route ? p->Predict() : Forecast{};
		if (!route || !p->visible || this->position >= this->forecast.length) this->playing = false;
		const bool ready = route && !busy && !p->failed && p->done < p->stages.size() && this->conflict == INVALID_TILE;
		for (WidgetID i = WID_IP_NEXT; i <= WID_IP_BUDGET; ++i) this->SetWidgetDisabledState(i, !p || busy);
		for (auto i : {WID_IP_WIDTH, WID_IP_LEVEL, WID_IP_ADD}) this->SetWidgetDisabledState(i, !edit || locked);
		this->SetWidgetDisabledState(WID_IP_UNDO, !edit || locked || p->points.empty());
		this->SetWidgetDisabledState(WID_IP_REDO, !edit || locked || p->redo.empty());
		this->SetWidgetDisabledState(WID_IP_LOCK, !edit || !route);
		this->SetWidgetDisabledState(WID_IP_AVOID, !edit);
		this->SetWidgetDisabledState(WID_IP_STRATEGY, !edit);
		this->SetWidgetDisabledState(WID_IP_CALC, !edit || p->points.size() < 2);
		this->SetWidgetDisabledState(WID_IP_STOP, !busy);
		this->SetWidgetDisabledState(WID_IP_DESIGN, !route || busy);
		this->SetWidgetDisabledState(WID_IP_REPRICE, !route || busy);
		this->SetWidgetDisabledState(WID_IP_PLAY, !route || !p->visible || busy);
		this->SetWidgetDisabledState(WID_IP_AUTO, !ready && !(p && p->automatic));
		for (auto i : {WID_IP_RESERVE, WID_IP_BUILD, WID_IP_ALL, WID_IP_BUDGET}) {
			this->SetWidgetDisabledState(i, !ready || !CanBuildProject() || (i == WID_IP_RESERVE && p->Fee() == 0));
			this->GetWidget<NWidgetCore>(i)->SetToolTip(CanBuildProject() ? STR_NULL : STR_IP_PAUSE);
		}
		for (auto i : {WID_IP_ADD, WID_IP_AVOID, WID_IP_LOCK}) this->SetWidgetLoweredState(i, this->tool == i);
		this->SetWidgetLoweredState(WID_IP_HIDE, p && p->visible);
		this->SetWidgetLoweredState(WID_IP_AUTO, p && p->automatic);
		this->SetWidgetLoweredState(WID_IP_PLAY, this->playing);
		this->SetDirty();
	}

	void OnInvalidateData([[maybe_unused]] int data, bool gui_scope) override
	{
		if (gui_scope) this->Refresh();
	}

	void OnRealtimeTick(uint ms) override
	{
		this->elapsed += ms;
		if (this->elapsed >= 400) {
			this->elapsed = 0;
			this->Refresh();
		}
		if (!this->playing) return;
		this->travel_ms += ms * 15;
		const auto &v = this->forecast.speeds;
		while (this->position < v.size() && this->travel_ms >= 360000 / v[this->position]) {
			this->travel_ms -= 360000 / v[this->position++];
		}
		if (this->position >= v.size()) {
			this->playing = false;
			this->Refresh();
		}
		MarkWholeScreenDirty();
	}

	std::string GetWidgetString(WidgetID w, StringID id) const override
	{
		const auto *p = this->Current();
		static constexpr std::array levels = {"Auto", "0", "+3", "-1"};
		switch (w) {
			case WID_IP_NEXT:
				return GetString(STR_IP_NEXT, this->selected);
			case WID_IP_WIDTH:
				return GetString(STR_IP_WIDTH, p ? p->width : 1);
			case WID_IP_LEVEL:
				return GetString(STR_IP_LEVEL, std::string(levels[p ? p->level : 0]));
			case WID_IP_LIMIT:
				return GetString(STR_IP_LIMIT, p ? p->keep : Money(0));
			case WID_IP_STRATEGY:
				return GetString(p ? STR_IP_CHEAP + to_underlying(p->strategy) : STR_IP_STRATEGY);
			case WID_IP_VEHICLE:
				return GetString(STR_IP_VEHICLE, p ? p->speed : 160);
			default:
				return this->Window::GetWidgetString(w, id);
		}
	}

	void Activate(WidgetID w)
	{
		const auto old = this->tool;
		if (old != INVALID_WIDGET) ResetObjectToPlace();
		if (w != INVALID_WIDGET && old != w) {
			SetObjectToPlaceWnd(SPR_CURSOR_QUERY, PAL_NONE, HT_RECT, this);
			this->tool = w;
		}
		this->Refresh();
	}

	void OnPlaceObjectAbort() override
	{
		this->tool = INVALID_WIDGET;
		this->Refresh();
	}

	void Post(Action action, uint value = 0, TileIndex tile = INVALID_TILE, const std::string &name = {})
	{
		const auto *p = action == Action::New ? nullptr : this->Current();
		if (!p && action != Action::New) return;
		auto next = _next_investment;
		if (!Command<Commands::ManageInvestment>::Post(STR_IP_ERR, tile == INVALID_TILE ? TileXY(1, 1) : tile, p ? p->id : 0, p ? p->revision : 0, to_underlying(action), value, name)) return;
		this->playing = false;
		if (action == Action::New || action == Action::Copy) this->selected = next;
		if (action == Action::New) this->Activate(WID_IP_ADD);
		this->Refresh();
	}

	void OnPlaceObject([[maybe_unused]] Point pt, TileIndex tile) override
	{
		if (this->tool == WID_IP_ADD) this->Post(Action::Point, 0, tile);
		if (this->tool == WID_IP_AVOID) this->Post(Action::Exclude, 0, tile);
		if (this->tool == WID_IP_LOCK) this->Post(Action::Lock, 0, tile);
	}

	void OnQueryTextFinished(std::optional<std::string> str) override
	{
		if (str && !str->empty()) this->Post(Action::Rename, 0, INVALID_TILE, *str);
	}

	void OnClick([[maybe_unused]] Point pt, WidgetID w, [[maybe_unused]] int count) override
	{
		if (w == WID_IP_ADD || w == WID_IP_LOCK || w == WID_IP_AVOID) {
			this->Activate(w);
			return;
		}
		this->Activate(INVALID_WIDGET);
		if (w == WID_IP_NEW) {
			this->Post(Action::New);
			return;
		}
		const auto *p = this->Current();
		if (!p) return;
		auto cycle = [](uint value, uint n) { return (value + (IsCtrlPressed() ? n - 1 : 1)) % n; };
		switch (w) {
			case WID_IP_NEXT:
				this->playing = false;
				this->Next();
				this->Refresh();
				MarkWholeScreenDirty();
				break;
			case WID_IP_RENAME:
				ShowQueryString(p->name, STR_IP_NAME, 65, this, CS_ALPHANUMERAL, {});
				break;
			case WID_IP_COPY:
				this->Post(Action::Copy);
				break;
			case WID_IP_DELETE:
				this->Post(Action::Delete);
				break;
			case WID_IP_UNDO:
				this->Post(Action::Undo);
				break;
			case WID_IP_REDO:
				this->Post(Action::Redo);
				break;
			case WID_IP_WIDTH:
				this->Post(Action::Width, 1 + cycle(p->width - 1, 8));
				break;
			case WID_IP_LEVEL:
				this->Post(Action::Level, cycle(p->level, 4));
				break;
			case WID_IP_STRATEGY:
				this->Post(Action::Strategy, cycle(to_underlying(p->strategy), to_underlying(RouteStrategy::End)));
				break;
			case WID_IP_VEHICLE:
				this->Post(Action::Speed, p->speed == 100 ? 160 : p->speed == 160 ? 200
																				  : 100);
				break;
			case WID_IP_CALC:
				this->Post(Action::Calculate);
				break;
			case WID_IP_STOP:
				this->Post(Action::Cancel);
				break;
			case WID_IP_REPRICE:
				this->Post(Action::Quote);
				break;
			case WID_IP_HIDE:
				this->Post(Action::Visible);
				break;
			case WID_IP_LIMIT:
				this->Post(Action::Keep, static_cast<uint>(std::clamp<int64_t>(p->keep.base() + (IsCtrlPressed() ? -10000 : 10000), 0, 1000000000)));
				break;
			case WID_IP_RESERVE:
				this->Post(Action::Reserve);
				break;
			case WID_IP_AUTO:
				this->Post(Action::Automatic);
				break;
			case WID_IP_BUILD:
				this->Post(Action::Stage);
				break;
			case WID_IP_ALL:
				this->Post(Action::All);
				break;
			case WID_IP_BUDGET:
				this->Post(Action::Affordable);
				break;
			case WID_IP_PLAY:
				this->position = this->travel_ms = 0;
				this->playing = !this->playing;
				this->Refresh();
				MarkWholeScreenDirty();
				break;
			case WID_IP_DESIGN:
				ShowRailDesign(p);
				break;
			case WID_IP_PANEL:
				if (this->conflict != INVALID_TILE)
					ScrollMainWindowToTile(this->conflict, true);
				else if (!p->points.empty())
					ScrollMainWindowToTile(p->points[p->points.size() / 2], true);
				break;
		}
	}

	void DrawWidget(const Rect &r, WidgetID w) const override
	{
		if (w != WID_IP_PANEL) return;
		GfxFillRect(r, PC_VERY_DARK_BLUE);
		const int step = r.Height() / 10;
		auto label = [&](int row, const std::string &text) {
			DrawString(r.left + 4, r.right - 4, r.top + 4 + row * step, text, TextColour::White, {AlignmentH::Centre});
		};
		const auto *p = this->Current();
		if (!p) {
			label(3, GetString(STR_IP_EDIT));
			return;
		}
		const auto &f = this->forecast;
		label(0, GetString(STR_IP_STATUS, p->name, p->done, p->stages.size(), f.length));
		if (auto it = _calculations.find(p->id); it != _calculations.end()) {
			label(1, GetString(STR_IP_WORK, it->second.step + 1, RouteCalculation::OPTIONS));
		} else if (this->conflict != INVALID_TILE) {
			label(1, GetString(STR_MC_CONFLICT, TileX(this->conflict), TileY(this->conflict)));
		} else if (p->failed) {
			label(1, GetString(STR_IP_FAILED));
		} else if (p->done < p->stages.size()) {
			const auto &stage = p->stages[p->done];
			label(1, GetString(STR_IP_PROGRESS, p->done + 1, stage.spec.level, stage.cost - stage.credit));
		}
		if (!f.length) {
			label(4, GetString(p->failed ? STR_IP_FAILED : STR_IP_POINTS));
			return;
		}
		label(2, GetString(STR_IP_TOTAL, p->Cost(false), p->Cost(true)));
		label(3, GetString(STR_IP_PAID, p->Fee(), p->Credit()));
		label(4, GetString(STR_IP_SPEED, f.seconds, f.average, f.maximum, f.brakes));
		label(5, GetString(STR_IP_PROFIT, f.demand, f.net));
		if (!CanBuildProject() && p->done < p->stages.size())
			label(6, GetString(STR_IP_PAUSETXT));
		else
			label(6, GetString(STR_IP_MAINTENANCE, f.upkeep));
		const int y = r.bottom - step / 2;
		const int width = r.Width() - 20;
		for (uint i = 0; i < f.length; ++i) {
			const auto x = r.left + 10 + static_cast<int>(i) * width / static_cast<int>(f.length);
			const auto end = r.left + 10 + static_cast<int>(i + 1) * width / static_cast<int>(f.length);
			const int h = std::max(2, static_cast<int>(f.speeds[i]) * step / 130);
			if (x < end) GfxFillRect(x, y - h, end - 1, y, SpeedColour(f.speeds[i]));
		}
		if (this->playing) {
			const auto x = r.left + 10 + static_cast<int>(this->position) * width / static_cast<int>(f.length);
			GfxFillRect(x - 1, y - 2 * step, x + 1, y + 4, PC_WHITE);
		}
	}
};

// clang-format off
static constexpr std::initializer_list<NWidgetPart> _investment_widgets = {
 NWidget(NWID_HORIZONTAL),
  NWidget(WWT_CLOSEBOX, Colours::DarkGreen),
  NWidget(WWT_CAPTION, Colours::DarkGreen), SetStringTip(STR_IP_TITLE),
  NWidget(WWT_DEFSIZEBOX, Colours::DarkGreen),
 EndContainer(),
 NWidget(WWT_PANEL, Colours::Grey),
  NWidget(NWID_VERTICAL), SetPIP(4, 2, 4), SetPadding(4),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_IP_NEW), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_NEW),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_IP_NEXT), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_NEXT),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_IP_RENAME), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_RENAME),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_IP_COPY), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_COPY),
				NWidget(WWT_PUSHTXTBTN, Colours::Red, WID_IP_DELETE), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_DELETE),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_TEXTBTN, Colours::Yellow, WID_IP_ADD), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_ADD),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_UNDO), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_UNDO),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_REDO), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_REDO),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_IP_AVOID), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_AVOID),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_IP_LOCK), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_LOCK, STR_IP_LOCKTIP),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_WIDTH), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_IP_WIDTH, STR_IP_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_LEVEL), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_IP_LEVEL, STR_IP_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_STRATEGY), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_IP_STRATEGY, STR_IP_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_VEHICLE), SetMinimalSize(92, 20), SetFill(1, 1), SetStringTip(STR_IP_VEHICLE),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_IP_CALC), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_CALC),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_STOP), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_STOP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_REPRICE), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_REPRICE),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_IP_HIDE), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_HIDE),
				NWidget(WWT_TEXTBTN, Colours::Yellow, WID_IP_PLAY), SetMinimalSize(73, 20), SetFill(1, 1), SetStringTip(STR_IP_PLAY),
			EndContainer(),
			NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_IP_DESIGN), SetMinimalSize(404, 20), SetFill(1, 1), SetStringTip(STR_RD_OPEN),
			NWidget(WWT_EMPTY, Colours::Invalid, WID_IP_PANEL), SetMinimalSize(404, 160), SetFill(1,1),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_IP_LIMIT), SetMinimalSize(122, 20), SetFill(1, 1), SetStringTip(STR_IP_LIMIT, STR_IP_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Orange, WID_IP_RESERVE), SetMinimalSize(122, 20), SetFill(1, 1), SetStringTip(STR_IP_RESERVE),
				NWidget(WWT_TEXTBTN, Colours::Green, WID_IP_AUTO), SetMinimalSize(122, 20), SetFill(1, 1), SetStringTip(STR_IP_AUTO),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
				NWidget(WWT_PUSHTXTBTN, Colours::Green, WID_IP_BUILD), SetMinimalSize(122, 20), SetFill(1, 1), SetStringTip(STR_IP_BUILD),
				NWidget(WWT_PUSHTXTBTN, Colours::Green, WID_IP_ALL), SetMinimalSize(122, 20), SetFill(1, 1), SetStringTip(STR_IP_ALL),
				NWidget(WWT_PUSHTXTBTN, Colours::Green, WID_IP_BUDGET), SetMinimalSize(122, 20), SetFill(1, 1), SetStringTip(STR_IP_BUDGET),
			EndContainer(),
  EndContainer(),
 EndContainer(),
};
static WindowDesc _investment_desc(WindowPosition::Automatic,"investment_projects",0,0,WindowClass::UndergroundRail,WindowClass::BuildToolbar,WindowDefaultFlag::Construction,_investment_widgets);
// clang-format on

void ShowInvestmentWindow(uint32_t selected)
{
	auto *w = AllocateWindowDescFront<InvestmentWindow, true>(_investment_desc, 2);
	if (selected) {
		w->selected = selected;
		w->Refresh();
	}
	MarkWholeScreenDirty();
}

void DrawInvestments(ZoomLevel zoom)
{
	const auto *w = static_cast<const InvestmentWindow *>(FindWindowById(WindowClass::UndergroundRail, 2));
	if (!w) return;
	const auto *p = w->Current();
	if (!p || !p->visible || p->points.empty()) return;
	const int u = std::max(1, UnScaleByZoom(ZOOM_BASE, zoom));
	auto point = [&](TileIndex tile) {
		auto pt = RemapCoords(TileX(tile) * TILE_SIZE + 8, TileY(tile) * TILE_SIZE + 8, GetTileMaxZ(tile) * TILE_HEIGHT);
		return Point{UnScaleByZoom(pt.x, zoom), UnScaleByZoom(pt.y, zoom)};
	};
	auto connect = [&](Point a, Point b, PixelColour colour) {
		GfxDrawLine(a.x, a.y, b.x, b.y, PC_BLACK, 6 * u);
		GfxDrawLine(a.x, a.y, b.x, b.y, colour, 4 * u);
	};
	auto square = [&](Point a, int d, PixelColour colour) {
		GfxFillRect(a.x - d * u, a.y - d * u, a.x + d * u, a.y + d * u, colour);
	};
	TileIndex last = p->points.front();
	if (p->stages.empty()) {
		for (auto tile : p->points) {
			if (last != tile) connect(point(last), point(tile), PC_LIGHT_BLUE);
			last = tile;
		}
	}
	uint index = 0;
	Point train{};
	bool show_train = false;
	for (const auto &stage : p->stages) {
		const auto &s = stage.spec;
		const bool reverse = DistanceManhattan(last, s.last) < DistanceManhattan(last, s.first);
		const auto ink = stage.built ? PC_GREEN : stage.locked ? PC_YELLOW
				: stage.credit > 0                             ? PC_LIGHT_BLUE
															   : PC_WHITE;
		for (uint i = 0; i < stage.Length(); ++i, ++index) {
			const auto tile = i == s.Length() ? stage.corner : s.At(reverse ? s.Length() - i - 1 : i);
			const auto a = point(last), b = point(tile);
			if (last != tile) connect(a, b, w->playing && index < w->forecast.speeds.size() ? SpeedColour(w->forecast.speeds[index]) : ink);
			if (w->playing && index == w->position && index < w->forecast.speeds.size()) {
				auto time = static_cast<int>(360000 / w->forecast.speeds[index]);
				int t = std::min(time, static_cast<int>(w->travel_ms));
				train = {a.x + (b.x - a.x) * t / time, a.y + (b.y - a.y) * t / time};
				show_train = true;
			}
			last = tile;
		}
		for (uint lane = 1; lane < s.Width(); ++lane) connect(point(s.At(0, s.Offset(lane))), point(s.At(s.Length() - 1, s.Offset(lane))), ink);
	}
	for (auto tile : p->points) {
		auto a = point(tile);
		square(a, 5, PC_BLACK);
		square(a, 4, PC_WHITE);
		square(a, 2, PC_VERY_DARK_BLUE);
	}
	for (auto tile : {p->excluded, w->conflict}) {
		if (tile == INVALID_TILE) continue;
		auto a = point(tile);
		for (int sign : {-1, 1}) GfxDrawLine(a.x - 6 * u, a.y - sign * 6 * u, a.x + 6 * u, a.y + sign * 6 * u, tile == w->conflict ? PC_RED : PC_ORANGE, 3 * u);
	}
	if (show_train) {
		for (int i = 0; i < 3; ++i) {
			int x = train.x - 10 * u + i * 7 * u;
			GfxFillRect(x, train.y - 8 * u, x + 7 * u, train.y + u, PC_BLACK);
			GfxFillRect(x + u, train.y - 7 * u, x + 6 * u, train.y, PC_WHITE);
			GfxFillRect(x + 2 * u, train.y - 6 * u, x + 5 * u, train.y - 3 * u, PC_VERY_DARK_BLUE);
		}
	}
}
