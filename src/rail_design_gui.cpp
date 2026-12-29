/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_design_gui.cpp Linked plan, vertical profile and template controls. */

#include "stdafx.h"
#include <utility>
#include "rail_design.h"
#include "investment.h"
#include "fileio_func.h"
#include "dropdown_func.h"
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

enum RailDesignWidgets : WidgetID {
	WID_RD_NEW,
	WID_RD_NEXT,
	WID_RD_SAVE,
	WID_RD_PLACE,
	WID_RD_PICK,
	WID_RD_DELETE,
	WID_RD_WIDTH,
	WID_RD_GAP,
	WID_RD_LANE,
	WID_RD_RISE,
	WID_RD_ZOOMX,
	WID_RD_ZOOMY,
	WID_RD_SHAPE,
	WID_RD_LEFT,
	WID_RD_LENGTH,
	WID_RD_RADIUS,
	WID_RD_LOCK,
	WID_RD_ADD,
	WID_RD_SPLIT,
	WID_RD_MERGE,
	WID_RD_RAISE,
	WID_RD_LOWER,
	WID_RD_FLAT,
	WID_RD_FIT,
	WID_RD_SMOOTH,
	WID_RD_SLOT,
	WID_RD_STORE,
	WID_RD_LOAD,
	WID_RD_ROTATE,
	WID_RD_MX,
	WID_RD_MY,
	WID_RD_TRAFFIC,
	WID_RD_REFRESH,
	WID_RD_DETACH,
	WID_RD_EASE,
	WID_RD_UNDO,
	WID_RD_REDO,
	WID_RD_BUILD,
	WID_RD_STAGE,
	WID_RD_STOCK,
	WID_RD_CANVAS,
	WID_RD_SCROLLBAR,
	WID_RD_STATUS,
};

namespace {
using Shape = AlignmentShape;
using Action = ProjectAction;
static constexpr int CHARTS = 6;

/** Keep all chart dimensions in screen pixels, including at fractional GUI scales. */
static int LabelWidth()
{
	return ScaleGUITrad(94);
}

static int ProfileHeight()
{
	return ScaleGUITrad(76);
}

static int ChartHeight()
{
	return std::max(ScaleGUITrad(31), 2 * GetCharacterHeight(FontSize::Normal) + 6);
}

static int PlanHeight(const Rect &r)
{
	const int spare = r.Height() - ProfileHeight() - (CHARTS - 1) * ChartHeight();
	return std::max(spare, std::min(r.Height(), ScaleGUITrad(140)));
}

static constexpr PixelColour colours[] = {PC_YELLOW, PC_LIGHT_BLUE, PC_GREEN, PC_ORANGE, PC_WHITE, PC_RED, PC_LIGHT_YELLOW, PC_GREY};

std::string LevelLabel(int z)
{
	return fmt::format("{}", static_cast<double>(z) / Z16_LEVEL);
}

struct RailDesignWindow : Window {
	DesignHistory history{};
	DesignPlan plan{};
	RailLibrary library{};
	uint32_t selected = 0;
	uint32_t revision = 0;
	uint leg = 0;
	uint lane = 0;
	uint slot = 1;
	uint preset = 0;
	uint zoom_x = 2;
	uint zoom_y = 2;
	WidgetID tool = INVALID_WIDGET;
	int hover = -1;
	int drag = -1;
	Point origin{};
	Point pointer{};
	Point last_view{};
	bool automatic_height = false;
	uint elapsed = 0;
	StringID error = STR_NULL;
	std::string file = _personal_dir + "rail-templates.dat";

	RailDesignWindow(WindowDesc &desc, WindowNumber number) : Window(desc)
	{
		this->history.layout.legs.emplace_back();
		this->InitNested(number);
		this->FitToView();
		if (!this->library.Read(this->file)) this->error = STR_RD_LIBERR;
		this->Next();
	}

	/** Leave map space for placement, even when the game moves to a smaller display.
	 * Apply this limit only on opening or a change of the usable screen area. */
	void FitToView()
	{
		int top = GetMainViewTop();
		const int bottom = GetMainViewBottom();
		/* Leave the construction tools accessible even while placing a design. */
		const Window *bar = FindWindowById(WindowClass::BuildToolbar, TransportType::Rail);
		if (bar != nullptr && bar->top <= top && bottom - bar->top - bar->height >= static_cast<int>(this->nested_root->smallest_y)) top = bar->top + bar->height;
		const Point available{_screen.width, bottom - top};
		if (available == this->last_view) return;
		this->last_view = available;
		const int dx = std::min(0, available.x * 4 / 5 - this->width);
		const int dy = std::min(0, available.y - this->height);
		if (dx || dy) ResizeWindow(this, dx, dy, false, false);
		this->SetDirty();
		this->left = std::clamp(this->left, 0, std::max(0, available.x - this->width));
		this->top = std::clamp(this->top, top, std::max(top, bottom - this->height));
		this->SetDirty();
	}

	void OnResize() override
	{
		const auto r = this->GetWidget<NWidgetBase>(WID_RD_CANVAS)->GetCurrentRect();
		auto *scroll = this->GetScrollbar(WID_RD_SCROLLBAR);
		scroll->SetCapacity(r.Height());
		scroll->SetStepSize(ChartHeight());
		scroll->SetCount(PlanHeight(r) + ProfileHeight() + (CHARTS - 1) * ChartHeight());
	}

	/** The plan and profiles scroll together. Drawing, hit testing and dragging use the same origin. */
	Rect ChartRect() const
	{
		return this->GetWidget<NWidgetBase>(WID_RD_CANVAS)->GetCurrentRect().Translate(0, -this->GetScrollbar(WID_RD_SCROLLBAR)->GetPosition());
	}

	void Close(int data = 0) override
	{
		this->Window::Close(data);
		MarkWholeScreenDirty();
	}

	const RailProject *Current() const
	{
		auto it = _rail_projects.find(this->selected);
		return it == _rail_projects.end() || it->second.owner != _local_company ? nullptr : &it->second;
	}

	bool Built() const
	{
		const auto *p = this->Current();
		return p && !p->installed.empty();
	}

	uint Track() const { return this->lane == 0 ? 0 : this->lane - 1; }
	const std::vector<ProfileSample> &Profile() const
	{
		static const std::vector<ProfileSample> empty;
		return this->Track() < this->plan.lanes.size() ? this->plan.lanes[this->Track()] : empty;
	}

	void Refresh()
	{
		const auto &d = this->history.layout;
		this->leg = std::min(this->leg, static_cast<uint>(d.legs.size() - 1));
		if (this->lane > d.tracks) this->lane = 0;
		const bool locked = d.legs[this->leg].locked;
		this->plan = PlanRailDesign(d, _local_company, this->Current());
		this->hover = -1;
		if (this->Profile().empty()) this->GetScrollbar(WID_RD_SCROLLBAR)->SetPosition(0);
		this->SetWidgetLoweredState(WID_RD_LOCK, locked);
		this->SetWidgetLoweredState(WID_RD_TRAFFIC, d.traffic);
		this->SetWidgetLoweredState(WID_RD_PLACE, this->tool == WID_RD_PLACE);
		this->SetWidgetLoweredState(WID_RD_PICK, this->tool == WID_RD_PICK);
		for (auto i : {WID_RD_LOWER, WID_RD_RAISE, WID_RD_FLAT, WID_RD_SMOOTH, WID_RD_FIT, WID_RD_SHAPE, WID_RD_LEFT, WID_RD_LENGTH, WID_RD_RADIUS, WID_RD_SPLIT, WID_RD_MERGE}) this->SetWidgetDisabledState(i, locked);
		this->SetWidgetDisabledState(WID_RD_UNDO, this->history.undo.empty());
		this->SetWidgetDisabledState(WID_RD_REDO, this->history.redo.empty());
		this->SetWidgetDisabledState(WID_RD_SAVE, d.anchor == INVALID_TILE || this->Built());
		this->SetWidgetDisabledState(WID_RD_DELETE, this->selected == 0);
		Investment preview{0, _current_company};
		const bool straight = d.ToStages(preview);
		this->GetWidget<NWidgetCore>(WID_RD_STAGE)->SetToolTip(straight ? STR_RD_STAGETIP : STR_RD_CONVERSION);
		this->SetWidgetDisabledState(WID_RD_STAGE, this->Built() || !straight || !this->plan.valid);
		this->SetWidgetDisabledState(WID_RD_LOAD, !this->library.slots.contains(this->slot));
		this->SetWidgetDisabledState(WID_RD_DETACH, d.slot == 0);
		this->SetWidgetDisabledState(WID_RD_REFRESH, !d.slot || !this->library.slots.contains(d.slot) || this->library.slots.at(d.slot).version <= d.version);
		this->SetWidgetDisabledState(WID_RD_ADD, d.legs.size() >= RailLayout::MAX_LEGS);
		this->SetWidgetDisabledState(WID_RD_BUILD, !this->plan.valid || !CanBuildProject() || (this->Built() && this->Current()->layout == d));
		this->GetWidget<NWidgetCore>(WID_RD_BUILD)->SetToolTip(CanBuildProject() ? STR_NULL : STR_IP_PAUSE);
		this->SetDirty();
		MarkWholeScreenDirty();
	}

	void Open(RailLayout layout, uint32_t id = 0, bool keep_selection = false)
	{
		this->automatic_height = layout.anchor == INVALID_TILE && !layout.slot && layout.z == 0;
		this->selected = id;
		this->revision = id ? _rail_projects.at(id).revision : 0;
		if (!keep_selection) this->leg = this->lane = 0;
		this->GetScrollbar(WID_RD_SCROLLBAR)->SetPosition(0);
		if (layout.legs.empty()) layout.legs.emplace_back();
		if (layout.slot) this->slot = layout.slot;
		this->history = DesignHistory{std::move(layout)};
		this->Refresh();
	}

	void Next()
	{
		const RailProject *first = nullptr;
		for (const auto &[id, p] : _rail_projects) {
			if (p.owner != _local_company) continue;
			if (first == nullptr) first = &p;
			if (id > this->selected) {
				first = &p;
				break;
			}
		}
		if (first)
			this->Open(first->layout, first->id);
		else
			this->Open({});
	}

	void StartTool(WidgetID mode)
	{
		if (this->tool != INVALID_WIDGET) ResetObjectToPlace();
		SetObjectToPlaceWnd(SPR_CURSOR_QUERY, PAL_NONE, HT_RECT, this);
		this->tool = mode;
		this->Refresh();
	}

	void OnPlaceObjectAbort() override
	{
		this->tool = INVALID_WIDGET;
		this->drag = -1;
		this->Refresh();
	}

	void OnPlaceObject([[maybe_unused]] Point pt, TileIndex tile) override
	{
		auto d = this->history.layout;
		const auto mode = this->tool;
		ResetObjectToPlace();
		if (mode == WID_RD_PICK) {
			for (auto id : _alignments.At(tile)) {
				auto *p = _alignments.Get(id);
				if (IsCtrlPressed() && p->owner == _local_company) {
					auto next = _next_rail_project;
					if (Command<Commands::ManageInvestment>::Post(STR_RD_ERROR, p->spec.tile, 0, 0, to_underlying(Action::DesignAdopt), id, "") && _rail_projects.contains(next)) this->Open(_rail_projects.at(next).layout, next);
					return;
				}
				if (p->spec.way == AlignmentWay::Rail) {
					this->Open(RailLayout::FromTrack(*p));
					return;
				}
			}
			for (auto id : _corridors.At(tile)) {
				const auto *c = _corridors.Get(id);
				if (c->spec.road) continue;
				auto copy = RailLayout::FromCorridor(*c);
				if (copy.Valid()) {
					this->Open(std::move(copy));
					return;
				}
			}
			this->error = STR_RD_IMPORT;
		} else if (mode == WID_RD_PLACE) {
			/* New tracks start at the terrain level. Keep explicit heights when moving a design. */
			if (this->automatic_height && d.anchor == INVALID_TILE) d.z = GetTileMaxZ(tile) * Z16_LEVEL;
			d.anchor = tile;
			if (this->Built())
				this->Open(std::move(d));
			else
				this->history.Edit(std::move(d));
		}
		this->Refresh();
	}

	void Post(Action action)
	{
		const auto &d = this->history.layout;
		uint32_t id = this->selected ? this->selected : _next_rail_project;
		if (this->plan.cost > Money(UINT32_MAX)) return;
		if (!Command<Commands::ManageInvestment>::Post(STR_RD_ERROR, d.anchor, this->selected, this->revision, to_underlying(action), static_cast<uint32_t>(this->plan.cost.base()), d.Encode())) return;
		if (action == Action::DesignDelete) {
			this->Next();
			return;
		}
		auto it = _rail_projects.find(id);
		/* Keep editing the same leg and track after the command updates the project. */
		if (it != _rail_projects.end()) this->Open(it->second.layout, id, true);
	}

	std::string GetWidgetString(WidgetID w, StringID id) const override
	{
		const auto &d = this->history.layout;
		const auto &s = d.legs[this->leg];
		switch (w) {
			case WID_RD_BUILD:
				return GetString(this->Built() ? STR_RD_UPDATE : STR_RD_BUILD);
			case WID_RD_NEXT:
				return GetString(STR_RD_NEXT, this->selected);
			case WID_RD_WIDTH:
				return GetString(STR_RD_WIDTH, d.tracks);
			case WID_RD_LANE:
				return this->lane ? GetString(STR_RD_LANE, this->lane) : GetString(STR_RD_ALL);
			case WID_RD_GAP:
				return GetString(STR_RD_GAP, d.spacing);
			case WID_RD_RISE:
				if (this->automatic_height && d.anchor == INVALID_TILE) return GetString(STR_UNDERGROUND_AUTO);
				return GetString(STR_RD_RISE, LevelLabel(d.z));
			case WID_RD_ZOOMX:
				return GetString(STR_RD_ZOOMX, this->zoom_x);
			case WID_RD_ZOOMY:
				return GetString(STR_RD_ZOOMY, this->zoom_y);
			case WID_RD_SHAPE:
				return GetString(s.shape == Shape::Line ? STR_RD_SHAPE : STR_ALIGNMENT_LINE + to_underlying(s.shape));
			case WID_RD_LEFT:
				return GetString(s.left ? STR_RD_LEFT : STR_RD_RIGHT);
			case WID_RD_LENGTH:
				return GetString(STR_RD_LENGTH, s.length);
			case WID_RD_RADIUS:
				return GetString(STR_RD_RADIUS, s.radius);
			case WID_RD_SLOT:
				return GetString(STR_RD_SLOT, this->slot);
			default:
				return this->Window::GetWidgetString(w, id);
		}
	}

	void OnDropdownSelect(WidgetID widget, int index, int) override
	{
		if (widget != WID_RD_SHAPE || index < 0 || index > to_underlying(Shape::Slip)) return;
		auto d = this->history.layout;
		auto &leg = d.legs[this->leg];
		if (leg.locked || to_underlying(leg.shape) == index) return;
		leg.shape = static_cast<Shape>(index);
		this->history.Edit(std::move(d));
		this->GetScrollbar(WID_RD_SCROLLBAR)->SetPosition(0);
		this->Refresh();
	}

	/** Keep the edit local until the user requests a save or a construction quote. */
	void OnClick(Point pt, WidgetID w, int count) override
	{
		this->error = STR_NULL;
		if (w == WID_RD_SHAPE) {
			DropDownList shapes;
			for (int i = 0; i <= to_underlying(Shape::Slip); ++i) shapes.push_back(MakeDropDownListStringItem(STR_ALIGNMENT_LINE + i, i));
			ShowDropDownList(this, std::move(shapes), to_underlying(this->history.layout.legs[this->leg].shape), w);
			return;
		}
		const bool adjusting = w == WID_RD_LEFT || w == WID_RD_RADIUS || w == WID_RD_LENGTH || w == WID_RD_WIDTH || w == WID_RD_GAP || w == WID_RD_RISE || w == WID_RD_ROTATE;
		if (this->tool != INVALID_WIDGET && !(this->tool == WID_RD_PLACE && adjusting)) ResetObjectToPlace();
		if (w == WID_RD_CANVAS) {
			this->ClickChart(pt, count);
			return;
		}
		/* Edit a copy so that a multi-track change creates one undo step. */
		auto d = this->history.layout;
		auto &s = d.legs[this->leg];
		auto cycle = [](int value, int low, int high) { return IsCtrlPressed() ? (value == low ? high : value - 1) : (value == high ? low : value + 1); };
		const auto k = this->leg;
		const auto track = this->Track();
		switch (w) {
				/* The investment manager applies its own checks and pricing to a new draft. */
			case WID_RD_STAGE: {
				uint32_t next = _next_investment;
				if (Command<Commands::ManageInvestment>::Post(STR_RD_ERROR, d.anchor, 0, 0, to_underlying(Action::DesignQuote), 0, d.Encode()) && _investments.contains(next)) {
					this->Close();
					ShowInvestmentWindow(next);
				}
				return;
			}
			case WID_RD_STOCK: {
				static constexpr Shape shapes[] = {Shape::Arc90, Shape::Left, Shape::Right, Shape::S, Shape::Symmetric, Shape::ThreeWay, Shape::Slip};
				auto shape = shapes[this->preset];
				this->preset = (this->preset + 1) % std::size(shapes);
				RailLayout pattern;
				pattern.tracks = shape == Shape::Arc90 ? 2 : 1;
				pattern.legs = {{Shape::Line, 6}, {shape, 24, 4}, {Shape::Line, 6}};
				this->Open(std::move(pattern));
				this->StartTool(WID_RD_PLACE);
				return;
			}
			case WID_RD_NEW:
				this->Open({});
				this->StartTool(WID_RD_PLACE);
				return;
			case WID_RD_NEXT:
				this->Next();
				return;
			case WID_RD_SAVE:
				this->Post(Action::DesignSave);
				return;
			case WID_RD_BUILD:
				this->Post(Action::DesignBuild);
				return;
			case WID_RD_DELETE:
				this->Post(Action::DesignDelete);
				return;
			case WID_RD_PLACE:
			case WID_RD_PICK:
				this->StartTool(w);
				return;
			case WID_RD_UNDO:
			case WID_RD_REDO:
				this->history.Step(w == WID_RD_REDO);
				this->Refresh();
				return;
			case WID_RD_LANE:
				this->lane = cycle(this->lane, 0, d.tracks);
				break;
			case WID_RD_WIDTH:
				d.tracks = cycle(d.tracks, 1, 8);
				break;
			case WID_RD_GAP:
				d.spacing = cycle(d.spacing, 1, 9);
				break;
			case WID_RD_RISE:
				this->automatic_height = false;
				d.z += IsCtrlPressed() ? -Z16_LEVEL : Z16_LEVEL;
				break;
			case WID_RD_ZOOMX:
				this->zoom_x = cycle(this->zoom_x, 1, 4);
				break;
			case WID_RD_ZOOMY:
				this->zoom_y = cycle(this->zoom_y, 1, 5);
				break;
			case WID_RD_LENGTH:
				s.length = cycle(s.length, 1, 512);
				break;
			case WID_RD_RADIUS:
				s.radius = cycle(s.radius, 2, 32);
				break;
			case WID_RD_LEFT:
				s.left = !s.left;
				break;
			case WID_RD_LOCK:
				s.locked = !s.locked;
				break;
			case WID_RD_ADD:
				if (d.legs.size() < RailLayout::MAX_LEGS) {
					RailLeg next;
					next.heights = d.legs.back().heights;
					d.legs.push_back(next);
					this->leg = d.legs.size() - 1;
				}
				break;
			case WID_RD_SPLIT:
				if (!d.Split(k)) this->error = STR_RD_INVALID;
				break;
			case WID_RD_MERGE:
				if (!d.Merge(k)) this->error = STR_RD_INVALID;
				break;
			case WID_RD_RAISE:
			case WID_RD_LOWER:
				d.SetHeight(k, this->lane, s.heights[track] + (w == WID_RD_RAISE ? 1 : -1) * (IsCtrlPressed() ? 1 : 16));
				break;
			case WID_RD_FLAT:
				d.SetHeight(k, this->lane, k ? d.legs[k - 1].heights[track] : 0);
				break;
			case WID_RD_SMOOTH:
				if (!d.Smooth(k, this->lane)) this->error = STR_RD_INVALID;
				break;
			case WID_RD_FIT:
				for (const auto &a : this->Profile())
					if (a.leg == k) d.SetHeight(k, this->lane, a.ground - d.z);
				break;
			case WID_RD_EASE:
				d.Modernise();
				break;
			case WID_RD_SLOT:
				this->slot = cycle(this->slot, 1, RailLayout::SLOTS);
				break;
				/* A library update leaves installed versions unchanged until the user confirms each upgrade. */
			case WID_RD_STORE:
				if (!this->library.Store(this->file, this->slot, d))
					this->error = STR_RD_LIBERR;
				else if (!this->Built()) {
					d.slot = this->slot;
					d.version = this->library.slots.at(this->slot).version;
				}
				break;
			case WID_RD_LOAD:
				if (this->library.slots.contains(this->slot)) {
					this->Open(this->library.slots.at(this->slot));
					this->StartTool(WID_RD_PLACE);
					return;
				}
				break;
			case WID_RD_ROTATE:
				d.heading = (d.heading + 2) % 8;
				break;
			case WID_RD_MX:
			case WID_RD_MY:
				d.Reflect(w == WID_RD_MX);
				break;
			case WID_RD_TRAFFIC:
				d.traffic = !d.traffic;
				break;
				/* Preview the selected revision with the current placement and orientation. */
			case WID_RD_REFRESH:
				if (!this->library.Refresh(d)) this->error = STR_RD_LIBERR;
				break;
			case WID_RD_DETACH:
				d.Detach();
				break;
			case WID_RD_STATUS:
				if (d.anchor != INVALID_TILE) ScrollMainWindowToTile(this->plan.conflict == INVALID_TILE ? d.anchor : this->plan.conflict, true);
				break;
		}
		this->history.Edit(std::move(d));
		this->Refresh();
		if (w == WID_RD_DETACH && this->selected && !this->history.layout.slot) this->Post(Action::DesignSave);
	}

	struct Plot {
		int x, y, scale, low, high, maxdist;
		int X(const Rect &r, int distance) const { return r.left + LabelWidth() + static_cast<int>(static_cast<int64_t>(r.Width() - LabelWidth() - 12) * distance / this->maxdist); }
		int Y(const Rect &r, int z) const { return r.top + PlanHeight(r) + ProfileHeight() - 6 - std::clamp((z - this->low) * (ProfileHeight() - 14) / (this->high - this->low), 0, ProfileHeight() - 14); }
		Point XY(int a, int b) const { return {this->x + a * this->scale / static_cast<int>(TILE_SIZE), this->y + b * this->scale / static_cast<int>(TILE_SIZE)}; }
		Point XY(TileIndex t) const { return this->XY(TileX(t) * TILE_SIZE + 8, TileY(t) * TILE_SIZE + 8); }
	};

	Plot Bounds(const Rect &r) const
	{
		const auto &d = this->history.layout;
		int left = INT_MAX, top = INT_MAX, right = 0, bottom = 0;
		int low = d.z, high = d.z;
		int maxdist = 1;
		for (const auto &profile : this->plan.lanes) {
			for (const auto &a : profile) {
				left = std::min(left, static_cast<int>(TileX(a.tile)));
				top = std::min(top, static_cast<int>(TileY(a.tile)));
				right = std::max(right, static_cast<int>(TileX(a.tile)));
				bottom = std::max(bottom, static_cast<int>(TileY(a.tile)));
				low = std::min({low, a.z, a.ground});
				high = std::max({high, a.z, a.ground});
				maxdist = std::max(maxdist, a.distance);
			}
		}
		if (left == INT_MAX) left = top = 0;
		int scale = std::max(1, std::min((r.Width() - 30) / (right - left + 2), (PlanHeight(r) - 20) / (bottom - top + 2)) * static_cast<int>(this->zoom_x) / 2);
		int span = std::max(16, (high - low + 16) * 2 / static_cast<int>(this->zoom_y));
		low = (high + low - span) / 2;
		return {(r.left + r.right - (right + left + 1) * scale) / 2, r.top + (PlanHeight(r) - (bottom + top + 1) * scale) / 2, scale, low, low + span, maxdist};
	}

	int Hit(Point pt) const
	{
		const auto &profile = this->Profile();
		const auto r = this->ChartRect();
		const auto b = this->Bounds(r);
		int best = INT_MAX, index = -1;
		for (uint i = 0; i < profile.size(); ++i) {
			const auto &a = profile[i];
			auto p = b.XY(a.tile);
			int distance = pt.y < r.top + PlanHeight(r) ? std::abs(p.x - pt.x) + std::abs(p.y - pt.y) : std::abs(b.X(r, a.distance) - pt.x);
			if (distance < best) {
				best = distance;
				index = i;
			}
		}
		return index;
	}

	void Hover(int index)
	{
		if (index == this->hover) return;
		this->hover = index;
		this->SetDirty();
		MarkWholeScreenDirty();
	}

	void OnMouseOver(Point pt, WidgetID w) override
	{
		if (w == WID_RD_CANVAS && this->drag == -1) this->Hover(this->Hit(pt));
	}

	void OnRealtimeTick(uint ms) override
	{
		this->elapsed += ms;
		if (this->elapsed >= 400) {
			this->elapsed = 0;
			this->FitToView();
			this->SetWidgetDisabledState(WID_RD_BUILD, !this->plan.valid || !CanBuildProject() || (this->Built() && this->Current()->layout == this->history.layout));
			this->GetWidget<NWidgetCore>(WID_RD_BUILD)->SetToolTip(CanBuildProject() ? STR_NULL : STR_IP_PAUSE);
			this->SetWidgetDirty(WID_RD_BUILD);
		}
		if (this->drag != -1 || this->tool != INVALID_WIDGET || this->Profile().empty()) return;
		auto pt = GetTileBelowCursor();
		if (pt.x < 0 || pt.y < 0) return;
		auto tile = TileVirtXY(pt.x, pt.y);
		int index = -1;
		const auto &profile = this->Profile();
		for (uint i = 0; i < profile.size(); ++i)
			if (profile[i].tile == tile) {
				index = i;
				break;
			}
		this->Hover(index);
	}

	void ClickChart(Point pt, int count)
	{
		int i = this->Hit(pt);
		if (i < 0) return;
		auto sample = this->Profile()[i];
		this->leg = sample.leg;
		this->Refresh();
		if (count > 1) {
			ScrollMainWindowToTile(sample.tile, true);
			return;
		}
		const auto r = this->ChartRect();
		if (pt.y >= r.top + PlanHeight(r) + ProfileHeight() || this->history.layout.legs[this->leg].locked) return;
		SetObjectToPlaceWnd(SPR_CURSOR_MOUSE, PAL_NONE, HT_DRAG, this);
		this->drag = pt.y < r.top + PlanHeight(r) ? 0 : 1;
		this->origin = this->pointer = pt;
		this->Hover(i);
	}

	void OnMouseDrag(Point pt, [[maybe_unused]] WidgetID w) override
	{
		this->pointer = pt;
		this->SetWidgetDirty(WID_RD_CANVAS);
	}

	void OnDragDrop(Point pt, WidgetID w) override
	{
		const int mode = std::exchange(this->drag, -1);
		if (mode < 0 || w != WID_RD_CANVAS) return;
		const auto r = this->ChartRect();
		auto b = this->Bounds(r);
		auto d = this->history.layout;
		auto &leg = d.legs[this->leg];
		if (mode == 1) {
			int dy = (this->origin.y - pt.y) * (b.high - b.low) / (ProfileHeight() - 14);
			d.SetHeight(this->leg, this->lane, leg.heights[this->Track()] + dy);
		} else {
			auto id = this->Track() * d.legs.size() + this->leg;
			if (id >= this->plan.ids.size()) return;
			const auto &piece = *this->plan.geometry.Get(this->plan.ids[id]);
			int dx = pt.x - this->origin.x;
			int dy = pt.y - this->origin.y;
			const auto &a = piece.Active().front(), &end = piece.Active().back();
			int vx = end.X() - a.X(), vy = end.Y() - a.Y();
			int delta = (dx * vx + dy * vy) / std::max(1, std::abs(vx) + std::abs(vy)) / b.scale;
			if (leg.shape >= Shape::Arc45 && leg.shape <= Shape::S)
				leg.radius = std::clamp(leg.radius + delta, 2, 32);
			else
				leg.length = std::clamp(leg.length + delta, 1, 512);
		}
		this->history.Edit(std::move(d));
		this->Refresh();
	}

	void DrawStatus(const Rect &r) const
	{
		const auto &d = this->history.layout;
		const auto &leg = d.legs[this->leg];
		GfxFillRect(r, PC_VERY_DARK_BLUE);
		auto line = [&](int row, const std::string &text, TextColour colour) {
			DrawString(r.left + 3, r.right - 3, r.top + 3 + row * (r.Height() - 4) / 3, text, colour, {AlignmentH::Centre});
		};
		if (this->error != STR_NULL)
			line(0, GetString(this->error), TextColour::Orange);
		else if (d.anchor == INVALID_TILE)
			line(0, GetString(STR_RD_HINT), TextColour::White);
		else if (!this->plan.valid)
			line(0, this->plan.conflict == INVALID_TILE ? GetString(STR_RD_INVALID) : GetString(STR_MC_CONFLICT, TileX(this->plan.conflict), TileY(this->plan.conflict)), TextColour::Orange);
		else
			line(0, GetString(STR_RD_PRICE, this->plan.total, this->plan.cost), TextColour::Yellow);
		auto length = this->Profile().empty() ? 0 : CeilDiv(this->Profile().back().distance, static_cast<int>(TILE_SIZE));
		line(1, GetString(STR_RD_INFO, this->leg + 1, d.legs.size(), length, LevelLabel(d.z + leg.heights[this->Track()])), TextColour::White);
		std::string link = d.slot ? GetString(STR_RD_LINK, d.slot, d.version) : GetString(STR_RD_FREE);
		if (this->library.slots.contains(this->slot)) link += "    •    " + GetString(STR_RD_STORED, this->slot, this->library.slots.at(this->slot).version);
		line(2, link, TextColour::LightBlue);
	}

	/** Use the same physical distances in the six charts and on the map. */
	void DrawWidget(const Rect &bounds, WidgetID w) const override
	{
		if (w == WID_RD_STATUS) {
			this->DrawStatus(bounds);
			return;
		}
		if (w != WID_RD_CANVAS) return;
		GfxFillRect(bounds, PC_VERY_DARK_BLUE);
		const auto r = this->ChartRect();
		const auto &p = this->Profile();
		if (p.empty()) {
			DrawString(r.left, r.right, bounds.top + bounds.Height() / 2, GetString(STR_RD_HINT), TextColour::White, {AlignmentH::Centre});
			return;
		}
		const auto b = this->Bounds(r);
		for (int x = r.left + 10; x < r.right; x += 20) GfxDrawLine(x, r.top, x, r.top + PlanHeight(r) - 1, PC_DARK_BLUE);
		for (int y = r.top + 10; y < r.top + PlanHeight(r); y += 20) GfxDrawLine(r.left, y, r.right, y, PC_DARK_BLUE);
		auto inside = [&](Point a) { return a.x >= r.left + 4 && a.x < r.right - 4 && a.y >= r.top + 4 && a.y < r.top + PlanHeight(r) - 4; };
		auto dot = [](Point a, PixelColour colour) {
			GfxFillRect(a.x - 3, a.y - 3, a.x + 3, a.y + 3, PC_BLACK);
			GfxFillRect(a.x - 2, a.y - 2, a.x + 2, a.y + 2, colour);
		};
		uint i = 0;
		const uint count = this->history.layout.legs.size();
		/* Draw every branch in the plan even when the profile follows the through track. */
		for (auto id : this->plan.ids) {
			const auto &piece = *this->plan.geometry.Get(id);
			const auto ink = colours[i / count];
			for (const auto &path : piece.paths) {
				auto previous = b.XY(path.front().X(), path.front().Y());
				for (const auto &sample : path) {
					auto pt = b.XY(sample.X(), sample.Y());
					if (inside(previous) && inside(pt)) GfxDrawLine(previous.x, previous.y, pt.x, pt.y, ink, i % count == this->leg ? 3 : 2);
					previous = pt;
				}
				if (inside(previous)) dot(previous, this->history.layout.legs[i % count].locked ? PC_RED : PC_WHITE);
			}
			++i;
		}
		DrawString(r.left + 6, r.right, r.top + 4, GetString(STR_RD_PLAN), TextColour::White);
		for (uint track = 0; track < this->plan.lanes.size(); ++track) {
			int y = r.top + ScaleGUITrad(20 + track * 14);
			GfxFillRect(r.left + 7, y + 3, r.left + 19, y + 6, colours[track]);
			DrawString(r.left + 24, r.left + 80, y, fmt::format("{}", track + 1), TextColour::White);
		}
		const auto &last = p.back();
		DrawString(r.right - LabelWidth(), r.right - 4, r.top + 4, fmt::format("({},{})", TileX(p.front().tile), TileY(p.front().tile)), TextColour::LightBlue, {AlignmentH::End});
		DrawString(r.right - LabelWidth(), r.right - 4, r.top + PlanHeight(r) - ScaleGUITrad(18), fmt::format("({},{})", TileX(last.tile), TileY(last.tile)), TextColour::LightBlue, {AlignmentH::End});
		if (this->hover >= 0 && static_cast<size_t>(this->hover) < p.size()) {
			Point a = b.XY(p[this->hover].tile);
			if (inside(a)) dot(a, PC_ORANGE);
		}
		const auto &active = this->hover >= 0 && static_cast<size_t>(this->hover) < p.size() ? p[this->hover] : p.back();
		/* Angles and heights come from the alignment samples used for construction. */
		auto value = [](const ProfileSample &a, int row) -> int {
			switch (row) {
				case 0:
					return a.z;
				case 1:
					return a.speed;
				case 2:
					return a.slope;
				case 3:
					return a.curvature;
				case 4:
					return std::min<int64_t>(INT_MAX, a.cost.base());
				default:
					return a.capacity;
			}
		};
		for (int row = 0; row < CHARTS; ++row) {
			int top = r.top + PlanHeight(r) + (row ? ProfileHeight() + (row - 1) * ChartHeight() : 0);
			int bottom = top + (row ? ChartHeight() : ProfileHeight()) - 2;
			GfxDrawLine(r.left, top, r.right, top, PC_LIGHT_BLUE);
			int limit = 1;
			for (const auto &sample : p) limit = std::max(limit, std::abs(value(sample, row)));
			auto point = [&](const ProfileSample &a) {
				int n = value(a, row);
				int h = bottom - top - 6;
				int y = row == 0 ? b.Y(r, a.z) : row == 2 ? top + 3 + h / 2 - n * h / 2 / limit
														  : bottom - 3 - static_cast<int>(static_cast<int64_t>(n) * h / limit);
				return Point{b.X(r, a.distance), y};
			};
			if (row == 2) GfxDrawLine(r.left + LabelWidth(), top + 3 + (bottom - top - 6) / 2, r.right - 8, top + 3 + (bottom - top - 6) / 2, PC_GREY);
			int step = std::max(1, b.maxdist / (static_cast<int>(TILE_SIZE) * 10));
			for (int d = 0; d <= b.maxdist; d += step * TILE_SIZE) {
				int x = b.X(r, d);
				GfxDrawLine(x, top + 1, x, bottom, PC_DARK_BLUE);
			}
			if (row == 0) {
				/* Keep the same vertical scale for the terrain, crossings and all tracks. */
				for (uint k = 1; k < p.size(); ++k) {
					auto &a = p[k - 1], &c = p[k];
					int x = b.X(r, a.distance), end = b.X(r, c.distance);
					auto colour = IsTileType(c.tile, TileType::Water) ? PC_LIGHT_BLUE : PC_GREEN;
					GfxDrawLine(x, b.Y(r, a.ground), end, b.Y(r, c.ground), colour, 2);
					if (c.obstacle) GfxDrawLine(end, b.Y(r, c.ground) - 3, end, b.Y(r, c.ground) + 3, IsTileType(c.tile, TileType::Station) ? PC_WHITE : PC_ORANGE, 2);
				}
				for (uint track = 0; track < this->plan.lanes.size(); ++track) {
					const auto &points = this->plan.lanes[track];
					for (uint k = 1; k < points.size(); ++k) {
						auto a = point(points[k - 1]), c = point(points[k]);
						GfxDrawLine(a.x, a.y, c.x, c.y, colours[track], 2);
						if (k + 1 == points.size() || points[k].leg != points[k + 1].leg) dot(c, this->history.layout.legs[points[k].leg].locked ? PC_RED : colours[track]);
					}
				}
			} else {
				for (uint k = 1; k < p.size(); ++k) {
					auto a = point(p[k - 1]), c = point(p[k]);
					GfxDrawLine(a.x, a.y, c.x, c.y, colours[row], 2);
				}
			}
			DrawString(r.left + 5, r.left + LabelWidth() - 1, top + 3, GetString(STR_RD_Z + row), TextColour::White);
			std::string label = row == 0 ? LevelLabel(active.z) : fmt::format("{}", value(active, row));
			if (row == 1) label += " km/h";
			if (row == 2) label += " ‰";
			if (row == 3) label += " /1000";
			if (row == 4) label = GetString(STR_JUST_CURRENCY_LONG, active.cost);
			DrawString(r.left + 5, r.left + LabelWidth() - 1, top + 4 + GetCharacterHeight(FontSize::Normal), label, TextColour::Yellow);
			if (row == 0) DrawString(r.left + 5, r.left + LabelWidth() - 1, top + ScaleGUITrad(40), GetString(STR_RD_DIST, active.distance / TILE_SIZE), TextColour::LightBlue);
			if (this->hover >= 0) {
				auto a = point(active);
				GfxDrawLine(a.x, top + 1, a.x, bottom, PC_WHITE);
				dot(a, PC_WHITE);
			}
		}
		if (this->drag >= 0) {
			GfxDrawLine(this->origin.x, this->origin.y, std::clamp(this->pointer.x, r.left, r.right), std::clamp(this->pointer.y, r.top, r.bottom), PC_ORANGE, 2);
		}
	}
};

// clang-format off
static constexpr std::initializer_list<NWidgetPart> _design_widgets = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::DarkGreen),
		NWidget(WWT_CAPTION, Colours::DarkGreen), SetStringTip(STR_RD_TITLE),
		NWidget(WWT_DEFSIZEBOX, Colours::DarkGreen),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::Grey),
		NWidget(NWID_VERTICAL), SetPIP(4, 2, 4), SetPadding(4),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_NEW), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_NEW),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_NEXT), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_NEXT),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_SAVE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_SAVE),
				NWidget(WWT_TEXTBTN, Colours::Yellow, WID_RD_PLACE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_PLACE),
				NWidget(WWT_TEXTBTN, Colours::Yellow, WID_RD_PICK), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_PICK, STR_RD_PICKTIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Red, WID_RD_DELETE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_DELETE),
			EndContainer(),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_WIDTH), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_WIDTH, STR_RD_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_GAP), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_GAP, STR_RD_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_LANE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_LANE, STR_RD_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_RISE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_RISE, STR_RD_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_ZOOMX), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_ZOOMX),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_ZOOMY), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_ZOOMY, STR_RD_DRAG),
			EndContainer(),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_EMPTY, Colours::Invalid, WID_RD_CANVAS), SetMinimalSize(0, 80), SetFill(1, 1), SetResize(1, 1), SetScrollbar(WID_RD_SCROLLBAR),
				NWidget(NWID_VSCROLLBAR, Colours::Grey, WID_RD_SCROLLBAR),
			EndContainer(),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_DROPDOWN, Colours::LightBlue, WID_RD_SHAPE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_SHAPE, STR_RD_SHAPETIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_LEFT), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_LEFT),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_LENGTH), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_LENGTH, STR_RD_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_RADIUS), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_RADIUS, STR_RD_TIP),
				NWidget(WWT_TEXTBTN, Colours::Yellow, WID_RD_LOCK), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_LOCK),
			EndContainer(),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_ADD), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_ADD),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_SPLIT), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_SPLIT),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_MERGE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_MERGE),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_RAISE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_RAISE),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_LOWER), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_LOWER),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_FLAT), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_FLAT),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_FIT), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_FIT),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_SMOOTH), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_SMOOTH),
			EndContainer(),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_STOCK), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_STOCK),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_STAGE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_STAGE, STR_RD_STAGETIP),
			EndContainer(),
			NWidget(WWT_EMPTY, Colours::Invalid, WID_RD_STATUS), SetMinimalSize(0, 50), SetFill(1, 1), SetResize(1, 0),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_SLOT), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_SLOT, STR_RD_TIP),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_STORE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_STORE),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_LOAD), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_LOAD),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_ROTATE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_ROTATE),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_MX), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_MX),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_MY), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_MY),
				NWidget(WWT_TEXTBTN, Colours::Grey, WID_RD_TRAFFIC), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_TRAFFIC, STR_RD_RULE),
			EndContainer(),
			NWidget(NWID_HORIZONTAL),
				NWidget(WWT_PUSHTXTBTN, Colours::LightBlue, WID_RD_REFRESH), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_REFRESH),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_DETACH), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_DETACH),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_EASE), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_EASE),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_UNDO), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_UNDO),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_RD_REDO), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_REDO),
				NWidget(WWT_PUSHTXTBTN, Colours::Green, WID_RD_BUILD), SetMinimalSize(0, 18), SetFill(1, 1), SetResize(1, 0), SetStringTip(STR_RD_BUILD),
				NWidget(WWT_RESIZEBOX, Colours::Grey), SetFill(0, 1),
			EndContainer(),
		EndContainer(),
	EndContainer(),
};
static WindowDesc _design_desc(WindowPosition::Automatic, "rail_design", 550, 610, WindowClass::UndergroundRail, WindowClass::BuildToolbar, WindowDefaultFlag::Construction, _design_widgets);
// clang-format on
} // namespace

void ShowRailDesign(const Investment *source)
{
	auto *w = AllocateWindowDescFront<RailDesignWindow, true>(_design_desc, 3);
	if (source != nullptr) {
		auto d = RailLayout::FromInvestment(*source);
		if (d)
			w->Open(*d);
		else {
			w->error = STR_RD_IMPORT;
			w->SetDirty();
		}
	}
}

void DrawRailDesign(ZoomLevel zoom)
{
	const auto *w = static_cast<const RailDesignWindow *>(FindWindowById(WindowClass::UndergroundRail, 3));
	if (!w) return;
	int u = std::max(1, UnScaleByZoom(ZOOM_BASE, zoom));
	auto screen = [&](int x, int y, int z) {
		auto c = RemapCoords(x, y, z);
		return Point{UnScaleByZoom(c.x, zoom), UnScaleByZoom(c.y, zoom)};
	};
	uint count = w->history.layout.legs.size();
	for (size_t i = 0; i < w->plan.ids.size(); ++i) {
		const auto id = w->plan.ids[i];
		/* The surface and underground views already draw the installed sections. */
		if (w->plan.retained.contains(id)) continue;
		auto &piece = *w->plan.geometry.Get(id);
		auto ink = colours[i / count];
		for (const auto &path : piece.paths) {
			auto point = [&](const AlignmentPoint &a) { return screen(a.X(), a.Y(), std::max(a.Z(), GetTileMaxZ(a.Tile()) * static_cast<int>(TILE_HEIGHT))); };
			auto prev = point(path.front());
			for (size_t j = 1; j < path.size(); ++j) {
				auto a = point(path[j]);
				GfxDrawLine(prev.x, prev.y, a.x, a.y, PC_BLACK, 5 * u);
				GfxDrawLine(prev.x, prev.y, a.x, a.y, ink, (w->leg == i % count ? 4 : 2) * u);
				prev = a;
			}
			GfxFillRect(prev.x - 3 * u, prev.y - 3 * u, prev.x + 3 * u, prev.y + 3 * u, PC_BLACK);
			GfxFillRect(prev.x - 2 * u, prev.y - 2 * u, prev.x + 2 * u, prev.y + 2 * u, PC_WHITE);
		}
	}
	auto &profile = w->Profile();
	if (w->hover >= 0 && static_cast<size_t>(w->hover) < profile.size()) {
		const auto &sample = profile[w->hover];
		auto p = screen(TileX(sample.tile) * TILE_SIZE + 8, TileY(sample.tile) * TILE_SIZE + 8, std::max(sample.ground, sample.z) * TILE_HEIGHT / Z16_LEVEL);
		GfxFillRect(p.x - 4 * u, p.y - 4 * u, p.x + 4 * u, p.y + 4 * u, PC_ORANGE);
	}
	if (w->plan.conflict != INVALID_TILE) {
		auto t = w->plan.conflict;
		auto p = screen(TileX(t) * TILE_SIZE + 8, TileY(t) * TILE_SIZE + 8, GetTileMaxZ(t) * TILE_HEIGHT);
		for (int sign : {-1, 1}) GfxDrawLine(p.x - 6 * u, p.y - 6 * sign * u, p.x + 6 * u, p.y + 6 * sign * u, PC_RED, 3 * u);
	}
}
