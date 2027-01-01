# Track clearance on level ground

## Stage 4

The game checks a **minimum distance of 10 map units** between the centre line of a level curve and a separate track at the same height. A tile is 16 units wide. The check includes adjacent tiles and the ends of straight track pieces. Tracks can meet at a common endpoint. The same check applies in either construction order.

Load [first.sav](first.sav). Select **180°** and drag from `(24, 31)` to `(31, 31)`. Bend the turn towards the existing track. The preview turns red. Move both ends one tile along the Y axis to `(24, 32)` and `(31, 32)`. The preview turns yellow.

| Blocked | Clear |
|---|---|
| [![Red preview of the second turn](blocked.png)](blocked.png) | [![Yellow preview after moving both ends](allowed.png)](allowed.png) |

Try [dragging a straight track](straight-preview.png) from `(27, 31)` to `(27, 28)`. The last piece turns red. The drag builds up to the last clear tile.

Load [clear.sav](clear.sav) to compare nine updated layouts. The straight tracks that approached a curve from the side now stop one tile earlier. The straight maglev line beside the left turn runs along row 22. The parallel S-curves and concentric electric turns keep their original positions.

| Before | After |
|---|---|
| [![Maglev guideways appear to join](maglev-180.png)](maglev-180.png) | [![Gap at the end of the straight guideway](maglev-clear.png)](maglev-clear.png) |
| [![Mast against the inside of a turn](electric-135.png)](electric-135.png) | [![Mast and straight clear of the turn](electric-clear.png)](electric-clear.png) |

### How the game sets the distance

The OpenGFX measurements use the six flat track sprites for each type at normal zoom. The largest distance from the track axis to a track bed pixel centre was 4.25 map units. Two such beds need 8.5 units. Round up to the next whole unit. On electric rail, the mast anchor can be four units from the axis. Allow one more unit on each side for the mast base.

| Rail type | Minimum distance in map units | Applied distance |
|---|---:|---:|
| Conventional rail | 9 | 10 |
| Electric rail | 10 | 10 |
| Monorail | 9 | 10 |
| Maglev | 9 | 10 |

The construction command uses the largest value for all pairs. A change of rail type, graphics set or zoom keeps the same construction limits.

### Clearance at a turnout

The two tracks can still be less than 10 units apart on the first tile after the points. This rule applies only to a track that connects to the through route. For a curve, the game measures the distance from each successive point to the nearest point on the other branch. The distance must increase until it reaches 10 units. The rest of the curve must keep the full clearance. For a straight piece, the closest point within the clearance limit must be the end that connects to the points.

Try the [short turnout](../turnout-exit.sav). An [S-curve](../turnout-s-exit.png) from `(26, 27)` to `(28, 28)` clears the other branch. A 180° turn from the same tile towards `(26, 30)` crosses the other branch if you bend it towards increasing X. Extend the turn to `(26, 31)` to clear the branch.

### Verification

The [rail curve regression](../../../../regression/rail_curve.cpp) checks both construction orders, mixed rail types, the six straight track orientations, opposing turns, valid connections, the destination guide and demolition.

The turnout test pairs each of the five curve shapes with all five exit shapes. It checks both sides of the through route, both construction orders and all four rail types. A separate check on a flat 64 × 64 map started the first branch at `(22, 31)` in the direction of increasing X. It tested all spans that fit the map from this position. The construction command accepted 108,489 of 149,481 curve pairs. The results matched the distance measurements for all pairs and for 2,010 placements of straight track pieces.

A separate geometry check repeated the 29,296 placements from the original survey in both orders. The results matched in all cases. The game rejected 19,576 placements and accepted 9,720, including 2,520 end connections. This check measured track spacing on level ground. It did not measure vehicle clearance.

## Original layouts before stage 4

The following screenshots and three saves record the original issue with OpenGFX at `68ab76ab4d`. Loading an existing save keeps its tracks in place. New construction uses the current distance check.

### Two curves

Load [pairs.sav](pairs.sav). Compare the turns on the right with those on the left. Both pairs have a span of seven tiles. The two turns in each pair bend towards each other.

| Right · seven tiles between the starting points | Left · eight tiles between the starting points |
|---|---|
| [![The rails merge at the middle of the two turns](opposed.png)](opposed.png) | [![A strip of grass separates the two turns](separated.png)](separated.png) |
| `(16, 30) → (23, 30)` and `(16, 37) → (23, 37)` | `(30, 16) → (37, 16)` and `(30, 24) → (37, 24)` |
| The centre lines touch. Both pairs of rails overlap. | The closest points on the centre lines are one tile apart. |

In the middle, a [45° curve ends against a 90° curve](mixed.png). The 90° turn runs from `(23, 23)` to `(30, 30)`. The 45° turn runs between `(25, 24)` and `(28, 31)`. The two track beds look like a junction.

All three pairs use separate sets of tiles. The original placement check compared centre lines only when two routes shared a tile.

### Straight tracks and curves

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

### Scope of the original check

A local geometry check covered 420 curve layouts on a flat map. It used the five shapes, spans from 2 to 16 tiles and the different directions of each shape. It counted each S-curve once for each direction. For each curve it checked the six straight track pieces on nearby free tiles with the construction command. It measured the distance from the sampled centre line to the straight segment, excluding the first and last eight samples of the curve.

The check found 29,296 permitted placements within 12 map units of those samples. A tile is 16 units wide. This count includes tracks with a visible gap. A separate check compared pairs of curves. The screenshots show 13 selected layouts from the two checks. They cover track clearance on the ground. They do not measure clearance between moving vehicles.
