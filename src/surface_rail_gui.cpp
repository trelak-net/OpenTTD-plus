/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file surface_rail_gui.cpp Ground, rails and fences for surface alignments. */

#include "stdafx.h"
#include "surface_rail.h"
#include "surface_rail_gui.h"
#include "alignment.h"
#include "bridge_map.h"
#include "company_func.h"
#include "core/backup_type.hpp"
#include "elrail_func.h"
#include "gfx_func.h"
#include "landscape.h"
#include "palette_func.h"
#include "rail.h"
#include "rail_map.h"
#include "settings_type.h"
#include "spritecache.h"
#include "transparency.h"
#include "zoom_func.h"

#include "table/sprites.h"

#include "safeguards.h"

/** Hide only the side of a conventional track crossed by a surface alignment. */
bool SurfaceRailCrossesFence(TileIndex tile, RailFenceOffset edge)
{
	if (_alignments.Pieces().empty()) return false;
	const bool along_x = edge == RailFenceOffset::FlatXNW || edge == RailFenceOffset::FlatXSE;
	if (!along_x && edge != RailFenceOffset::FlatYNE && edge != RailFenceOffset::FlatYSW) {
		/* The four corner sprites span two adjacent sides of the tile. */
		switch (edge) {
			case RailFenceOffset::FlatLeft:
				return SurfaceRailCrossesFence(tile, RailFenceOffset::FlatYNE) || SurfaceRailCrossesFence(tile, RailFenceOffset::FlatXSE);
			case RailFenceOffset::FlatRight:
				return SurfaceRailCrossesFence(tile, RailFenceOffset::FlatYSW) || SurfaceRailCrossesFence(tile, RailFenceOffset::FlatXNW);
			case RailFenceOffset::FlatUpper:
				return SurfaceRailCrossesFence(tile, RailFenceOffset::FlatYSW) || SurfaceRailCrossesFence(tile, RailFenceOffset::FlatXSE);
			case RailFenceOffset::FlatLower:
				return SurfaceRailCrossesFence(tile, RailFenceOffset::FlatYNE) || SurfaceRailCrossesFence(tile, RailFenceOffset::FlatXNW);
			default:
				return false;
		}
	}
	const bool high = edge == RailFenceOffset::FlatXSE || edge == RailFenceOffset::FlatYSW;
	const int z = GetTileZ(tile) * Z16_LEVEL;
	const int offset = high ? 1 : -1;
	const int centre = static_cast<int>((along_x ? TileY(tile) : TileX(tile)) * TILE_SIZE + TILE_SIZE / 2);
	/* A bend can leave this tile while its bed is still close to the boundary. */
	for (auto t : {tile, TileAddWrap(tile, along_x ? 0 : offset, along_x ? offset : 0)}) {
		for (auto id : _alignments.At(t)) {
			const auto &piece = *_alignments.Get(id);
			if (piece.spec.way != AlignmentWay::Rail || !piece.InLevel(z)) continue;
			for (const auto &path : piece.paths) {
				for (const auto &p : path) {
					if (p.Tile() != t || p.z16 != z) continue;
					const int across = (along_x ? p.Y() : p.X()) - centre;
					if ((high ? across : -across) >= 2) return true;
				}
			}
		}
	}
	return false;
}

namespace {
constexpr int UNIT = AlignmentPoint::UNIT;
constexpr int TILE = TILE_SIZE;

/** End of a short track section. Keep subpixel precision until sampling the sprite grid. */
struct Section {
	int x, y, z;
	Point normal;
	int overlap = 0;

	Section(const AlignmentPoint &p)
	{
		this->z = p.z16 * (UNIT * static_cast<int>(TILE_HEIGHT) / Z16_LEVEL);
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
		return {RoundDivSU(this->x + side * 7 * dx, UNIT) + 1, RoundDivSU(this->y + side * 7 * dy, UNIT) - 2};
	}
};

/** Fit whole panels of about four samples between the two edge posts.
 * Find the nearest post in the full path, even during a partial redraw. */
const AlignmentPoint *FencePost(const AlignmentPath &path, size_t i)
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

/** Keep the existing sleepers and running rails visible under a diverging curve. */
bool OnConventionalTrack(int sx, int sy, int z)
{
	const int x = (2 * (sy + z) - sx) / (4 * UNIT);
	const int y = (2 * (sy + z) + sx) / (4 * UNIT);
	if (x < 0 || y < 0 || x >= static_cast<int>(Map::SizeX() * TILE_SIZE) || y >= static_cast<int>(Map::SizeY() * TILE_SIZE)) return false;
	const auto tile = TileVirtXY(x, y);
	if (IsSurfaceRail(tile) || !IsPlainRailTile(tile) || GetTilePixelZ(tile) * UNIT != z) return false;
	return NearTrack(GetTrackBits(tile), x % TILE - TILE / 2, y % TILE - TILE / 2, 3);
}

/** A tile edge can cut through both rows of the rail head. Continue the
 * steel over the first two movement units of the connecting straight. */
void JoinStraight(Section &s, int sign)
{
	const int x = s.x - sign * 2 * (s.normal.x + s.normal.y);
	const int y = s.y + sign * (s.normal.y - s.normal.x);
	if (OnConventionalTrack(x, y, s.z)) s.overlap = 2 * 4 * UNIT * UNIT;
}

/** Index only the visible surface samples. A fence needs clearance on both sides. */
struct FenceClearance {
	std::unordered_map<TileIndex, std::vector<Point>> tracks;

	/** The conventional sprite can already cover the first half tile of a curve. */
	static bool ExistingFence(const AlignmentPoint &p, Point n, int side)
	{
		const auto tile = p.Tile();
		if (IsSurfaceRail(tile) || !IsPlainRailTile(tile)) return false;
		const auto ground = GetRailGroundType(tile);
		const bool along_x = std::abs(n.y) > std::abs(n.x);
		if (!GetTrackBits(tile).Test(along_x ? Track::X : Track::Y)) return false;
		const bool high = side * (along_x ? n.y : n.x) > 0;
		if (along_x) {
			if (ground != RailGroundType::FenceSENW && ground != (high ? RailGroundType::FenceSE : RailGroundType::FenceNW)) return false;
			return !SurfaceRailCrossesFence(tile, high ? RailFenceOffset::FlatXSE : RailFenceOffset::FlatXNW);
		}
		if (ground != RailGroundType::FenceNESW && ground != (high ? RailGroundType::FenceSW : RailGroundType::FenceNE)) return false;
		return !SurfaceRailCrossesFence(tile, high ? RailFenceOffset::FlatYSW : RailFenceOffset::FlatYNE);
	}

	bool Clear(const AlignmentPoint &p, int side, bool joined) const
	{
		const auto n = p.Normal();
		/* At an exact edge p.Tile() can refer to the next conventional tile.
		 * The first span still belongs to the design. */
		if (!joined && ExistingFence(p, n, side)) return false;
		/* Look just beyond the fence. This also excludes the gap between adjacent tracks. */
		const int x = RoundDivSU(p.x + side * 11 * n.x, UNIT);
		const int y = RoundDivSU(p.y + side * 11 * n.y, UNIT);
		constexpr int radius = 9;
		for (int tx = (x - radius) / TILE; tx <= (x + radius) / TILE; ++tx) {
			for (int ty = (y - radius) / TILE; ty <= (y + radius) / TILE; ++ty) {
				if (tx < 0 || ty < 0 || tx >= static_cast<int>(Map::SizeX()) || ty >= static_cast<int>(Map::SizeY())) continue;
				const auto tile = TileXY(tx, ty);
				if (GetTileZ(tile) * Z16_LEVEL != p.z16) continue;
				const int dx = x - (tx * TILE + TILE / 2), dy = y - (ty * TILE + TILE / 2);
				if (IsPlainRailTile(tile) && !IsSurfaceRail(tile) && NearTrack(GetTrackBits(tile), dx, dy, radius)) return false;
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

struct RailPixel {
	Point position;
	PixelColour colour;
};

/** Paint at the same 64 by 32 pixel tile resolution as the base railway sprites. */
struct SurfaceRailPainter {
	int scale;
	int step;
	Rect clip;

	SurfaceRailPainter(ZoomLevel zoom, const Rect &rect) : scale(UnScaleByZoom(ZOOM_BASE, zoom)), step(std::max(1, ScaleByZoom(1, zoom) / static_cast<int>(ZOOM_BASE)))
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

	/** Sample across the bed between the two perpendiculars at the ends of the chord.
	 * Inverse isometric projection gives the along-track and lateral distances in world units. */
	void Track(const Section &a, const Section &b, std::vector<RailPixel> &rails, const uint8_t *remap) const
	{
		auto colour = [remap](PixelColour c) { return remap == nullptr ? c : PixelColour{remap[c.p]}; };
		const Point p = a.Pixel(), q = b.Pixel();
		const int left = std::min(p.x, q.x) - 11, top = std::min(p.y, q.y) - 6;
		for (int y = top - (top & (this->step - 1)); y <= std::max(p.y, q.y) + 6; y += this->step) {
			for (int x = left - (left & (this->step - 1)); x <= std::max(p.x, q.x) + 11; x += this->step) {
				/* Sampling phase of the conventional track sprites. In the two
				 * diagonal views the rail centres differ by half a row. */
				const int sx = x * UNIT - UNIT / 2;
				const int sy = y * UNIT + 3 * UNIT / 4;
				const int ax = 2 * (sy - a.y) - (sx - a.x), ay = 2 * (sy - a.y) + (sx - a.x);
				const int bx = 2 * (sy - b.y) - (sx - b.x), by = 2 * (sy - b.y) + (sx - b.x);
				const int u = ax * a.normal.y - ay * a.normal.x;
				const int v = by * b.normal.x - bx * b.normal.y;
				if (u < -a.overlap || v <= -b.overlap) continue;
				const int da = ax * a.normal.x + ay * a.normal.y;
				const int db = bx * b.normal.x + by * b.normal.y;
				const int along = std::max(u, 0);
				const double t = static_cast<double>(along) / std::max(1, along + std::max(v, 0));
				const double d = std::abs(da + t * (db - da)) / (4 * UNIT * UNIT);
				if (d > 3.65) continue;
				const double rail = std::abs(d - 1.375);
				const uint noise = TileHash(x * 299U, y * 137U);
				if ((u < 0 || v <= 0) && rail >= 0.5) continue;
				if (rail < 0.5) {
					/* The sunlit side of a rail changes with the tangent. */
					const bool along_y = std::abs(a.normal.x) > std::abs(a.normal.y);
					const auto shade = (rail < 0.25 ? 7 : 5) - along_y;
					rails.push_back({{x, y}, colour(GREY_SCALE(shade))});
				} else if (OnConventionalTrack(sx, sy, a.z)) {
					continue;
				} else if (rail < 0.76) {
					this->Pixel(x, y, colour(GREY_SCALE(1 + (noise & 1))));
				} else if (d < 3.15 && t < 0.47) {
					this->Pixel(x, y, colour(PixelColour{0x46}));
				} else if (d < 3.15 + (noise & 7) / 14.0) {
					static constexpr PixelColour gravel[] = {GREY_SCALE(2), GREY_SCALE(3), PixelColour{0x69}, PixelColour{0x70}};
					this->Pixel(x, y, colour(gravel[(noise >> 3) & 3]));
				}
			}
		}
	}
};

/** Break at power boundaries, including a partial conversion in the middle of a bend. */
void QueueCatenary(const SurfaceLine &line, const Rect &clip)
{
	const auto &path = line.path;
	/* Keep the masts on one side, preferring the far side of the bend. */
	const auto normal = path[path.size() / 2].Normal();
	const int side = normal.x + normal.y > 0 ? -1 : 1;
	auto wired = [](TileIndex tile) {
		if (!HasRailCatenaryDrawn(GetRailType(tile))) return false;
		return !IsBridgeAbove(tile) || IsTransparencySet(TransparencyOption::Bridges) ||
				GetBridgeHeight(GetNorthernBridgeEnd(tile)) > GetTileMaxZ(tile) + 1;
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

void DrawSurfaceRails(const std::set<uint32_t> &ids, ZoomLevel zoom, const Rect &rect)
{
	const SurfaceRailPainter painter(zoom, rect);
	std::vector<RailPixel> rails;
	struct FenceSpan {
		const AlignmentPoint &p, &q;
		CompanyID owner;
		const AlignmentPoint *post;
		bool joined;
		bool last;
	};
	FenceClearance clearance;
	std::vector<FenceSpan> fences;
	const bool detail = _display_opt.Test(DisplayOption::FullDetail) && zoom <= ZoomLevel::Detail;
	const bool reservations = _game_mode != GameMode::Menu && _settings_client.gui.show_track_reservation;
	std::set<const AlignmentPath *> drawn;
	for (auto id : ids) {
		const auto &piece = *_alignments.Get(id);
		if (piece.spec.way != AlignmentWay::Rail) continue;
		const auto *line = GetSurfaceLine(id);
		const auto *joined = line ? &line->path : nullptr;
		if (joined && !drawn.insert(joined).second) continue;
		if (line) QueueCatenary(*line, painter.clip);
		for (const auto &path : joined ? std::span(joined, 1) : std::span(piece.paths)) {
			size_t step = 0;
			for (size_t i = 0; i + 1 < path.size(); i += 2) {
				const auto &p = path[i];
				const auto &q = path[std::min(i + 2, path.size() - 1)];
				if (!joined && (p.z16 < GetTileZ(p.Tile()) * Z16_LEVEL || q.z16 < GetTileZ(q.Tile()) * Z16_LEVEL)) continue;
				Section a(p), b(q);
				if (joined && i == 0) JoinStraight(a, -1);
				if (joined && i + 3 >= path.size()) JoinStraight(b, 1);
				const auto xy = a.Pixel();
				const Point centre{UnScaleByZoom(xy.x * ZOOM_BASE, zoom), UnScaleByZoom(xy.y * ZOOM_BASE, zoom)};
				if (!joined && i % 12 == 0 && p.z16 > GetTileMaxZ(p.Tile()) * Z16_LEVEL) {
					const Point ground = RemapCoords2(p.X(), p.Y());
					const Point foot{UnScaleByZoom(ground.x, zoom), UnScaleByZoom(ground.y, zoom)};
					GfxDrawLine(foot.x, foot.y, centre.x, centre.y, GREY_SCALE(4), UnScaleByZoom(6 * ZOOM_BASE, zoom));
					GfxDrawLine(foot.x, foot.y, centre.x, centre.y, GREY_SCALE(8), UnScaleByZoom(3 * ZOOM_BASE, zoom));
				}
				if (!painter.clip.Contains(xy)) continue;
				const uint8_t *remap = nullptr;
				if (line && reservations) {
					while (step + 1 < line->steps.size() && line->steps[step + 1].sample <= i) ++step;
					const auto &part = line->steps[step];
					if (GetRailReservationTrackBits(part.tile).Test(part.track)) remap = GetNonSprite(PALETTE_CRASH, SpriteType::Recolour) + 1;
				}
				if (piece.spec.platform || zoom > ZoomLevel::Detail) {
					const auto end = b.Pixel();
					const Point to{UnScaleByZoom(end.x * ZOOM_BASE, zoom), UnScaleByZoom(end.y * ZOOM_BASE, zoom)};
					if (piece.spec.platform) GfxDrawLine(centre.x, centre.y, to.x, to.y, PC_LIGHT_YELLOW, UnScaleByZoom(20 * ZOOM_BASE, zoom));
					if (zoom > ZoomLevel::Detail) {
						const auto colour = remap ? PixelColour{remap[GREY_SCALE(3).p]} : GREY_SCALE(3);
						GfxDrawLine(centre.x, centre.y, to.x, to.y, colour, UnScaleByZoom(12 * ZOOM_BASE, zoom));
						continue;
					}
				}
				painter.Track(a, b, rails, remap);
				if (detail && !piece.spec.platform && (joined || (p.z16 == GetTileZ(p.Tile()) * Z16_LEVEL && p.z16 == q.z16 && q.z16 == GetTileZ(q.Tile()) * Z16_LEVEL))) {
					clearance.tracks[p.Tile()].push_back({p.X(), p.Y()});
					fences.push_back({p, q, piece.owner, FencePost(path, i), joined != nullptr, &q == &path.back()});
				}
			}
		}
	}
	for (const auto &[p, q, owner, post, joined, last] : fences) {
		for (int side : {-1, 1}) {
			if (!clearance.Clear(p, side, joined)) continue;
			const Point end = Section(q).Fence(side);
			painter.Fence(Section(p).Fence(side), end);
			if (post) painter.Post(Section(*post).Fence(side), owner);
			if (last) painter.Post(end, owner);
		}
	}
	/* Keep the steel visible across shared beds and under fence shadows. */
	for (const auto &[p, shade] : rails) painter.Pixel(p.x, p.y, shade);
}
