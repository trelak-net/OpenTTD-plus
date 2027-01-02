# OpenTTD++ roadmap

Build each route with the tools on the railway toolbar. Check the preview on the map, then drag to build. For parallel lines, build one track at a time with the same tool.

## Available on main

| Stage | Feature | In the game |
|---|---|---|
| 1 | Level rail curves | Drag to build 45°, 90°, 135° and 180° turns or S-curves. The tool highlights reachable tiles. [Place signals](../../README.md#place-signals-on-a-curve) along the curve. |
| 2 | Parallel rail curves | Build concentric turns and offset S-curves. Two routes on opposite halves of a tile have separate signals and reservations. [Parallel routes](curves/parallel.sav) · [Signal test loop](curves/signals.sav) |
| 3 | Monorail and maglev | Use all five shapes on conventional rail, electric rail, monorail and maglev. [Sample game](curves/modern.sav) |
| 4 | Track clearance | The preview and construction command check the gap to nearby tracks. All four rail types use the same minimum distance. [Examples and test maps](curves/clearance/README.md) |
| 4.1 | Curve removal preview | Red rails show each selected curve from end to end. [Use Ctrl with the curve tool](../../README.md#remove-a-curve) to remove one curve. Demolition selects all curves on the marked tiles. [Shared tile map](curves/removal.sav) |
| 5.1 | Straight rail ramps | Drag between whole levels. The game calculates the grade and leaves space for a route below the deck. [Place signals](../../README.md#place-signals-on-bridges-and-ramps) on either level. [Two trains on one ramp](ramps/signal-blocks.sav) |
| 6.1 | Straight and curved branches | [Build a turnout](../../README.md#build-a-turnout-on-a-straight-track) with either track first. Follow [one train to both destinations](curves/turnouts.sav) or [remove one branch](curves/turnout-practice.sav). |
| 6.2 | Two curved branches | [Build two curves from the same tile](../../README.md#build-a-turnout-with-two-curves). Follow [one train to both destinations](curves/curved-turnout.sav) or [remove and rebuild one curve](curves/curved-turnout-practice.sav). |
| 6.3 | Multiple branches | [Build several curves and a through track](../../README.md#build-a-turnout-with-multiple-branches). Follow [one train to four destinations](curves/multiple-branches.sav) or [remove one branch](curves/multiple-branches-practice.sav). |

## Stage 5.2.1 · Curves between two levels

The `feature/m5.2-curves-on-slopes` branch contains the first part of stage 5.2. Use the existing **90°** tool to [connect two flat tiles one level apart](../../README.md#build-a-90-curve-on-a-slope). The [practice map](curves/incline-practice.sav) has a gap between the two approach tracks.

The game measures the length along the rails, including half a tile at each end. It applies the 4 to 10 tile length range of a straight ramp with a rise of one level. The [four parallel curves](curves/incline-parallel.sav) show all four radii.

| Radius in tiles | Grade shown in the preview |
|---|---|
| 2 | 1:4.13 |
| 3 | 1:5.69 |
| 4 | 1:7.31 |
| 5 | 1:8.88 |

The embankment supports the track from the lower ground to the upper platform. Place turnouts on the level approaches. The route finder counts the climb once at the lower end. Each locomotive and wagon follows the height profile of its own track.

The game restores the profile from the saved endpoints and terrain. The save format stays the same. The regression test checks all four rail types in both directions. It also reloads the game with two parallel curves on opposite halves of a tile. The [earlier turnout map](curves/curved-turnout.sav) loads with the original level curves.

## Next steps

| Stage | Feature | First playable check |
|---|---|---|
| 5.2.2 | More shapes and height changes | Check 45°, 135° and 180° turns and S-curves on slopes. Test longer climbs across multiple levels. |
| 5.2.3 | Turnouts on slopes | Check the height of the common track and both exits. Follow a train along each branch. |
| 7 | Railway tunnels | Follow a train between two portals under a street. Save and reload with part of the train in a portal. |
| 8 | Underground stations | Add a turnout and a level platform under the town. Check platform access and the return trip with two trains. |
| 9 | Bridges and viaducts | Build an elevated route over an existing line. Check both train movements and the transitions at each end. |

## Stage 6.3 · Multiple branches

The curves can [start on different tiles](../../README.md#start-two-curves-one-tile-apart) along the same straight approach. The second curve can start at the first set of points. The game checks the gap along both routes and rejects a crossing even if it occurs between two samples. A train takes the straight track up to the start of its curve.

When both branches turn away from the straight, the [construction preview](../../README.md#connect-two-curves-without-a-through-track) includes the track between the two curve entrances. The [sample train](curves/shared-approach.sav) uses this section in both directions.

The [sample junction](curves/multiple-branches.sav) has two sets of points. The short curve leaves at the first set. The straight and both long curves continue to the second set. A reservation locks each conflicting exit. Place signals on the independent sections before and after the junction.

Each tile lists the curves that cross it in endpoint order. Each wagon keeps the route index for its current tile. The game updates the index as the wagon crosses the points. When you load a stage 6.1 or 6.2 save, the loader converts the previous route flag to this index.

The regression test builds four curves and a straight in all 120 orders on each of the four rail types. It checks construction, demolition costs, reservations, signal placement and branch selection with **Ctrl**. Demolition at the second set of points preserves the branches that left at the first set.

The [offset turnout](curves/offset-turnout.sav) has two 90° curves with a radius of two tiles. The test builds the curves and the straight in all six orders for each direction and rail type. It removes one curve, restores it, removes the straight and checks that both curves remain. Demolition on the shared tile removes both curves.

With block and path signals, a train visits four destinations and returns to the common station after each trip. The test checks each wagon on the shared track, saves and reloads during a trip, then stops the first train at the points. A second train waits until the last wagon clears the points and takes the through track.

## Stage 6.2 · Two curved branches

Both curves start on the same tile in the same direction. The two branches can turn to opposite sides or to the [same side](curves/curved-turnout-same.sav). The game checks the distance between the tracks along both routes. Each branch must reach the minimum clearance and maintain it for the rest of the curve.

The curves share the approach up to the first tile with two different exits. The train reserves one exit at the points. Each wagon keeps its route on the common track. The game counts the shared track once for construction and demolition. You can place signals before the approach and on each separate branch.

The save file identifies each curve by both endpoints. For earlier saves, the loader reads the first tile from the curve table index. The [stage 6.1 sample](curves/turnouts.sav) loads with its straight and curved routes intact.

The regression test builds all 25 shape pairs on all four rail types in both construction orders. It checks demolition costs, conflicting reservations and the route to the original station after removal of the second curve. With block and path signals, a train visits both branches and a second train waits for the points to clear. The test saves and reloads the game with the train on the shared approach.

## Stage 6.1 · Straight and curved branches

The turnout uses the existing track bits and reservations. The game identifies the common approach from the first half track with a through route. On load, it restores the curve from its endpoints and reads the through route from the map. A vehicle flag keeps each wagon on the correct track while both routes share the same tiles.

The regression test builds all five shapes on all four rail types in both construction orders. It checks signal placement, track removal and demolition costs. A train visits both branches and returns to the common station. The test saves and reloads on the shared approach. With both block and path signals, a second train waits for the first train to clear the points.

## Stage 5.1 · Straight rail ramps

[![Downhill preview of a ten-tile incline above a road, a railway and a canal](ramps/downhill.png)](ramps/downhill.png)

Use the [valley map](ramps/valley.sav) and the [construction instructions](../../README.md#build-a-straight-rail-ramp). Reverse the drag to see the downhill preview shown above. The ramp follows one map axis. The game checks the terrain along the span.

The incline starts at the outer edge of the first tile and ends at the outer edge of the last tile. The preview uses this full length to calculate the grade. A rise of two levels over ten tiles gives a grade of **1:5**.

Leave at least two tiles between the ends for each level of height change. The limit between the ends is eight tiles or the bridge length limit, whichever is lower.

Both ends use the same slope and foundation rules as rail bridges. On the [bridge approach](../../README.md#connect-a-ramp-to-a-bridge), one raised corner supports the joint. The regression test checks both corners of the shared edge in all four directions. It also checks the construction cost and the track height on each side of the joint.

| Height change in levels | Tiles between the ends | Incline length in tiles |
|---|---|---|
| 1 | 2–8 | 4–10 |
| 2 | 4–8 | 6–10 |
| 3 | 6–8 | 8–10 |
| 4 | 8 | 10 |

Follow two trains on the [four directions map](ramps/directions.sav). Compare [all seven lengths](ramps/lengths.sav) at a rise of one level. The regression test checks both rails for gaps in each screen column at 1×, 2× and 4× zoom. It covers all 16 combinations of height and length in all four directions.

Check the clearance from the lower edge of the deck to the highest corner of each tile. A gap of one full level allows a track, road or canal below. The game uses an embankment on the lower sections. Demolition removes the whole ramp and preserves the routes below it.

The [crossing](ramps/crossing.sav) has two train services. Follow the electric train over the road, track and canal. The other train stays at ground level. The [four-track map](ramps/rail-types.sav) shows the same grade on the other map axis.

The game stores the ramp marker on both bridge heads. When you load a saved game, the game calculates the height of each locomotive and wagon on the ramp. This also applies to older ramps with a longer span. The regression test saves with a train on the incline, reloads the game and checks the return trip on all four rail types. The earlier [curve sample](curves/bends.sav) also loads in this build.

## Verification

For each stage, record what the player can build, the regression results and the effect on existing saves. Include a sample game and a screenshot in the [README](../../README.md).

The [original design documents](README.md) and [prototype](https://github.com/trelak-net/OpenTTD-plus/tree/hallucinated-rejected-main) use a separate milestone sequence. Their F and T identifiers still refer to the original requirements and acceptance scenarios.
