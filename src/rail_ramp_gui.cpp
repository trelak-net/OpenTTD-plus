/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_ramp_gui.cpp Rail ramp guides, preview and overhead wires. */

#include "stdafx.h"
#include <unordered_set>
#include "rail_ramp.h"
#include "bridge_map.h"
#include "rail_curve.h"
#include "rail_curve_gui.h"
#include "command_func.h"
#include "elrail_func.h"
#include "gfx_func.h"
#include "landscape.h"
#include "palette_func.h"
#include "rail_cmd.h"
#include "transparency.h"
#include "tunnelbridge.h"
#include "tunnelbridge_map.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include "safeguards.h"

static std::optional<RailRamp> _ramp_preview;
static RailType _ramp_type = INVALID_RAILTYPE;
static std::unordered_set<TileIndex> _ramp_targets;

/** Match the two rail heights used to draw the span or its approach. */
static RailSignalTarget SignalDeck(TileIndex tile, TileIndex head)
{
	const auto dir = GetTunnelBridgeDirection(head);
	const auto axis = DiagDirToAxis(dir);
	if (IsRailRampHead(head)) {
		const RailRamp ramp(head, GetOtherBridgeEnd(head));
		const int offset = ramp.Offset(tile) * TILE_SIZE;
		return {tile, axis, ramp.PixelZ(offset, ZOOM_BASE), ramp.PixelZ(offset + TILE_SIZE, ZOOM_BASE), true};
	}
	const int z = GetBridgePixelHeight(head) * ZOOM_BASE;
	if (tile == head && std::get<0>(GetFoundationPixelSlope(head)) == SLOPE_FLAT) {
		const int low = z - TILE_HEIGHT * ZOOM_BASE;
		return dir == AxisToDiagDir(axis) ? RailSignalTarget{tile, axis, low, z, true} : RailSignalTarget{tile, axis, z, low, true};
	}
	return {tile, axis, z, z, true};
}

/** Follow the viewing ray from the ground towards the camera. Each step
 * in both map axes corresponds to two pixels of height. Compare distances
 * to the rail centres so either track can win at a low crossing. */
std::optional<RailSignalTarget> PickRailSignalTarget(Point ground)
{
	const int max_x = Map::SizeX() * TILE_SIZE, max_y = Map::SizeY() * TILE_SIZE;
	if (ground.x < 0 || ground.y < 0 || ground.x >= max_x || ground.y >= max_y) return std::nullopt;
	const auto base = TileVirtXY(ground.x, ground.y);
	if (!IsValidTile(base)) return std::nullopt;
	std::optional<RailSignalTarget> result;
	constexpr int half = TILE_SIZE / 2, scale = ZOOM_BASE;
	Axis ground_axis = Axis::Invalid;
	int best = RailSignalTarget::HALF_WIDTH;
	if (IsPlainRailTile(base) && !GetRailCurve(base)) {
		const auto bits = GetTrackBits(base);
		if (bits == Track::X || bits == Track::Y) {
			ground_axis = bits == Track::X ? Axis::X : Axis::Y;
			const int across = (ground_axis == Axis::X ? ground.y : ground.x) & TILE_UNIT_MASK;
			best = std::min(best, std::abs(across - half));
			if (IsBridgeAbove(base)) {
				const auto [slope, z] = GetFoundationPixelSlope(base);
				const int start = z + GetSlopePixelZInCorner(slope, Corner::N);
				const int end = z + GetSlopePixelZInCorner(slope, Corner::S);
				result = RailSignalTarget{base, ground_axis, start * scale, end * scale, false};
			}
		}
	}

	const int z = GetSlopePixelZ(ground.x, ground.y);
	const int limit = (static_cast<int>(MAX_TILE_HEIGHT * TILE_HEIGHT) - z) / 2;
	for (int i = 0; i <= limit;) {
		const int x = ground.x + i, y = ground.y + i;
		if (x >= max_x || y >= max_y) break;
		const auto tile = TileVirtXY(x, y);
		const int next = i + TILE_SIZE - std::max(x & TILE_UNIT_MASK, y & TILE_UNIT_MASK);
		auto test = [&](TileIndex head) {
			if (GetTunnelBridgeTransportType(head) != TransportType::Rail) return;
			const auto deck = SignalDeck(tile, head);
			for (int d = i; d < next; ++d) {
				const int along = ((deck.axis == Axis::X ? ground.x : ground.y) + d) & TILE_UNIT_MASK;
				const int across = ((deck.axis == Axis::X ? ground.y : ground.x) + d) & TILE_UNIT_MASK;
				const int height = deck.start_z + (deck.end_z - deck.start_z) * along / static_cast<int>(TILE_SIZE);
				if (std::abs(height - (z + 2 * d) * scale) > scale) continue;
				const int distance = std::abs(across - half);
				if (distance > best) continue;
				/* If two parallel tracks project onto the same line, the near
				 * half of the track selects the ground. */
				if (distance == best && deck.axis == ground_axis && across > half) continue;
				result = deck;
				best = distance;
			}
		};
		if (IsBridgeTile(tile)) test(tile);
		if (IsBridgeAbove(tile) && !IsInvisibilitySet(TransparencyOption::Bridges)) test(GetNorthernBridgeEnd(tile));
		i = next;
	}
	return result;
}

void RailSignalTarget::MarkDirty() const
{
	const auto p = RemapCoords(TileX(this->tile) * TILE_SIZE, TileY(this->tile) * TILE_SIZE, 0);
	constexpr int margin = (TILE_PIXELS + 3) * ZOOM_BASE;
	MarkAllViewportsDirty(p.x - margin, p.y - std::max(this->start_z, this->end_z) - 3 * ZOOM_BASE,
			p.x + margin, p.y - std::min(this->start_z, this->end_z) + margin);
}

/** Outline one track after the bridge sprites so the lower selection
 * stays visible through the deck. */
void RailSignalTarget::Draw(ZoomLevel zoom, bool remove) const
{
	auto corner = [&](int along, int across, int z) {
		const int x = TileX(this->tile) * TILE_SIZE + (this->axis == Axis::X ? along : across);
		const int y = TileY(this->tile) * TILE_SIZE + (this->axis == Axis::X ? across : along);
		const auto p = RemapCoords(x, y, 0);
		return Point{UnScaleByZoom(p.x, zoom), UnScaleByZoom(p.y - z, zoom)};
	};
	constexpr int far_edge = TILE_SIZE / 2 - HALF_WIDTH, near_edge = TILE_SIZE / 2 + HALF_WIDTH;
	const Point corners[] = {corner(0, far_edge, this->start_z), corner(TILE_SIZE, far_edge, this->end_z),
		corner(TILE_SIZE, near_edge, this->end_z), corner(0, near_edge, this->start_z)};
	auto outline = [&](PixelColour colour, int width) {
		for (size_t i = 0; i < std::size(corners); ++i) {
			const auto &a = corners[i], &b = corners[(i + 1) % std::size(corners)];
			GfxDrawLine(a.x, a.y, b.x, b.y, colour, width);
		}
	};
	const int width = UnScaleByZoom(ZOOM_BASE, zoom);
	outline(PC_BLACK, width + 2);
	outline(remove ? PC_RED : this->elevated ? PC_YELLOW
											 : PC_WHITE,
			width);
}

/** The cursor normally selects the ground. Follow the projection up
 * towards the camera to find an elevated deck over a different tile. */
TileIndex PickRailRamp(TileIndex tile, Point fraction)
{
	if (!IsValidTile(tile)) return INVALID_TILE;
	const int x = TileX(tile) * TILE_SIZE + fraction.x;
	const int y = TileY(tile) * TILE_SIZE + fraction.y;
	const int ground = GetSlopePixelZ(x, y);
	const int limit = (static_cast<int>(MAX_TILE_HEIGHT * TILE_HEIGHT) - ground) / 2;
	TileIndex result = INVALID_TILE;
	for (int i = 0; i <= limit; ++i) {
		const int px = x + i, py = y + i;
		if (px >= static_cast<int>(Map::SizeX() * TILE_SIZE) || py >= static_cast<int>(Map::SizeY() * TILE_SIZE)) break;
		const auto t = TileVirtXY(px, py);
		const auto head = GetRailRampHead(t);
		if (head == INVALID_TILE) continue;
		const RailRamp r(head, GetOtherBridgeEnd(head));
		const int across = (r.axis == Axis::X ? py : px) & TILE_UNIT_MASK;
		if (std::abs(across - 8) <= 5 && std::abs(r.VehicleZ(px, py) - ground - 2 * i) <= 1) result = t;
	}
	return result;
}

/** Check all possible end tiles once when the drag starts. */
void UpdateRailRampTargets(TileIndex start, RailType type)
{
	ClearRailRampPreview();
	_ramp_targets.insert(start);
	MarkTileDirtyByTile(start);
	for (auto dir : {DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW}) {
		const auto delta = TileIndexDiffCByDiagDir(dir);
		for (int span = 2; span <= RailRamp::MAX_SPAN; ++span) {
			const auto end = TileAddWrap(start, delta.x * (span + 1), delta.y * (span + 1));
			if (end == INVALID_TILE || !IsValidTile(end)) break;
			if (Command<Commands::BuildRailRamp>::Do(DoCommandFlag::Auto, end, start, type).Succeeded()) {
				_ramp_targets.insert(end);
				MarkTileDirtyByTile(end);
			}
		}
	}
}

bool IsRailRampHighlighted(TileIndex tile)
{
	return _ramp_targets.contains(tile);
}

static void InvalidateRampPreview()
{
	if (!_ramp_preview) return;
	const auto &r = *_ramp_preview;
	MarkBridgeDirty(r.north, r.south, AxisToDiagDir(r.axis), r.start + std::max(0, r.rise));
	_ramp_preview.reset();
}

bool SetRailRampPreview(TileIndex start, TileIndex end, RailType type)
{
	if (_ramp_preview && _ramp_type == type && _ramp_preview->north == std::min(start, end) && _ramp_preview->south == std::max(start, end)) return true;
	InvalidateRampPreview();
	const bool valid = end != INVALID_TILE && start != end && Command<Commands::BuildRailRamp>::Do(DoCommandFlag::Auto, end, start, type).Succeeded();
	if (!valid) return false;
	_ramp_type = type;
	const auto &r = _ramp_preview.emplace(start, end);
	MarkBridgeDirty(r.north, r.south, AxisToDiagDir(r.axis), r.start + std::max(0, r.rise));
	return true;
}

void ClearRailRampPreview()
{
	InvalidateRampPreview();
	if (_ramp_targets.empty()) return;
	for (auto tile : _ramp_targets) MarkTileDirtyByTile(tile);
	_ramp_targets.clear();
}

void QueueRailRampPreview(const Viewport &vp)
{
	if (!_ramp_preview || !GetMainWindow() || GetMainWindow()->viewport.get() != &vp) return;
	const auto &r = *_ramp_preview;
	for (auto tile = r.north;; tile += TileOffsByAxis(r.axis)) {
		AddRailRampTile(r, tile, _ramp_type, true);
		if (tile == r.south) break;
	}
}

/** Terminate each straight span on a support at the local rail height. */
void QueueRailRampWire(const RailRamp &ramp, TileIndex tile, RailType type)
{
	if (!HasRailCatenaryDrawn(type) || IsTransparencySet(TransparencyOption::Bridges)) return;
	const bool x = ramp.axis == Axis::X;
	auto contact = [&](int along) {
		const int px = TileX(tile) * TILE_SIZE + (x ? along : 8);
		const int py = TileY(tile) * TILE_SIZE + (x ? 8 : along);
		return CurvePoint{px * CurvePoint::UNIT, py * CurvePoint::UNIT, ramp.VehicleZ(px, py), x ? 0 : 256};
	};
	auto pixel = [](const CurvePoint &p) { return Point{2 * (p.Y() - p.X()), p.X() + p.Y() - p.Z()}; };
	const auto a = contact(0), b = contact(TILE_SIZE);
	if (tile != ramp.north) AddSurfacePylon(ramp.north, a, pixel(a), x ? -1 : 1);
	AddSurfaceWire(a, b, pixel(a), pixel(b));
}
