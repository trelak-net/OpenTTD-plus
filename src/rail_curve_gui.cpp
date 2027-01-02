/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_curve_gui.cpp Ground, rails and fences for surface alignments. */

#include "stdafx.h"
#include <numbers>
#include <unordered_set>
#include "rail_curve.h"
#include "rail_ramp.h"
#include "tunnelbridge_map.h"
#include "rail_curve_gui.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"
#include "bridge_map.h"
#include "command_func.h"
#include "company_func.h"
#include "core/backup_type.hpp"
#include "elrail_func.h"
#include "gfx_func.h"
#include "landscape.h"
#include "palette_func.h"
#include "rail.h"
#include "rail_cmd.h"
#include "rail_map.h"
#include "settings_type.h"
#include "spritecache.h"
#include "tilehighlight_func.h"
#include "transparency.h"
#include "zoom_func.h"

#include "table/sprites.h"

#include "safeguards.h"

/** Squared distance to the visible centre line in fixed-point map units. */
static int64_t CurveDistanceSquared(const RailCurve &curve, Point cursor)
{
	int64_t best = INT64_MAX;
	for (const auto &point : curve.path) {
		const int64_t dx = point.x - cursor.x * CurvePoint::UNIT;
		const int64_t dy = point.y - cursor.y * CurvePoint::UNIT;
		best = std::min(best, dx * dx + dy * dy);
	}
	return best;
}

/** All branches can use the same track bit near the entrance. Keep the
 * identity of the nearest curve until we find its independent exit. */
static const CurveLocation *NearestCurve(TileIndex tile, Point cursor)
{
	const auto routes = GetRailCurveLocations(tile);
	if (routes.empty()) return nullptr;
	if (routes.size() == 1) return &routes.front();
	return &*std::ranges::min_element(routes, {}, [cursor](const auto &location) { return CurveDistanceSquared(*location.curve, cursor); });
}

Track PickRailCurveTrack(TileIndex tile, Point fraction)
{
	const Point cursor(TileX(tile) * TILE_SIZE + fraction.x, TileY(tile) * TILE_SIZE + fraction.y);
	const auto *route = NearestCurve(tile, cursor);
	return route ? route->step->track : Track::Invalid;
}

/** Resolve a single click before posting the command. Track::Invalid
 * restricts the choice to curves. A straight click keeps its tolerance. */
std::pair<TileIndex, Track> PickRailRemovalTarget(TileIndex tile, Track track, Point cursor)
{
	const auto *route = NearestCurve(tile, cursor);
	if (!route) return {tile, track};
	const auto &curve = *route->curve;
	const auto straight = GetStraightTurnout(tile);
	if (straight && track != Track::Invalid) {
		const int offset = (straight->straight == Track::X ? cursor.y : cursor.x) & TILE_UNIT_MASK;
		const int64_t distance = int64_t{std::abs(offset - int(TILE_SIZE / 2)) - 1} * CurvePoint::UNIT;
		if (distance <= 0 || CurveDistanceSquared(curve, cursor) >= distance * distance) return {straight->fork, straight->straight};
	}
	if (!straight && !IsSharedCurveTile(tile)) return {tile, route->step->track};

	/* Address the branch at its last fork. An earlier fork can still
	 * carry several branches on the same bit. */
	auto target = std::pair{tile, route->step->track};
	size_t longest = 0;
	for (const auto &other : GetRailCurveLocations(tile)) {
		if (other.curve == &curve) continue;
		const auto split = FindCurvedTurnout(curve, *other.curve);
		if (split && split->shared + split->Offset(curve) >= longest) {
			longest = split->shared + split->Offset(curve);
			target = {split->fork, split->branches[0]};
		}
	}
	if (straight) {
		const auto arm = curve.TurnoutAt(tile, straight->straight);
		if (arm && DistanceManhattan(arm->approach, arm->fork) >= longest) return {arm->fork, arm->bend};
	}
	return target;
}

/** The side of the through track where the curved branch leaves the points. */
static DiagDirection TurnoutExit(const RailTurnout &turnout)
{
	return TrackdirToExitdir(TrackEnterdirToTrackdir(turnout.bend, turnout.direction));
}

/** On the shared approach the curve draws the fence on the diverging
 * side and the through track supplies the opposite fence. */
static TileIndexDiffC TurnoutFenceSide(const RailCurve &line, TileIndex tile)
{
	const auto turnout = line.TurnoutAt(tile);
	if (!turnout || GetTurnoutSurfaceTrack(tile) != turnout->straight) return {};
	return TileIndexDiffCByDiagDir(TurnoutExit(*turnout));
}

/** Hide only the side of a conventional track crossed by a surface alignment. */
bool CurveCrossesFence(TileIndex tile, RailFenceOffset edge)
{
	if (_rail_curves.empty()) return false;
	const bool along_x = edge == RailFenceOffset::FlatXNW || edge == RailFenceOffset::FlatXSE;
	if (!along_x && edge != RailFenceOffset::FlatYNE && edge != RailFenceOffset::FlatYSW) {
		/* The four corner sprites span two adjacent sides of the tile. */
		switch (edge) {
			case RailFenceOffset::FlatLeft:
				return CurveCrossesFence(tile, RailFenceOffset::FlatYNE) || CurveCrossesFence(tile, RailFenceOffset::FlatXSE);
			case RailFenceOffset::FlatRight:
				return CurveCrossesFence(tile, RailFenceOffset::FlatYSW) || CurveCrossesFence(tile, RailFenceOffset::FlatXNW);
			case RailFenceOffset::FlatUpper:
				return CurveCrossesFence(tile, RailFenceOffset::FlatYSW) || CurveCrossesFence(tile, RailFenceOffset::FlatXSE);
			case RailFenceOffset::FlatLower:
				return CurveCrossesFence(tile, RailFenceOffset::FlatYNE) || CurveCrossesFence(tile, RailFenceOffset::FlatXNW);
			default:
				return false;
		}
	}
	const bool high = edge == RailFenceOffset::FlatXSE || edge == RailFenceOffset::FlatYSW;
	const int z = GetTilePixelZ(tile);
	const int offset = high ? 1 : -1;
	const int centre = static_cast<int>((along_x ? TileY(tile) : TileX(tile)) * TILE_SIZE + TILE_SIZE / 2);
	/* A bend can leave this tile while its bed is still close to the boundary. */
	for (auto t : {tile, TileAddWrap(tile, along_x ? 0 : offset, along_x ? offset : 0)}) {
		for (const auto &location : GetRailCurveLocations(t)) {
			if (t == tile) {
				const auto branch = TurnoutFenceSide(*location.curve, tile);
				if ((along_x ? branch.y : branch.x) == offset) return true;
			}
			for (const auto &p : location.curve->path) {
				if (p.Tile() != t || p.Z() != z) continue;
				const int across = (along_x ? p.Y() : p.X()) - centre;
				if ((high ? across : -across) >= 2) return true;
			}
		}
	}
	return false;
}

namespace {
constexpr int UNIT = CurvePoint::UNIT;
constexpr int TILE = TILE_SIZE;
constexpr int FENCE_OFFSET = 7; ///< Distance from the track centre to the posts in map units.

/** End of a short track section. Keep subpixel precision until sampling the sprite grid. */
struct Section {
	int x, y, z;
	Point normal;

	Section(const CurvePoint &p)
	{
		this->z = p.z;
		const auto centre = RemapCoords(p.x, p.y, this->z);
		this->x = centre.x / static_cast<int>(ZOOM_BASE);
		this->y = centre.y / static_cast<int>(ZOOM_BASE);
		this->normal = p.Normal();
	}

	Point Pixel() const { return {RoundDivSU(this->x, UNIT), RoundDivSU(this->y, UNIT)}; }

	Point Fence(int side) const
	{
		const int dx = 2 * (this->normal.y - this->normal.x);
		const int dy = this->normal.y + this->normal.x;
		/* The foot of a post in the flat railway sprites is one column
		 * right and two rows above the projected ground point. */
		return {RoundDivSU(this->x + side * FENCE_OFFSET * dx, UNIT) + 1, RoundDivSU(this->y + side * FENCE_OFFSET * dy, UNIT) - 2};
	}
};

/** Fit whole panels of about four samples between the two edge posts.
 * Find the nearest post in the full path, even during a partial redraw. */
const CurvePoint *FencePost(const CurvePath &path, size_t i)
{
	const size_t length = path.size() - 1;
	const uint64_t panels = std::max<size_t>(1, (length + 2) / 4);
	const auto panel = (i * panels + length / 2) / length;
	const auto sample = (panel * length + panels / 2) / panels;
	return sample >= i && sample < std::min(i + 2, length) ? &path[sample] : nullptr;
}

/** Test the bed and fence clearance against the same six conventional tracks. */
bool NearTrack(TrackBits bits, int dx, int dy, int radius)
{
	if (bits.Test(Track::X) && std::abs(dx) <= TILE / 2 && std::abs(dy) <= radius) return true;
	if (bits.Test(Track::Y) && std::abs(dy) <= TILE / 2 && std::abs(dx) <= radius) return true;
	/* On the half-track axes both coordinates are scaled by sqrt(2). */
	const int u = dx + dy, v = dx - dy;
	auto near = [radius](int along, int across) {
		return std::abs(along) <= TILE / 2 && across * across <= 2 * radius * radius;
	};
	if (bits.Test(Track::Left) && near(u, v - TILE / 2)) return true;
	if (bits.Test(Track::Right) && near(u, v + TILE / 2)) return true;
	if (bits.Test(Track::Upper) && near(v, u + TILE / 2)) return true;
	return bits.Test(Track::Lower) && near(v, u - TILE / 2);
}

/** Only the straight part of a turnout has a conventional sprite. */
TrackBits ConventionalTracks(TileIndex tile)
{
	if (!IsPlainRailTile(tile)) return {};
	if (!GetRailCurve(tile)) return GetTrackBits(tile);
	const auto track = GetTurnoutSurfaceTrack(tile);
	return track == Track::Invalid ? TrackBits{} : TrackBits{track};
}

/** Keep the existing sleepers and running rails visible under a diverging curve. */
bool OnConventionalTrack(int sx, int sy, int z)
{
	const int x = (2 * (sy + z) - sx) / (4 * UNIT);
	const int y = (2 * (sy + z) + sx) / (4 * UNIT);
	if (x < 0 || y < 0 || x >= static_cast<int>(Map::SizeX() * TILE_SIZE) || y >= static_cast<int>(Map::SizeY() * TILE_SIZE)) return false;
	const auto tile = TileVirtXY(x, y);
	if (GetTilePixelZ(tile) * UNIT != z) return false;
	return NearTrack(ConventionalTracks(tile), x % TILE - TILE / 2, y % TILE - TILE / 2, 3);
}

/** On a half track the tile edge is diagonal to the running surface.
 * Clip to the actual edge and let the last section fill the far corner. */
struct CurveBounds {
	Point origin;
	DiagDirection exit;
	size_t length;
	bool high_entry;

	explicit CurveBounds(const RailCurve &line)
	{
		this->length = line.path.size() - 1;
		const auto entry = line.steps.front().entry;
		this->high_entry = entry == DiagDirection::NE || entry == DiagDirection::NW;
		const auto &p = line.path.back();
		this->origin = {2 * (p.Y() - p.X()), p.X() + p.Y()};
		const auto &step = line.steps.back();
		this->exit = TrackdirToExitdir(TrackEnterdirToTrackdir(step.track, step.entry));
	}

	bool Contains(int x, int y) const
	{
		const int dx = x - this->origin.x * UNIT;
		const int dy = y - this->origin.y * UNIT;
		switch (this->exit) {
			case DiagDirection::NE:
				return 2 * dy >= dx;
			case DiagDirection::SW:
				return 2 * dy < dx;
			case DiagDirection::NW:
				return 2 * dy >= -dx;
			case DiagDirection::SE:
				return 2 * dy < -dx;
			default:
				NOT_REACHED();
		}
	}
};

/** Index only the visible surface samples. A fence needs clearance on both sides. */
struct FenceClearance {
	std::unordered_map<TileIndex, std::vector<Point>> tracks;

	bool Clear(const CurvePoint &p, int side) const
	{
		const auto n = p.Normal();
		/* Look just beyond the fence. This also excludes the gap between adjacent tracks. */
		const int x = RoundDivSU(p.x + side * 11 * n.x, UNIT);
		const int y = RoundDivSU(p.y + side * 11 * n.y, UNIT);
		constexpr int radius = 9;
		for (int tx = (x - radius) / TILE; tx <= (x + radius) / TILE; ++tx) {
			for (int ty = (y - radius) / TILE; ty <= (y + radius) / TILE; ++ty) {
				if (tx < 0 || ty < 0 || tx >= static_cast<int>(Map::SizeX()) || ty >= static_cast<int>(Map::SizeY())) continue;
				const auto tile = TileXY(tx, ty);
				if (std::abs(GetTilePixelZ(tile) - p.Z()) >= static_cast<int>(TILE_HEIGHT)) continue;
				const int dx = x - (tx * TILE + TILE / 2), dy = y - (ty * TILE + TILE / 2);
				if (NearTrack(ConventionalTracks(tile), dx, dy, radius)) return false;
				if (auto it = this->tracks.find(tile); it != this->tracks.end()) {
					for (const Point &q : it->second) {
						if ((x - q.x) * (x - q.x) + (y - q.y) * (y - q.y) <= radius * radius) return false;
					}
				}
			}
		}
		return true;
	}
};

/** Read the six flat track sprites once in the base set's own palette.
 * Extract the normal zoom level before the active blitter encodes it. */
struct TrackTile final : SpriteEncoder {
	uint8_t pixels[32][64]{};
	int raise = 0;

	bool Is32BppSupported() override { return false; }

	Sprite *Encode(SpriteType, const SpriteLoader::SpriteCollection &sprites, SpriteAllocator &) override
	{
		const auto &s = sprites[ZoomLevel::Normal];
		for (int y = 0; y < s.height; ++y) {
			const int row = y + s.y_offs - this->raise;
			if (row < 0 || row >= 32) continue;
			for (int x = 0; x < s.width; ++x) {
				const int column = x + s.x_offs + 31;
				if (column < 0 || column >= 64) continue;
				const auto &pixel = s.data[y * s.width + x];
				if (pixel.a != 0) this->pixels[row][column] = pixel.m;
			}
		}
		return nullptr;
	}

	uint8_t At(int x, int y) const
	{
		return x >= -31 && x <= 32 && y >= 0 && y < 32 ? this->pixels[y][x + 31] : 0;
	}
};

struct TrackTexture {
	TrackTile tiles[6];

	explicit TrackTexture(SpriteID base)
	{
		/* The normal sprite block starts with Y, X and ends with Right, Left.
		 * Autorail groups sprites by track and slope instead. */
		static constexpr Track order[] = {Track::Y, Track::X, Track::Upper, Track::Lower, Track::Right, Track::Left};
		const bool selection = base == SPR_AUTORAIL_BASE;
		UniquePtrSpriteAllocator allocator;
		for (uint i = 0; i < std::size(this->tiles); ++i) {
			const auto sprite = selection ? GetFlatAutorailSprite(order[i]) : base + i;
			if (selection) this->tiles[i].raise = SELECTION_Z;
			GetRawSprite(sprite, SpriteType::Normal, &allocator, &this->tiles[i]);
		}
	}

	/** A diagonal track continues in the same sprite on the next tile. */
	uint8_t Diagonal(int index, int x, int y, int sign) const
	{
		const auto &tile = this->tiles[index];
		const auto colour = tile.At(x, y);
		if (colour != 0) return colour;
		const int direction = y < 16 ? 1 : -1;
		return tile.At(x + direction * sign * 32, y + direction * 16);
	}

	/** On screen axes alternate between opposite corners of the tile.
	 * The slanted tile boundary cuts across both edges of the track. */
	uint8_t Half(int index, int x, int y) const
	{
		const auto colour = this->tiles[index].At(x, y);
		if (colour != 0) return colour;
		const int dx = x <= 0 ? 32 : -32;
		const int dy = y < 16 ? 16 : -16;
		return this->tiles[index ^ 1].At(x + dx, y + dy);
	}
};

std::map<SpriteID, TrackTexture> textures;

const TrackTexture &GetTexture(RailType type, bool selection)
{
	const auto base = selection ? SPR_AUTORAIL_BASE : GetRailTypeInfo(type)->base_sprites.track_y;
	return textures.try_emplace(base, base).first->second;
}

/** Map the signed distance from the centre line to a row of the nearest
 * matching track sprite. Round across the rails only once. Independent
 * rounding of the two screen axes breaks a diagonal rail into dots. */
struct Surface {
	const TrackTexture &texture;
	RailType type;
	Point origin;
	double nx, ny;
	bool along_y, diagonal, vertical;
	double scale, centre, gauge;

	Surface(RailType type, Point origin, Point a, Point b, bool selection = false) : texture(GetTexture(type, selection)), type(type), origin(origin),
																					 nx((a.x + b.x) / (2.0 * UNIT)), ny((a.y + b.y) / (2.0 * UNIT))
	{
		const double ax = std::abs(this->nx), ay = std::abs(this->ny);
		this->along_y = ax > ay;
		this->diagonal = std::max(ax, ay) > 2 * std::min(ax, ay);
		this->vertical = this->nx * this->ny < 0;

		/* The diagonal sprites use 11 quarter units between rail heads.
		 * In the two edge views the same spacing is six columns or three
		 * rows. Interpolate the gauge and beam height through the turn. */
		const double f = std::min(1.0, 2 * ax * ay);
		const double edge = this->diagonal ? 0 : 1;
		this->gauge = std::lerp(11.0 / 8, 1.5 / std::numbers::sqrt2, f);
		const double width = type == RAILTYPE_MAGLEV ? (this->vertical ? 2.65 : 3.18) : 2.83;
		this->scale = std::lerp(3.625, width, edge) / std::lerp(3.625, width, f);
		this->centre = this->vertical ? 0 : -(this->nx + this->ny) * f / 8;
		if (type == RAILTYPE_MONO) {
			this->centre = -(this->nx + this->ny) * std::lerp(this->along_y ? 0.5 : 0.625, 0.375, f);
		}
	}

	uint8_t Sample(int x, int y, double lateral) const
	{
		/* Sample the ties or joints at the foot of the perpendicular.
		 * This keeps each joint square to the local track direction. */
		const double sx = x - 2 * (this->ny - this->nx) * lateral;
		const double sy = y - (this->nx + this->ny) * lateral;
		const double offset = (lateral - this->centre) * this->scale;
		if (this->diagonal) {
			const int sign = this->along_y ? 1 : -1;
			double d = (this->along_y ? this->nx < 0 : this->ny > 0) ? offset : -offset;
			if (this->type == RAILTYPE_MONO) d += this->along_y ? 0.5 : -0.625;
			const double along = (2 * (sy + 0.75) + sign * (sx - 0.5)) / 4;
			const int row = (static_cast<int>(std::floor(along - sign * d - 0.25)) & 15) + 8;
			const int column = sign * 2 * (row - 16) + (this->along_y ? 2 : -1) + static_cast<int>(std::round(4 * d));
			return this->texture.Diagonal(this->along_y ? 0 : 1, column, row, sign);
		}
		if (this->vertical) {
			const int across = static_cast<int>(std::floor(1 + 2 * std::numbers::sqrt2 * (this->ny > 0 ? offset : -offset)));
			const int along = static_cast<int>(std::round(sy)) + 8;
			const bool right = ((along + (this->origin.x - 16) / 2) & 16) != 0;
			return this->texture.Half(right ? 4 : 5, (right ? 16 : -16) + across, (along & 15) + 8);
		}
		const double bias = this->type == RAILTYPE_MONO ? -1.0 : -0.5;
		const int across = static_cast<int>(std::floor(bias + std::numbers::sqrt2 * (this->nx > 0 ? offset : -offset)));
		const int along = static_cast<int>(std::round(sx)) + 16;
		const bool upper = ((along + 2 * (this->origin.y - 8)) & 32) == 0;
		return this->texture.Half(upper ? 2 : 3, (along & 31) - 16, (upper ? 8 : 24) + across);
	}

	bool Highlight(double d) const
	{
		const double distance = std::abs(d - this->centre);
		if (this->type == RAILTYPE_MAGLEV) return std::abs(distance * this->scale - 2.3) < 0.6;
		if (this->type == RAILTYPE_MONO) return distance < 0.65;
		return std::abs(distance - this->gauge) < 0.5;
	}
};

struct RailPixel {
	Point position;
	PixelColour colour;
};

struct RailHighlight {
	const uint8_t *red = nullptr; ///< Autorail recolour table for the selected curve.
	bool retained = false; ///< Show the straight that stays in place.
	bool embankment = false; ///< Draw the shoulders below the posts.
};

/** Paint at the same 64 by 32 pixel tile resolution as the base railway sprites. */
struct CurvePainter {
	int scale;
	int step;
	bool overview;
	Rect clip;

	CurvePainter(ZoomLevel zoom, const Rect &rect) : scale(UnScaleByZoom(ZOOM_BASE, zoom)), step(std::max(1, ScaleByZoom(1, zoom) / static_cast<int>(ZOOM_BASE))), overview(zoom > ZoomLevel::Detail)
	{
		this->clip = Rect{rect.left * this->step / this->scale, rect.top * this->step / this->scale, rect.right * this->step / this->scale, rect.bottom * this->step / this->scale}.Expand(32);
	}

	void Pixel(int x, int y, PixelColour colour) const
	{
		x = x * this->scale / this->step;
		y = y * this->scale / this->step;
		GfxFillRect(x, y, x + this->scale - 1, y + this->scale - 1, colour);
	}

	/** Connect the three wires to the same rows as the straight fence sprite. */
	void Fence(Point a, Point b) const
	{
		const int dx = b.x - a.x, dy = b.y - a.y;
		const int length = std::max(std::abs(dx), std::abs(dy));
		for (int i = 0; i < length; ++i) {
			const int x = a.x + RoundDivSU(dx * i, length);
			const int y = a.y + RoundDivSU(dy * i, length);
			const bool shadow = (x & 1) == 0;
			if (this->step == 1 && shadow) this->Pixel(x, y - 6, PixelColour{0x10});
			this->Pixel(x, y - 5, PixelColour(shadow ? 0x11 : 0x10));
			if (this->step == 1) this->Pixel(x, y - 3, PixelColour(shadow ? 0x13 : 0x12));
			this->Pixel(x, y - 1, PixelColour(shadow ? 0x15 : 0x14));
		}
	}

	void Post(Point foot, CompanyID owner) const
	{
		const auto colour = _company_colours[owner];
		for (int j = 0; j < 6; ++j) this->Pixel(foot.x, foot.y - 5 + j, GetColourGradient(colour, static_cast<Shade>(j + 1)));
	}

	/** Continue a visible panel back to the common post at the original spacing. */
	void ExtendFence(const RailCurve &curve, int side, int i, int step, int distance, Point join) const
	{
		const auto &path = curve.path;
		auto end = Section(step < 0 ? path[std::min<size_t>(i + 2, path.size() - 1)] : path[i]).Fence(side);
		for (; distance > 2; distance -= 2) {
			i -= step;
			const auto *post = FencePost(path, i);
			if (!post) continue;
			const auto foot = Section(*post).Fence(side);
			this->Fence(end, foot);
			this->Post(foot, GetTileOwner(curve.start));
			end = foot;
		}
		this->Fence(end, join);
	}

	/** Project the visible face of the embankment down to the original
	 * terrain. Draw it before the bed, including where the near side changes. */
	void RetainingWall(const CurvePath &path) const
	{
		for (size_t i = 1; i < path.size(); ++i) {
			const auto &p = path[i - 1], &q = path[i];
			const auto n = p.Normal();
			const int side = n.x + n.y > 0 ? 1 : -1;
			const Point a = Section(p).Fence(side), b = Section(q).Fence(side);
			if (!this->clip.Contains(a) && !this->clip.Contains(b)) continue;
			const int dx = b.x - a.x;
			if (dx == 0) continue;
			const int x = RoundDivSU(p.x + side * FENCE_OFFSET * n.x, UNIT);
			const int y = RoundDivSU(p.y + side * FENCE_OFFSET * n.y, UNIT);
			const auto [slope, ground] = GetTilePixelSlope(TileVirtXY(x, y));
			const int height = p.Z() - ground - GetPartialPixelZ(x & TILE_UNIT_MASK, y & TILE_UNIT_MASK, slope);
			for (int col = 0; col < std::abs(dx); ++col) {
				const int sx = a.x - 1 + (dx > 0 ? col : -col);
				const int sy = a.y + 2 + RoundDivSU((b.y - a.y) * col, std::abs(dx));
				for (int row = 0; row < height; ++row) {
					const bool joint = (row % 3 == 2 || ((sx + 4 * (row / 3)) & 7) == 0);
					this->Pixel(sx, sy + row, GREY_SCALE(joint ? 4 : 6));
				}
			}
		}
	}

	/** Sample across the bed between the two perpendiculars at the ends of the chord.
	 * Inverse isometric projection gives the along-track and lateral distances in world units. */
	void Track(const Section &a, const Section &b, RailType type, const CurveBounds &bounds, size_t sample, std::vector<RailPixel> &rails, const uint8_t *remap, RailHighlight mode = {}) const
	{
		const Surface surface{type, bounds.origin, a.normal, b.normal};
		std::optional<Surface> selection;
		if (mode.red != nullptr) selection.emplace(RAILTYPE_RAIL, bounds.origin, a.normal, b.normal, true);
		const size_t remaining = bounds.length - sample;
		const bool high_entry = !mode.retained && sample == 0 && bounds.high_entry;
		const Point p = a.Pixel(), q = b.Pixel();
		const int half_width = mode.embankment ? 21 : 11, half_height = mode.embankment ? 11 : 6;
		const int left = std::min(p.x, q.x) - half_width, top = std::min(p.y, q.y) - half_height;
		for (int y = top - (top & (this->step - 1)); y <= std::max(p.y, q.y) + half_height; y += this->step) {
			for (int x = left - (left & (this->step - 1)); x <= std::max(p.x, q.x) + half_width; x += this->step) {
				/* Sampling phase of the conventional track sprites. In the two
				 * diagonal views the rail centres differ by half a row. */
				const int sx = x * UNIT - UNIT / 2;
				const int sy = y * UNIT + 3 * UNIT / 4;
				const int ax = 2 * (sy - a.y) - (sx - a.x), ay = 2 * (sy - a.y) + (sx - a.x);
				const int bx = 2 * (sy - b.y) - (sx - b.x), by = 2 * (sy - b.y) + (sx - b.x);
				const int u = ax * a.normal.y - ay * a.normal.x;
				const int v = by * b.normal.x - bx * b.normal.y;
				if (u < 0 || (high_entry && u == 0) || (v <= 0 && remaining > 2)) continue;
				if (!mode.retained && remaining <= TILE / 2 && !bounds.Contains(sx, sy + a.z)) continue;
				const int da = ax * a.normal.x + ay * a.normal.y;
				const int db = bx * b.normal.x + by * b.normal.y;
				const int along = std::max(u, 0);
				const double t = static_cast<double>(along) / std::max(1, along + std::max(v, 0));
				const double d = (da + t * (db - da)) / (4 * UNIT * UNIT);
				if (std::abs(d) > 3.65) {
					if (mode.embankment && std::abs(d) <= FENCE_OFFSET) {
						const bool rim = std::abs(d) > FENCE_OFFSET - 0.75;
						this->Pixel(x, y, GREY_SCALE(rim ? 9 : 5 + ((x ^ y) & 1)));
					}
					continue;
				}
				const bool highlight = surface.Highlight(d);
				if (mode.retained) {
					if (highlight) rails.push_back({{x, y}, PC_LIGHT_YELLOW});
					continue;
				}
				/* Project the complete autorail mask, including its shaded edges,
				 * onto the same perpendiculars as the running rails. */
				if (selection) {
					const auto mask = selection->Sample(x, y + a.z / UNIT, d);
					if (mask != 0 && mode.red[mask] != 0) {
						rails.push_back({{x, y}, PixelColour{mode.red[mask]}});
						continue;
					}
					if (this->overview) continue; // The overview already supplies the track bed.
				}
				if (!highlight && OnConventionalTrack(sx, sy, a.z)) continue;
				const auto shade = surface.Sample(x, y + a.z / UNIT, d);
				if (shade == 0) continue;
				const PixelColour colour{remap == nullptr ? shade : remap[shade]};
				if (highlight) {
					rails.push_back({{x, y}, colour});
				} else {
					this->Pixel(x, y, colour);
				}
			}
		}
	}
};

/** Follow the inner fence of a bend that starts immediately past the points.
 * Find the first visible panel in the same two-sample steps as the painter. */
bool DrawExitFence(const RailTurnout &turnout, const FenceClearance &clearance, const CurvePainter &painter, Point join, int distance)
{
	const auto tile = AddTileIndexDiffCWrap(turnout.fork, TileIndexDiffCByDiagDir(turnout.direction));
	const auto *curve = GetRailCurve(tile, turnout.straight);
	if (!curve) return false;
	const auto turn = curve->TurnoutAt(tile);
	if (!turn || turn->approach != tile || turn->direction != turnout.direction || turn->HasStraight()) return false;

	const auto &path = curve->path;
	const bool reverse = tile == curve->end;
	const auto across = TileIndexDiffCByDiagDir(TurnoutExit(turnout));
	const auto normal = (reverse ? path.back() : path.front()).Normal();
	const int side = normal.x * across.x + normal.y * across.y > 0 ? 1 : -1;
	const int last = (static_cast<int>(path.size()) - 2) & ~1;
	const int step = reverse ? -2 : 2;
	for (int i = reverse ? last : 0; i >= 0 && i <= last; i += step) {
		const int along = reverse ? last - i : i;
		if (along > distance + TILE) break;
		if (!clearance.Clear(path[i], side)) continue;
		painter.ExtendFence(*curve, side, i, step, along - distance, join);
		return true;
	}
	return false;
}

/** Join the two inner fences where the gap first fits both shoulders.
 * Walk the paths outwards, including curves stored in reverse order. */
void JoinBranchFences(const RailCurve &line, const RailCurve &other, const CurvedTurnout &split, const FenceClearance &clearance, const CurvePainter &painter)
{
	const auto approach = split.approach;
	const size_t advance = split.Offset(other) * TILE;
	auto sample = [](const RailCurve &curve, TileIndex start, size_t i) -> const CurvePoint & {
		return curve.path[curve.start == start ? i : curve.path.size() - 1 - i];
	};
	constexpr int width = 2 * FENCE_OFFSET * UNIT;
	for (size_t i = 0; i < line.path.size() && i + advance < other.path.size(); ++i) {
		const auto &a = sample(line, approach, i), &b = sample(other, split.lead, i + advance);
		const int dx = b.x - a.x, dy = b.y - a.y;
		if (dx * dx + dy * dy < width * width) continue;
		/* Only adjacent branches have a common fence post. Compare
		 * their offsets from the entrance tangent at this distance. */
		const auto &origin = sample(line, approach, 0);
		const auto normal = origin.Normal();
		auto offset = [&](const CurvePoint &p) {
			return int64_t{p.x - origin.x} * normal.x + int64_t{p.y - origin.y} * normal.y;
		};
		const auto [low, high] = std::minmax({offset(a), offset(b)});
		if (low < 0 && high > 0 && GetTurnoutSurfaceTrack(approach) != Track::Invalid) return;
		for (const auto &route : GetRailCurveLocations(approach)) {
			const auto &middle = *route.curve;
			if (&middle == &line || &middle == &other) continue;
			const auto fork = FindCurvedTurnout(line, middle);
			if (!fork || fork->approach != approach) continue;
			const size_t at = i + fork->Offset(middle) * TILE;
			if (at >= middle.path.size()) continue;
			const auto distance = offset(sample(middle, fork->lead, at));
			if (distance > low && distance < high) return;
		}
		auto facing = [&](const CurvePoint &p) {
			const auto n = p.Normal();
			return dx * n.x + dy * n.y > 0 ? 1 : -1;
		};
		const int left = facing(a), right = -facing(b);
		const auto p = Section(a).Fence(left), q = Section(b).Fence(right);
		const Point join{(p.x + q.x) / 2, (p.y + q.y) / 2};
		auto extend = [&](const RailCurve &curve, int side, TileIndex entry, size_t distance) {
			const auto &path = curve.path;
			const bool reverse = curve.end == entry;
			const int last = (static_cast<int>(path.size()) - 2) & ~1;
			const int start = (static_cast<int>(distance) + 1) & ~1;
			for (int d = start; d <= last && d <= start + 2 * TILE; d += 2) {
				const int at = reverse ? last - d : d;
				if (!clearance.Clear(path[at], side)) continue;
				painter.ExtendFence(curve, side, at, reverse ? -2 : 2, d - start, join);
				return true;
			}
			return false;
		};
		const bool first = extend(line, left, approach, i);
		const bool second = extend(other, right, split.lead, i + advance);
		if (first || second) painter.Post(join, GetTileOwner(approach));
		return;
	}
}

/** Visit each pair at the later entrance. Break ties in endpoint order. */
void DrawCurvedTurnoutFence(const RailCurve &line, TileIndex approach, const FenceClearance &clearance, const CurvePainter &painter)
{
	if (!IsSharedCurveTile(approach)) return;
	for (const auto &other : GetRailCurveLocations(approach)) {
		if (other.curve == &line) continue;
		const auto split = FindCurvedTurnout(line, *other.curve);
		if (!split || split->approach != approach) continue;
		if (split->lead == approach && other.curve->ID() < line.ID()) continue;
		JoinBranchFences(line, *other.curve, *split, clearance, painter);
	}
}

/** Join the two inner fences at the first point where both fit between the tracks. */
void DrawTurnoutFence(const RailCurve &line, bool reverse, const FenceClearance &clearance, const CurvePainter &painter)
{
	const auto turnout = line.TurnoutAt(reverse ? line.end : line.start);
	if (!turnout) return;
	const auto span = turnout->Span();
	if (!span.HasStraight()) return;
	/* Only the last bend on this side meets the straight fence. */
	for (auto tile = turnout->fork; tile != span.fork;) {
		tile = TileAddByDiagDir(tile, turnout->direction);
		if (GetTrackBits(tile).Test(turnout->bend)) return;
	}

	const auto &path = line.path;
	const auto &origin = reverse ? path.back() : path.front();
	const auto forward = TileIndexDiffCByDiagDir(turnout->direction);
	const auto exit = TurnoutExit(*turnout);
	const auto across = TileIndexDiffCByDiagDir(exit);
	const auto normal = origin.Normal();
	const int side = normal.x * across.x + normal.y * across.y > 0 ? -1 : 1;
	const auto owner = GetTileOwner(line.start);

	/* A turnout on the opposite side still carries the straight. Stop at
	 * a branch through this fence or where the native fence resumes. */
	const auto crossing = DiagdirReachesTracks(ReverseDiagDir(exit));
	int stop = (static_cast<int>(DistanceManhattan(turnout->approach, turnout->fork)) + 1) * TILE;
	for (auto tile = AddTileIndexDiffCWrap(turnout->fork, forward); tile != INVALID_TILE; tile = AddTileIndexDiffCWrap(tile, forward)) {
		if (ConventionalTracks(tile) != turnout->straight || GetTrackBits(tile).Any(crossing) || GetTileOwner(tile) != owner ||
				GetTileSlope(tile) != SLOPE_FLAT || GetTilePixelZ(tile) != origin.Z()) break;
		const auto adjacent = GetRailCurveLocations(AddTileIndexDiffCWrap(tile, across));
		if (adjacent.size() != 1 || adjacent.front().curve != &line) break;
		stop += TILE;
	}

	/* Walk the same two-sample spans as the ordinary fence, from the common
	 * approach towards the first visible panel on the inside of the bend. */
	int corner = -1, first = 0;
	const int last = (static_cast<int>(path.size()) - 2) & ~1;
	const int step = reverse ? -2 : 2;
	for (int i = reverse ? last : 0; i >= 0 && i <= last; i += step) {
		const auto &p = path[i];
		const auto n = p.Normal();
		const int dx = p.x - origin.x + side * FENCE_OFFSET * n.x;
		const int dy = p.y - origin.y + side * FENCE_OFFSET * n.y;
		const int offset = dx * across.x + dy * across.y;
		if (offset < FENCE_OFFSET * UNIT) continue;
		if (offset > (TILE + FENCE_OFFSET) * UNIT) return; // A different track blocks the neighbouring row.
		if (corner < 0) {
			corner = RoundDivSU(dx * forward.x + dy * forward.y, UNIT);
			first = i;
		}
		if (!clearance.Clear(p, side)) continue;

		auto straight = [&](int distance) {
			auto point = origin;
			point.x += forward.x * distance * UNIT;
			point.y += forward.y * distance * UNIT;
			return Section(point).Fence(-side);
		};
		const auto join = straight(corner);
		if (corner > stop && !DrawExitFence(*turnout, clearance, painter, join, corner - stop)) return;
		painter.ExtendFence(line, side, i, step, std::abs(i - first), join);
		if (corner <= stop) painter.Fence(straight(stop), join);
		painter.Post(join, owner);
		for (int d = stop; d > corner + 2; d -= 4) painter.Post(straight(d), owner);
		return;
	}
}

/** Break at power boundaries, including a partial conversion in the middle of a bend. */
void QueueCatenary(const RailCurve &line, const Rect &clip)
{
	const auto &path = line.path;
	/* Keep the masts on one side, preferring the far side of the bend. */
	const auto normal = path[path.size() / 2].Normal();
	const int side = normal.x + normal.y > 0 ? -1 : 1;
	auto wired = [](TileIndex tile) {
		if (!HasRailCatenaryDrawn(GetRailType(tile))) return false;
		return !IsBridgeAbove(tile) || IsTransparencySet(TransparencyOption::Bridges) ||
				GetBridgeHeightAbove(tile) > GetTileMaxZ(tile) + 1;
	};
	for (size_t i = 0; i < line.steps.size();) {
		size_t tile = i;
		const auto &step = line.steps[i++];
		if (!wired(step.tile)) continue;
		while (i < line.steps.size() && wired(line.steps[i].tile)) ++i;
		const size_t end = i == line.steps.size() ? path.size() - 1 : line.steps[i].sample;
		if (end <= step.sample) continue;

		size_t prev = step.sample;
		Point a = Section(path[prev]).Pixel();
		if (clip.Contains(a)) AddSurfacePylon(step.tile, path[prev], a, side);
		auto support = std::ranges::upper_bound(line.supports, prev);
		while (prev < end) {
			const size_t next = std::min(*support++, end);
			const Point b = Section(path[next]).Pixel();
			while (tile + 1 < i && line.steps[tile + 1].sample <= next) ++tile;
			if (clip.Contains(b)) AddSurfacePylon(line.steps[tile].tile, path[next], b, side);
			if (std::min(a.x, b.x) <= clip.right && std::max(a.x, b.x) >= clip.left &&
					std::min(a.y, b.y) <= clip.bottom && std::max(a.y, b.y) >= clip.top) {
				AddSurfaceWire(path[prev], path[next], a, b);
			}
			prev = next;
			a = b;
		}
	}
}
} // namespace

/** Rasterise a single straight span on the base sprite grid, at pantograph height. */
void DrawSurfaceWire(Point from, Point to, ZoomLevel zoom)
{
	DrawPixelInfo dpi = *_cur_dpi;
	dpi.left = UnScaleByZoom(dpi.left, zoom);
	dpi.top = UnScaleByZoom(dpi.top, zoom);
	dpi.width = UnScaleByZoom(dpi.width, zoom);
	dpi.height = UnScaleByZoom(dpi.height, zoom);
	dpi.zoom = ZoomLevel::Min;
	AutoRestoreBackup current(_cur_dpi, &dpi);
	const int scale = UnScaleByZoom(ZOOM_BASE, zoom);
	const int step = std::max(1, ScaleByZoom(1, zoom) / static_cast<int>(ZOOM_BASE));
	const int dx = to.x - from.x, dy = to.y - from.y;
	const int length = std::max(std::abs(dx), std::abs(dy));
	if (length == 0) return;
	const bool transparent = IsTransparencySet(TransparencyOption::Catenary);
	/* The OpenGFX wire reaches the mast 14 rows above the rail origin. */
	for (int i = 0; i <= length; ++i) {
		const int x = (from.x + RoundDivSU(dx * i, length)) * scale / step;
		const int y = (from.y - 14 + RoundDivSU(dy * i, length)) * scale / step;
		const Rect pixel{x, y, x + scale - 1, y + scale - 1};
		if (transparent) {
			GfxFillRect(pixel, PALETTE_TO_TRANSPARENT, FillRectMode::Recolour);
		} else {
			GfxFillRect(pixel, GREY_SCALE(6 + 10 * std::min(i, length - i) / length));
		}
	}
}

void ClearRailCurveTextures()
{
	textures.clear();
}

static std::optional<RailCurve> _curve_preview;
static std::map<TileIndex, Track> _preview_approach;
static RailType _preview_railtype = INVALID_RAILTYPE;
static bool _curve_valid;
static std::unordered_set<TileIndex> _curve_targets;
static std::array<int, 8> _checked_runs{};

/** Follow each possible direction up to the edge of the viewport. Each
 * displacement increases monotonically, also for the rounded offsets. */
void UpdateRailCurveTargets(TileIndex start, RailType type, const Viewport &vp, RailCurveShape shape)
{
	if (_curve_targets.empty()) {
		_curve_targets.insert(start);
		MarkTileDirtyByTile(start);
	}
	const auto centre = RemapCoords(TileX(start) * TILE_SIZE + TILE_SIZE / 2, TileY(start) * TILE_SIZE + TILE_SIZE / 2, GetTilePixelZ(start));
	const int x = centre.x - vp.virtual_left;
	const int y = centre.y - vp.virtual_top;
	const Rect bounds{std::min(0, -x), std::min(0, -y), std::max(0, vp.virtual_width - x), std::max(0, vp.virtual_height - y)};
	const auto view = bounds.Expand(TILE_PIXELS * ZOOM_BASE);
	size_t direction = 0;
	auto check = [&](int sx, int sy, bool swap) {
		int &checked = _checked_runs[direction++];
		/* Spread long searches over multiple drag events at distant zoom levels. */
		for (int budget = 256; budget > 0;) {
			const int run = checked + 1;
			const int offset = RailCurveOffset(shape, run);
			const int dx = sx * (swap ? offset : run);
			const int dy = sy * (swap ? run : offset);
			if (!view.Contains(RemapCoords(dx * static_cast<int>(TILE_SIZE), dy * static_cast<int>(TILE_SIZE), 0))) break;
			const auto end = TileAddWrap(start, dx, dy);
			if (end == INVALID_TILE) break;
			checked = run;
			budget -= run;
			if (GetTileSlope(end) != SLOPE_FLAT) continue;
			if (GetTileZ(start) != GetTileZ(end) && (shape != RailCurveShape::Arc90 || run > RailRamp::MAX_SPAN)) continue;
			auto valid = [&](bool side) {
				return Command<Commands::BuildRailCurve>::Do(DoCommandFlag::Auto, end, start, type, side, shape).Succeeded();
			};
			if (valid(false) || (shape != RailCurveShape::S && valid(true))) {
				_curve_targets.insert(end);
				MarkTileDirtyByTile(end);
			}
		}
	};
	for (int sign : {-1, 1}) {
		if (shape == RailCurveShape::Arc180) {
			check(sign, 1, false);
			check(1, sign, true);
		} else {
			for (int other : {-1, 1}) {
				check(sign, other, false);
				if (shape != RailCurveShape::Arc90) check(sign, other, true);
			}
		}
	}
}

bool IsRailCurveHighlighted(TileIndex tile)
{
	return _curve_targets.contains(tile);
}

/** Remove the route and all destination outlines on release or cancellation. */
void ClearRailCurvePreview()
{
	SetRailCurvePreview(nullptr, INVALID_RAILTYPE, false);
	for (auto tile : _curve_targets) MarkTileDirtyByTile(tile);
	_curve_targets.clear();
	_checked_runs.fill(0);
}

/** Either branch may be built first. Show the straight between their
 * entrances if it becomes visible when the new branch is built. */
static void AddPreviewApproach(const RailCurve &curve)
{
	for (const auto &step : curve.steps) {
		const bool end = step.tile == curve.start || step.tile == curve.end;
		for (const auto &other : GetRailCurveLocations(step.tile)) {
			if (!end && step.tile != other.curve->start && step.tile != other.curve->end) continue;
			const auto split = FindCurvedTurnout(curve, *other.curve);
			if (!split || split->approach != step.tile || split->lead == step.tile) continue;
			const auto dir = DiagdirBetweenTiles(split->lead, step.tile);
			for (auto tile = split->lead; tile != step.tile; tile = TileAddByDiagDir(tile, dir)) {
				if (GetTurnoutSurfaceTrack(tile) != Track::Invalid) continue;
				_preview_approach.emplace(tile, AxisToTrack(DiagDirToAxis(dir)));
				MarkTileDirtyByTile(tile);
			}
		}
	}
}

/** Invalidate the old path even if the pointer only moved inside the end tile. */
void SetRailCurvePreview(const RailCurve *curve, RailType type, bool valid)
{
	auto dirty = [](const RailCurve &line) {
		for (const auto &step : line.steps) MarkTileDirtyByTile(step.tile);
	};
	if (_curve_preview) dirty(*_curve_preview);
	for (const auto &part : _preview_approach) MarkTileDirtyByTile(part.first);
	_preview_approach.clear();
	_curve_preview.reset();
	if (curve != nullptr) {
		_curve_preview = *curve;
		dirty(*curve);
		if (valid) AddPreviewApproach(*curve);
	}
	_preview_railtype = type;
	_curve_valid = valid;
}

/** Draw the rail bed over the ground sprites and below the vehicles. */
void DrawRailCurves(const std::set<RailCurveID> &ids, const Viewport &vp)
{
	const bool preview = _curve_preview && GetMainWindow() && GetMainWindow()->viewport.get() == &vp;
	if (ids.empty() && !preview) return;
	auto *viewport_dpi = _cur_dpi;
	DrawPixelInfo dpi = *viewport_dpi;
	const auto zoom = dpi.zoom;
	dpi.left = UnScaleByZoom(dpi.left, zoom);
	dpi.top = UnScaleByZoom(dpi.top, zoom);
	dpi.width = UnScaleByZoom(dpi.width, zoom);
	dpi.height = UnScaleByZoom(dpi.height, zoom);
	dpi.zoom = ZoomLevel::Min;
	AutoRestoreBackup current(_cur_dpi, &dpi);
	const CurvePainter painter(zoom, {dpi.left, dpi.top, dpi.left + dpi.width, dpi.top + dpi.height});
	std::vector<RailPixel> rails, selected;
	auto highlight_straight = [&](TileIndex tile, Track track, RailType type, const CurveBounds &bounds) {
		const int x = TileX(tile) * TILE, y = TileY(tile) * TILE;
		const int dx = track == Track::X ? TILE / 2 : 0, dy = TILE / 2 - dx;
		auto edge = [&](int sign) {
			return Section(CurvePoint{(x + TILE / 2 + sign * dx) * UNIT, (y + TILE / 2 + sign * dy) * UNIT,
				GetTilePixelZ(tile) * UNIT, track == Track::X ? 0 : 256});
		};
		const auto a = edge(-1), b = edge(1);
		if (!painter.clip.Contains(a.Pixel()) && !painter.clip.Contains(b.Pixel())) return;
		painter.Track(a, b, type, bounds, 0, rails, nullptr, {.retained = true});
	};
	struct FenceSpan {
		const CurvePoint &p, &q;
		CompanyID owner;
		const CurvePoint *post;
		bool last;
		int straight_side;
	};
	FenceClearance clearance;
	std::vector<FenceSpan> fences;
	const bool detail = _display_opt.Test(DisplayOption::FullDetail) && zoom <= ZoomLevel::Detail;
	const bool reservations = _game_mode != GameMode::Menu && _settings_client.gui.show_track_reservation;
	auto draw_overview = [zoom](Point from, Point to, PixelColour colour, int width) {
		GfxDrawLine(UnScaleByZoom(from.x * ZOOM_BASE, zoom), UnScaleByZoom(from.y * ZOOM_BASE, zoom),
				UnScaleByZoom(to.x * ZOOM_BASE, zoom), UnScaleByZoom(to.y * ZOOM_BASE, zoom), colour, UnScaleByZoom(width * ZOOM_BASE, zoom));
	};
	for (auto id : ids) {
		const auto &line = _rail_curves.at(id);
		const auto *red = _thd.removal_curves.contains(id) ? GetNonSprite(PALETTE_SEL_TILE_RED, SpriteType::Recolour) + 1 : nullptr;
		const auto &path = line.path;
		QueueCatenary(line, painter.clip);
		const CurveBounds bounds(line);
		const bool embankment = line.IsIncline() && !painter.overview;
		if (embankment) painter.RetainingWall(path);
		/* Mark the retained straight first so the selected curve stays on top. */
		if (red != nullptr && (_thd.place_mode & HT_CURVE) && !painter.overview) {
			for (const auto &part : line.steps) {
				const auto track = GetStraightOnCurve(part.tile);
				if (track == Track::Invalid) continue;
				highlight_straight(part.tile, track, GetRailType(part.tile), bounds);
			}
		}
		size_t step = 0;
		size_t fence_step = SIZE_MAX;
		int straight_side = 0;
		for (size_t i = 0; i + 1 < path.size(); i += 2) {
			const auto &p = path[i];
			const auto &q = path[std::min(i + 2, path.size() - 1)];
			Section a(p), b(q);
			const auto xy = a.Pixel();
			if (!painter.clip.Contains(xy)) continue;
			while (step + 1 < line.steps.size() && line.steps[step + 1].sample <= i) ++step;
			const auto &part = line.steps[step];
			const auto type = GetRailType(part.tile);
			const uint8_t *remap = nullptr;
			if (reservations && GetRailReservationTrackBits(part.tile).Test(part.track)) remap = GetNonSprite(PALETTE_CRASH, SpriteType::Recolour) + 1;
			if (painter.overview) {
				const auto base = GREY_SCALE(type == RAILTYPE_MAGLEV ? 7 : type == RAILTYPE_MONO ? 9
																								 : 3);
				draw_overview(xy, b.Pixel(), remap ? PixelColour{remap[base.p]} : base, 12);
				if (red == nullptr) continue;
				/* Keep a continuous core where the zoom step skips both rails. */
				draw_overview(xy, b.Pixel(), PixelColour{red[PC_GREY.p]}, 8);
			}
			painter.Track(a, b, type, bounds, i, red ? selected : rails, remap, {.red = red, .embankment = embankment});
			if (detail) {
				if (step != fence_step) {
					fence_step = step;
					const auto branch = TurnoutFenceSide(line, part.tile);
					const int dot = a.normal.x * branch.x + a.normal.y * branch.y;
					straight_side = (dot < 0) - (dot > 0);
				}
				clearance.tracks[p.Tile()].push_back({p.X(), p.Y()});
				fences.push_back({p, q, GetTileOwner(line.start), FencePost(path, i), &q == &path.back(), straight_side});
			}
		}
	}
	for (const auto &[p, q, owner, post, last, straight_side] : fences) {
		for (int side : {-1, 1}) {
			if (side == straight_side || !clearance.Clear(p, side)) continue;
			const Point end = Section(q).Fence(side);
			painter.Fence(Section(p).Fence(side), end);
			if (post) painter.Post(Section(*post).Fence(side), owner);
			if (last) painter.Post(end, owner);
		}
	}
	if (detail) {
		for (auto id : ids) {
			const auto &line = _rail_curves.at(id);
			for (bool reverse : {false, true}) {
				DrawTurnoutFence(line, reverse, clearance, painter);
				DrawCurvedTurnoutFence(line, reverse ? line.end : line.start, clearance, painter);
			}
		}
	}
	for (const auto &[p, shade] : rails) painter.Pixel(p.x, p.y, shade);

	/* A selected branch must cover its neighbour on the common approach. */
	for (const auto &[p, shade] : selected) painter.Pixel(p.x, p.y, shade);

	/* A straight branch uses the original sprite at its native zoom. Draw it
	 * after the curve so the whole approach has the same selection style. */
	if (!_thd.removal_straights.empty()) {
		AutoRestoreBackup viewport(_cur_dpi, viewport_dpi);
		for (const auto tile : _thd.removal_straights) {
			const auto *curve = GetRailCurve(tile);
			if (curve == nullptr || !ids.contains(curve->ID())) continue;
			const auto track = GetStraightOnCurve(tile);
			if (track == Track::Invalid) continue;
			const auto origin = RemapCoords(TileX(tile) * TILE_SIZE, TileY(tile) * TILE_SIZE, GetTilePixelZ(tile) + SELECTION_Z);
			DrawSpriteViewport(GetFlatAutorailSprite(track), PALETTE_SEL_TILE_RED, origin.x, origin.y, nullptr);
		}
	}

	/* Highlight the rails, centre beam or guideway edges during the drag. */
	if (!preview) return;
	rails.clear();
	const auto &path = _curve_preview->path;
	const CurveBounds bounds(*_curve_preview);
	for (const auto &[tile, track] : _preview_approach) highlight_straight(tile, track, _preview_railtype, bounds);
	for (size_t i = 0; i + 1 < path.size(); i += 2) {
		Section a(path[i]), b(path[std::min(i + 2, path.size() - 1)]);
		if (painter.clip.Contains(a.Pixel())) painter.Track(a, b, _preview_railtype, bounds, i, rails, nullptr);
	}
	for (const auto &pixel : rails) painter.Pixel(pixel.position.x, pixel.position.y, _curve_valid ? PC_LIGHT_YELLOW : PC_RED);
}

/** Project a flat rail sprite onto the incline. The two edges of adjacent
 * tiles use the same height and the same half-open pixel interval. */
void DrawRailRampTile(const RailRamp &ramp, TileIndex tile, RailType type, bool preview, ZoomLevel zoom)
{
	DrawPixelInfo dpi = *_cur_dpi;
	dpi.left = UnScaleByZoom(dpi.left, zoom);
	dpi.top = UnScaleByZoom(dpi.top, zoom);
	dpi.width = UnScaleByZoom(dpi.width, zoom);
	dpi.height = UnScaleByZoom(dpi.height, zoom);
	dpi.zoom = ZoomLevel::Min;
	AutoRestoreBackup current(_cur_dpi, &dpi);
	const CurvePainter painter(zoom, {dpi.left, dpi.top, dpi.left + dpi.width, dpi.top + dpi.height});
	const int offset = ramp.Offset(tile) * TILE;
	const int z = ramp.PixelZ(offset);
	const double grade = static_cast<double>(ramp.rise) * TILE_HEIGHT / ramp.length;
	const double phase = ramp.start * static_cast<int>(TILE_HEIGHT) + grade * ramp.Offset(tile) - z;
	const int x0 = TileX(tile) * TILE, y0 = TileY(tile) * TILE;
	const Point top{2 * (y0 - x0), x0 + y0 - z};
	const int sign = ramp.axis == Axis::X ? -1 : 1;
	const bool head = tile == ramp.north || tile == ramp.south;
	const bool deck = !head && ramp.ClearanceLevel(tile) > GetTileMaxZ(tile);
	const bool transparent = !preview && !head && IsTransparencySet(TransparencyOption::Bridges);
	/* A built head already has its bridge foundation below the retaining wall. */
	const auto [slope, ground] = head && !preview ? GetFoundationPixelSlope(tile) : GetTilePixelSlope(tile);

	const Point normal = sign < 0 ? Point{0, UNIT} : Point{-UNIT, 0};
	const Surface surface(type, {}, normal, normal);
	const bool steel = type == RAILTYPE_RAIL || type == RAILTYPE_ELECTRIC;
	/* Only the entry head may be reserved while the train is on the incline. */
	const bool reserved = !preview && _settings_client.gui.show_track_reservation && (HasTunnelBridgeReservation(ramp.north) || HasTunnelBridgeReservation(ramp.south));
	const auto *remap = reserved ? GetNonSprite(PALETTE_CRASH, SpriteType::Recolour) + 1 : nullptr;
	auto paint = [&](int x, int y, PixelColour colour) {
		if (!transparent || ((x + y) & 1) == 0) painter.Pixel(top.x + x, top.y + y, colour);
	};

	/* Project each steel rail separately. Compressing the whole sprite can
	 * skip its one-pixel highlight. Sample the profile at screen resolution
	 * in a narrow strip around the rail, including its shaded edges. */
	auto paint_rail = [&](int x, int y, int row, double rail) {
		const int scale = painter.scale;
		for (int i = 0; i < scale; ++i) {
			const double column = sign * (x + (i + 0.5) / scale - 1);
			const double distance = offset + column / 2 + TILE / 2 - sign * rail;
			const double rise = grade * std::clamp(distance, 0.0, static_cast<double>(ramp.length * TILE)) / TILE;
			const double centre = column / 2 + TILE - 0.75 - (ramp.start * TILE_HEIGHT + rise - z);
			for (int j = 0; j < scale; ++j) {
				const double d = sign * (centre - y - (j + 0.5) / scale + 0.5) / 2;
				const auto shade = surface.Sample(x, row, d);
				if (shade == 0) continue;
				const int px = (top.x + x) * scale + i, py = (top.y + y) * scale + j;
				GfxFillRect(px, py, px, py, PixelColour{remap ? remap[shade] : shade});
			}
		}
	};

	/* Invert the isometric projection at pixel centres. Each column ends
	 * on the near face of the retaining wall or the underside of the deck. */
	for (int x = -31; x <= 32; ++x) {
		int bottom = -1;
		const double dx = sign * (x - 0.5);
		for (int y = 0; y < 33 - grade; ++y) {
			const double along = (2 * (y + phase) + 1.5 + dx) * 8 / (32 - grade);
			const double across = along - dx / 2;
			if (along < 0 || along >= TILE || across < 3 || across >= 13) continue;
			bottom = y;
			const int row = y + static_cast<int>(std::round(phase + along * grade / TILE));
			const double lateral = -sign * (across - 8);
			const bool rim = std::abs(lateral) >= 4.25;
			if (preview && rim) {
				paint(x, y, PC_LIGHT_YELLOW);
			} else if (steel && painter.step == 1 && !transparent && std::abs(std::abs(lateral) - surface.gauge) <= 0.75) {
				paint_rail(x, y, row, std::copysign(surface.gauge, lateral));
			} else if (std::abs(lateral) <= 3.65) {
				const auto shade = surface.Sample(x, row, lateral);
				if (shade != 0) paint(x, y, PixelColour{remap ? remap[shade] : shade});
			} else {
				paint(x, y, GREY_SCALE(rim ? 9 : 5 + ((x ^ y) & 1)));
			}
		}
		/* Extrude the near side only. A column that ends at a tile joint
		 * continues on the next tile, regardless of sprite sorting order. */
		constexpr int b = 13;
		const double u = b + dx / 2;
		if (bottom < 0 || u < 0 || u >= TILE) continue;
		const int a = static_cast<int>(u);
		const int land = ground + GetPartialPixelZ(sign < 0 ? a : b, sign < 0 ? b : a, slope);
		const int height = std::max(0, z + static_cast<int>(std::round(phase + u * grade / TILE)) - land);
		for (int row = 1; row <= height; ++row) {
			if (deck && row > 3 && (a < 1 || a > 3)) break;
			const bool joint = ((row + 1) % 3 == 0 || ((x + 4 * (row / 3)) & 7) == 0);
			int shade = joint ? 4 : 6;
			if (deck) {
				static constexpr int fascia[] = {5, 2, 2, 4};
				shade = row <= 4 ? fascia[row - 1] : 11 - 2 * a;
			}
			paint(x, bottom + row, GREY_SCALE(shade));
		}
	}
}
