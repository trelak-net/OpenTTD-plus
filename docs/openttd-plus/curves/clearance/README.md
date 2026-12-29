# Track clearance on level ground

**Two opposing 180° turns can occupy the same point.** A straight track can also appear to join the side of a curve. The construction tool accepts these layouts. The tracks remain separate routes.

These examples use OpenGFX and the build at `68ab76ab4d`. Load each save and pause the game. Use normal zoom for the layout and 2× or 4× zoom to inspect the track edges, fences and masts. All coordinates refer to map tiles.

## Two curves

Load [pairs.sav](pairs.sav). Compare the turns on the right with those on the left. Both pairs have a span of seven tiles. The two turns in each pair bend towards each other.

| Right · seven tiles between the starting points | Left · eight tiles between the starting points |
|---|---|
| [![The rails merge at the middle of the two turns](opposed.png)](opposed.png) | [![A strip of grass separates the two turns](separated.png)](separated.png) |
| `(16, 30) → (23, 30)` and `(16, 37) → (23, 37)` | `(30, 16) → (37, 16)` and `(30, 24) → (37, 24)` |
| The centre lines touch. Both pairs of rails overlap. | The closest points on the centre lines are one tile apart. |

In the middle, a [45° curve ends against a 90° curve](mixed.png). The 90° turn runs from `(23, 23)` to `(30, 30)`. The 45° turn runs between `(25, 24)` and `(28, 31)`. The two track beds look like a junction.

All three pairs use separate sets of tiles. The [curve placement check](../../../../src/rail_curve.cpp) compares the centre lines when two routes share a tile. The turns on the right show why a check of the neighbouring tiles also matters.

## Straight tracks and curves

Load [tracks.sav](tracks.sav). Click a layout name in the table for a close-up. For a dead end, the adjacent track coordinates start at the tile nearest the curve.

[![Overview of the nine layouts](overview.png)](overview.png)

| Position | Layout | Curve | Adjacent straight track | Observation |
|---|---|---|---|---|
| Top left | [Electric 135°](electric-135.png) | `(22, 7) → (29, 10)` | `(26, 11) → (26, 8)` | The end of the straight and its mast meet the inner edge of the curve. |
| Top centre | [Monorail 90°](mono-90.png) | `(15, 15) → (22, 22)` | `(17, 16) → (17, 19)` | The two beams appear to form a junction. |
| Top right | [Rail 45°](rail-45.png) | `(7, 24) → (14, 27)` | `(10, 25) → (10, 28)` | The straight track bed touches the side of the curve. |
| Middle left | [Maglev 180°](maglev-passing.png) | `(29, 17) → (36, 17)` | `(28, 21) → (37, 21)` | The two guideways remain distinct at the closest point. |
| Middle centre | [Rail S](short-s.png) | `(23, 25) → (30, 28)` | `(26, 27) → (26, 30)` | A narrow strip of grass separates the beds. |
| Middle right | [Maglev 180°](maglev-180.png) | `(16, 30) → (23, 30)` | `(19, 34) → (19, 37)` | The end of the straight disappears under the guideway. |
| Bottom left | [Two rail S-curves](parallel-s.png) | `(38, 25) → (45, 28)` and `(38, 24) → (46, 27)` | Along rows 23 and 29 | Both routes stay clear of each other and the two outer tracks. |
| Bottom centre | [Two electric 90° turns](electric-passing.png) | `(31, 31) → (38, 38)` and `(31, 30) → (39, 38)` | Along row 29 and column 40 | Each turn has separate rails, masts and straight wire spans. |
| Bottom right | [Monorail 45°](mono-passing.png) | `(23, 40) → (30, 43)` | Beside the entry and the vertical exit | The adjacent beams stay separate at both ends. |

The result for an S-curve depends on the span and where the straight track ends. Load [long-s.sav](long-s.sav). The curve runs from `(24, 24)` to `(39, 30)`. The straight track runs from `(28, 21)` to `(28, 24)`.

| Short S-curve, 7 by 3 | Long S-curve, 15 by 6 |
|---|---|
| [![Grass at the end of the straight](short-s.png)](short-s.png) | [![Track beds in contact at the end of the straight](long-s.png)](long-s.png) |

## Scope of the check

A local geometry check covered 420 curve layouts on a flat map. It used the five shapes, spans from 2 to 16 tiles and the different directions of each shape. It counted each S-curve once for each direction. For each curve it checked the six straight track pieces on nearby free tiles with the construction command. It measured the distance from the sampled centre line to the straight segment, excluding the first and last eight samples of the curve.

The check found 29,296 permitted placements within 12 map units of those samples. A tile is 16 units wide. This count includes tracks with a visible gap. A separate check compared pairs of curves. The screenshots show 13 selected layouts from the two checks. They cover track clearance on the ground. They do not measure clearance between moving vehicles.
