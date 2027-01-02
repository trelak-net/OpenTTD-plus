<img src="docs/openttd-plus/images/openttd-plus.png" alt="OpenTTD++" width="96" align="right">

# OpenTTD++

OpenTTD++ is an independent fork of [OpenTTD](https://github.com/OpenTTD/OpenTTD). It uses the original isometric map and tile-based construction tools.

## Build a 90° curve on a slope

Load the [practice map](docs/openttd-plus/curves/incline-practice.sav). The two tracks end one level apart. Train 1 is in the depot.

1. Press **A** to open **Railroad Construction**. Select the arch and choose **90°**.
2. Start on the first empty tile to the right of the gap, at `(18, 23)` on level 1. Drag to the blue tile at `(23, 18)` on level 2, next to the left track.
3. Move the pointer to the lower half of the last tile. Check that the yellow rails connect both tracks. Release the mouse button and start Train 1.

To build downhill, reload the map and drag from left to right. The grade stays the same. The tooltip shows the levels in the order of the drag.

| Uphill from level 1 to 2 | Downhill from level 2 to 1 |
|---|---|
| [![The yellow rails climb from the right track to the left track](docs/openttd-plus/curves/incline-up.png)](docs/openttd-plus/curves/incline-up.png) | [![The reverse drag shows the same curve with the lower end on the right](docs/openttd-plus/curves/incline-down.png)](docs/openttd-plus/curves/incline-down.png) |

Use two flat end tiles one level apart. Keep the ground between them at the lower level up to the slope that leads to the upper end. The game builds an embankment and spreads the height change over the full length of the rails. The radius can be **2, 3, 4 or 5 tiles**. The same limits apply to conventional rail, electric rail, monorail and maglev.

Load the [four parallel curves](docs/openttd-plus/curves/incline-parallel.sav). The innermost track has the smallest radius and the steepest grade. Follow the trains across the two middle curves. Each train uses its own track and signals where the curves occupy opposite halves of a tile.

[![Four trains on concentric curves between the same two levels](docs/openttd-plus/curves/incline-parallel.png)](docs/openttd-plus/curves/incline-parallel.png)

Open the [electric railway](docs/openttd-plus/curves/incline-electric.sav) to follow a train over the embankment in both directions. You can [place signals](#place-signals-on-a-curve) along the incline. To remove the whole curve, wait for the train and its reservation to clear it. Select the curve tool, hold **Ctrl** and click the red rails.

[![Electric train passing a signal on the curved embankment](docs/openttd-plus/curves/incline-electric.png)](docs/openttd-plus/curves/incline-electric.png)

## Build a turnout with multiple branches

Load the [four-destination service](docs/openttd-plus/curves/multiple-branches.sav). Train 1 takes the two long curves, the straight and the short curve in turn. It returns to the common station after each trip.

[![A passenger train leaves the shared approach on the upper branch of a four-way turnout](docs/openttd-plus/curves/multiple-branches.png)](docs/openttd-plus/curves/multiple-branches.png)

Start the curves in the same direction on the same straight track. You can use one starting tile or [move the start of the next curve along the track](#start-two-curves-one-tile-apart). You can build the straight or any of the curves first. The game checks the clearance between each pair of routes.

To build the junction in the sample, start each drag at `(18, 27)` on level ground. Select **90°** for the three curves.

| Branch | End tile | Pointer position on the last tile |
|---|---|---|
| Upper curve | `(27, 18)` | Lower half |
| Long lower curve | `(27, 36)` | Left half |
| Straight | `(33, 27)` | Use the straight track tool |
| Short lower curve | `(22, 31)` | Left half |

Place a signal before the common track. On each exit, place the next signal beyond the last shared tile. In this example the short curve leaves first. The other three routes still share the track up to the second set of points.

Load the [practice map](docs/openttd-plus/curves/multiple-branches-practice.sav). Train 1 is in the depot. Select the curve tool and hold **Ctrl**. Move the pointer across the points until the short curve turns red. Click to remove that curve. Release **Ctrl** and drag to `(22, 31)` to rebuild it. Replace its signal before you start the train.

| Remove one branch | Rebuild it on the common approach |
|---|---|
| [![Ctrl selects the short curve in red](docs/openttd-plus/curves/multiple-branches-remove.png)](docs/openttd-plus/curves/multiple-branches-remove.png) | [![Yellow rails show the short curve before construction](docs/openttd-plus/curves/multiple-branches-build.png)](docs/openttd-plus/curves/multiple-branches-build.png) |

On the [four-curve map](docs/openttd-plus/curves/multiple-branches-four.sav), select **Demolition**. Point at the entrance to select all four curves. Move past the first set of points to select only the curves that cross the marked tile. Check the red rails before you click.

| Four curves with a common entrance | Demolition at the entrance |
|---|---|
| [![Two curves turn to each side from one approach](docs/openttd-plus/curves/multiple-branches-four.png)](docs/openttd-plus/curves/multiple-branches-four.png) | [![The demolition tool highlights all four curves in red](docs/openttd-plus/curves/multiple-branches-demolish.png)](docs/openttd-plus/curves/multiple-branches-demolish.png) |

| Demolition at the second set of points | After demolition |
|---|---|
| [![Only the two long curves turn red](docs/openttd-plus/curves/multiple-branches-second.png)](docs/openttd-plus/curves/multiple-branches-second.png) | [![The short curves and their common track remain in place](docs/openttd-plus/curves/multiple-branches-retained.png)](docs/openttd-plus/curves/multiple-branches-retained.png) |

## Start two curves one tile apart

Load the [practice map](docs/openttd-plus/curves/offset-turnout-practice.sav). The first 90° curve runs from `(18, 27)` to `(20, 29)`. The second curve has the same radius.

1. Select the arch on the railway toolbar and choose **90°**.
2. Start at `(19, 27)`, where the first curve leaves the straight track.
3. Drag to `(21, 29)`. Move the pointer to the left half of the tile. Release when the yellow rails run alongside the first curve.

| Preview of the second curve | [Completed turnout](docs/openttd-plus/curves/offset-turnout.sav) |
|---|---|
| [![The yellow preview starts one tile along the straight](docs/openttd-plus/curves/offset-turnout-build.png)](docs/openttd-plus/curves/offset-turnout-build.png) | [![Two equal quarter turns leave the straight at consecutive sets of points](docs/openttd-plus/curves/offset-turnout.png)](docs/openttd-plus/curves/offset-turnout.png) |

To add a third curve, drag from `(20, 27)` to `(22, 29)`. To remove the middle curve, hold **Ctrl** with the curve tool and point at that branch. Check the red rails before you click.

| Add a third curve | Remove the middle curve |
|---|---|
| [![A third curve starts at the next set of points](docs/openttd-plus/curves/offset-turnout-third.png)](docs/openttd-plus/curves/offset-turnout-third.png) | [![Ctrl selects only the middle curve in red](docs/openttd-plus/curves/offset-turnout-remove.png)](docs/openttd-plus/curves/offset-turnout-remove.png) |

Use the straight track tool in removal mode to remove the through track and keep the curves. After the points, each branch needs its own path through the tile grid. If the preview turns red, move the start of the next curve one tile farther along the straight and move its end by the same distance.

### Connect two curves without a through track

Build a **90°** curve from `(27, 29)` to `(20, 22)`. Start the second **90°** curve at the points on `(27, 26)` and drag to `(29, 24)`. The yellow rails show the short curve and the three tiles that connect it to the common approach. Release the mouse button to complete the connection in one step.

| Preview of the short branch | Completed junction |
|---|---|
| [![Yellow rails extend from the short curve to the common approach](docs/openttd-plus/curves/shared-approach-preview.png)](docs/openttd-plus/curves/shared-approach-preview.png) | [![A short curve turns left and a long curve turns right from the same approach](docs/openttd-plus/curves/shared-approach.png)](docs/openttd-plus/curves/shared-approach.png) |

Load the [sample game](docs/openttd-plus/curves/shared-approach.sav). Train 1 takes the short branch, returns to the first station and takes the long branch on its next trip.

[![Train 1 takes the short branch at the junction](docs/openttd-plus/curves/shared-approach-train.png)](docs/openttd-plus/curves/shared-approach-train.png)

## Build a turnout with two curves

Load the [two-curve turnout](docs/openttd-plus/curves/curved-turnout.sav). Follow Train 1 from the common station. It takes a different branch on each trip and returns over the same points.

[![Train 1 on a turnout with two 90 degree curves](docs/openttd-plus/curves/curved-turnout.png)](docs/openttd-plus/curves/curved-turnout.png)

1. On level ground, select the arch on the railway toolbar. Choose **90°**.
2. Drag from `(18, 27)` to `(27, 18)`. Move the pointer to the lower half of the last tile. Release to build the first curve.
3. Start again at `(18, 27)`. Drag to `(27, 36)`. Move the pointer to the left half of the last tile. Release when the yellow rails follow the first curve and then turn away.

Use the same company and rail type for both curves. The price includes only the new track. Place signals before the common approach or on the separate branches. Keep the shared track and the points clear of signals, trains and reservations when you change the turnout.

You can combine **45°**, **90°**, **135°**, **180°** and **S** curves. The branches must move apart and maintain [track clearance](docs/openttd-plus/curves/clearance/README.md). On the [same-side example map](docs/openttd-plus/curves/curved-turnout-same.sav), both curves turn in the same direction. Their radii are 6 and 10 tiles.

| Add the second branch | Two curves to the same side |
|---|---|
| [![Yellow rails show the second curve from the common approach](docs/openttd-plus/curves/curved-turnout-build.png)](docs/openttd-plus/curves/curved-turnout-build.png) | [![Two curves with different radii start on the same tile](docs/openttd-plus/curves/curved-turnout-same.png)](docs/openttd-plus/curves/curved-turnout-same.png) |

Load the [practice map](docs/openttd-plus/curves/curved-turnout-practice.sav). Train 1 is stopped in the depot. Select the curve tool and hold **Ctrl**. Move the pointer across the points until the branch you want to remove turns red. Click to remove it. The other branch keeps the common track. To rebuild the lower branch, release **Ctrl**, repeat step 3 and replace its signal.

With **Demolition**, select a shared tile to remove both curves. The red rails show the full extent of the work.

| Remove one curve with Ctrl | Demolish both curves |
|---|---|
| [![The lower branch is red and the upper branch stays in place](docs/openttd-plus/curves/curved-turnout-remove.png)](docs/openttd-plus/curves/curved-turnout-remove.png) | [![Both branches turn red when the demolition tool points at the common track](docs/openttd-plus/curves/curved-turnout-demolish.png)](docs/openttd-plus/curves/curved-turnout-demolish.png) |

## Build a turnout on a straight track

Load the [turnout sample game](docs/openttd-plus/curves/turnouts.sav). Follow Train 1 through the lower turnout. It takes the curve on one trip and the straight on the next. The electric S-curve at the top is free for construction tests.

[![Train 1 takes the curved branch below an electric S-curve turnout](docs/openttd-plus/curves/turnouts.png)](docs/openttd-plus/curves/turnouts.png)

1. On level ground, build a straight track from `(10, 10)` to `(22, 10)`.
2. Select the arch on the railway toolbar and choose **90°**. Start on the straight at `(12, 10)`. Drag to `(19, 17)`.
3. Move the pointer to the left half of the last tile. The yellow rails follow the straight before they turn away. Release to build the turnout.

You can also build the curve first. Drag the straight along the approach and past the point where the curve turns away. Use the same company and rail type for both tracks. On a **45°** or **135°** curve, use the end that runs along a map axis.

Place signals before the shared approach or on the separate branches. A signal drag skips the shared tiles. To change the turnout, remove any signals from the proposed common section and wait until trains and reservations clear it.

With **Full detail** on, the two inner fences meet at a common post where the tracks separate. The fence follows each branch from this post.

| 90° turnout | S-curve turnout |
|---|---|
| [![The straight fence meets the fence on a 90 degree bend](docs/openttd-plus/curves/turnout-fence-90.png)](docs/openttd-plus/curves/turnout-fence-90.png) | [![The straight fence meets the fence on an S-curve](docs/openttd-plus/curves/turnout-fence-s.png)](docs/openttd-plus/curves/turnout-fence-s.png) |

Load the [adjacent turnouts map](docs/openttd-plus/curves/adjacent-turnouts.sav). Three curves share one straight track. The fence along the long curve stays connected when you add or remove a short branch on the opposite side.

[![A continuous fence between the long curve and the straight opposite two short branches](docs/openttd-plus/curves/adjacent-turnouts.png)](docs/openttd-plus/curves/adjacent-turnouts.png)

### Turn immediately after the points

You can start a curve on the first tile after the points. Both branches can bend to the same side if the distance between the tracks increases as they leave the turnout. The game checks [track clearance](docs/openttd-plus/curves/clearance/README.md) along the full route.

Load the [short turnout](docs/openttd-plus/curves/turnout-exit.sav). Select **S** and drag from `(26, 27)` to `(28, 28)`. Release when the rails turn yellow.

| S-curve preview | Completed turnout |
|---|---|
| [![Yellow S-curve on the first tile after the points](docs/openttd-plus/curves/turnout-s-preview.png)](docs/openttd-plus/curves/turnout-s-preview.png) | [![An S-curve and a quarter turn with a common fence post between them](docs/openttd-plus/curves/turnout-s-exit.png)](docs/openttd-plus/curves/turnout-s-exit.png) |

For a short turn with **Autorail**, reload the sample and point at the upper corner of tile `(26, 27)`. Click the white horizontal rails or drag to the left to extend the track. The [other half track](docs/openttd-plus/curves/turnout-exit-blocked.png) comes too close to the curve and shows in red.

| Autorail preview | Completed turn |
|---|---|
| [![White rails at the end of the straight branch](docs/openttd-plus/curves/turnout-exit-preview.png)](docs/openttd-plus/curves/turnout-exit-preview.png) | [![The straight branch turns left on the screen as the curve bends down](docs/openttd-plus/curves/turnout-exit.png)](docs/openttd-plus/curves/turnout-exit.png) |

To build a smooth turn, reload the [short turnout](docs/openttd-plus/curves/turnout-exit.sav). Select **90°** and drag from `(26, 27)` to `(27, 26)`. Move the pointer to the lower half of the last tile. Release when the yellow rails connect to the turnout and bend away from the other branch. You can remove either curve separately with **Ctrl**.

| Curve preview | Both branches after construction |
|---|---|
| [![Yellow rails on the first tile past the points](docs/openttd-plus/curves/turnout-curve-preview.png)](docs/openttd-plus/curves/turnout-curve-preview.png) | [![Two curves face opposite directions and their inner fences meet](docs/openttd-plus/curves/turnout-curve-exit.png)](docs/openttd-plus/curves/turnout-curve-exit.png) |

### Remove and rebuild the branch

Load the [practice map](docs/openttd-plus/curves/turnout-practice.sav). Train 1 is stopped in the depot.

1. Select the curve tool. Hold **Ctrl** over the lower turnout. Red rails show the full curve, including the shared approach. Yellow rails show where the straight separates from the curve. Click to remove the curve and keep the straight.
2. Release **Ctrl**. Select **90°** and drag from `(18, 27)` on the right to `(27, 18)` on the left. Move to the lower half of the last tile and release. Replace the signal on the curve.
3. To keep the curve instead, use the straight track tool in removal mode and drag along the straight through the turnout. **Demolition** removes the whole curve and the straight track on each selected shared tile.

| Remove the branch | Rebuild the branch |
|---|---|
| [![Red curve with the retained straight in yellow](docs/openttd-plus/curves/turnout-remove.png)](docs/openttd-plus/curves/turnout-remove.png) | [![Yellow 90 degree branch preview on an existing straight](docs/openttd-plus/curves/turnout-preview.png)](docs/openttd-plus/curves/turnout-preview.png) |

### Select a branch with Ctrl

On the [practice map](docs/openttd-plus/curves/turnout-practice.sav), select **Autorail** or a straight track tool. Hold **Ctrl** and point at the lower turnout. The red rails show what a click will remove. The straight uses the standard **Autorail** highlight. On the curve, the same shaded pattern follows the bend.

| Point at the straight | Move towards the curve on the same tile |
|---|---|
| [![Red rails along the full straight branch from the start of the shared approach to the points](docs/openttd-plus/curves/turnout-autorail.png)](docs/openttd-plus/curves/turnout-autorail.png) | [![The full curve in red on the same turnout](docs/openttd-plus/curves/turnout-bend.png)](docs/openttd-plus/curves/turnout-bend.png) |
| Where the rails coincide, the straight has priority. The full straight branch turns red up to and including the points. Click to remove this branch. The curve and the separate track beyond the points stay in place. | When the pointer is closer to the curved branch, the full curve turns red. Click to remove it and keep the straight. |

**Drag across two or more tiles** to remove straight pieces along the line. When the drag includes the points, the full straight branch turns red, even if part of it extends beyond the drag. A drag over the shared approach alone leaves the turnout intact.

You can drag in either direction. The tool skips curves and tracks that run in other directions. It continues along the same line after a gap.

| Drag through the turnout | Release the mouse button |
|---|---|
| [![The selected track and the full straight branch in red](docs/openttd-plus/curves/turnout-drag.png)](docs/openttd-plus/curves/turnout-drag.png) | [![The curve and its approach remain after removal](docs/openttd-plus/curves/turnout-drag-result.png)](docs/openttd-plus/curves/turnout-drag-result.png) |

## Place signals on bridges and ramps

Load the [two crossings](docs/openttd-plus/ramps/signal-levels.sav). Press **A** to open **Railroad Construction**, then **S** to select the signal tool.

Move the pointer over the ramp on the left. A **yellow** outline marks the full tile on the deck. Move the pointer slightly down towards the crossing track. A **white** outline marks the tile at ground level. Try the same movement at the wooden bridge on the right.

Compare the outlines at 4× zoom. From left to right, the pointer selects a regular tile, the track under the bridge and the bridge deck.

[![Regular tile, lower track and bridge deck at the same zoom](docs/openttd-plus/ramps/signal-outlines.png)](docs/openttd-plus/ramps/signal-outlines.png)

| Upper track | Lower track |
|---|---|
| [![Yellow outline on the ramp](docs/openttd-plus/ramps/signal-ramp.png)](docs/openttd-plus/ramps/signal-ramp.png) | [![White outline on the track under the ramp](docs/openttd-plus/ramps/signal-under-ramp.png)](docs/openttd-plus/ramps/signal-under-ramp.png) |
| [![Yellow outline on the wooden bridge](docs/openttd-plus/ramps/signal-bridge.png)](docs/openttd-plus/ramps/signal-bridge.png) | [![White outline on the track under the bridge](docs/openttd-plus/ramps/signal-under-bridge.png)](docs/openttd-plus/ramps/signal-under-bridge.png) |

Click to place a signal on the selected track. Click again to change its direction. Press **R** to remove signals. The outline turns red at the selected height.

Drag along the deck to place several signals. The yellow outlines show the spacing set in **Signal Selection**. You can also start on a straight approach and drag across the bridge or ramp. Wait until the deck is clear of trains and reservations before you change its signals.

[![Signal spacing on a ramp](docs/openttd-plus/ramps/signal-drag.png)](docs/openttd-plus/ramps/signal-drag.png)

### Test the sections with two trains

Load the [two-train example](docs/openttd-plus/ramps/signal-blocks.sav). Train 1 is stopped on the left half of the ramp. Train 2 waits at the red signal on the right. Start Train 1. When its last carriage clears the next signal, Train 2 can enter the middle section. Trains in the opposite direction wait for the full span to clear.

[![Two trains on separate sections of the same ramp](docs/openttd-plus/ramps/signal-blocks.png)](docs/openttd-plus/ramps/signal-blocks.png)

## Build a straight rail ramp

1. Load the [valley before construction](docs/openttd-plus/ramps/valley.sav). Open **Railroad Construction** and select the sloping track just to the right of the arch.
2. Hold the left mouse button on tile `(25, 22)` and drag along the same map axis to `(34, 22)`. Blue outlines show the available end tiles. The yellow edges show the proposed ramp.
3. Check the grade and the two levels beside the pointer. Release to build or press **Esc** to cancel. You can also [drag downhill](docs/openttd-plus/ramps/downhill.png).

[![Preview of a 10-tile incline from level 1 to level 3](docs/openttd-plus/images/straight-gradients.png)](docs/openttd-plus/images/straight-gradients.png)

The track has one constant grade from the first tile to the last. Leave **2 to 8 tiles between the ends**. Allow at least two of these tiles per level of height change.

The preview includes both ends in the length. In this example, the track rises two levels over ten tiles. The grade is **1:5**.

| [Four directions](docs/openttd-plus/ramps/directions.sav) | [All seven lengths](docs/openttd-plus/ramps/lengths.sav) |
|---|---|
| [![Two trains climb to separate curves on the plateau and descend on the other side](docs/openttd-plus/ramps/directions.png)](docs/openttd-plus/ramps/directions.png) | [![Seven parallel ramps rise one level at grades from 1:4 to 1:10](docs/openttd-plus/ramps/lengths.png)](docs/openttd-plus/ramps/lengths.png) |

Load **Four directions** to follow the trains up and down both map axes. In **All seven lengths**, each ramp rises one level. [Zoom in to 4×](docs/openttd-plus/ramps/detail.png) to see where the rails meet the level track.

The embankment becomes a viaduct where the entire tile has at least one level of clearance. You can build a road, track or canal below the deck before or after you build the ramp. To remove the ramp, select **Demolish** and click any part of it. The routes below stay in place.

| [Two trains at the crossing](docs/openttd-plus/ramps/crossing.sav) | [All four rail types](docs/openttd-plus/ramps/rail-types.sav) |
|---|---|
| [![Electric train above the road and a second train on the lower track](docs/openttd-plus/ramps/crossing.png)](docs/openttd-plus/ramps/crossing.png) | [![Rail, electric rail, monorail and maglev on parallel ramps](docs/openttd-plus/ramps/rail-types.png)](docs/openttd-plus/ramps/rail-types.png) |

### Connect a ramp to a bridge

Load the [bridge approach](docs/openttd-plus/ramps/bridge-approach.sav). Drag from the first empty tile after the lower track at `(34, 22)` to the tile just before the bridge at `(31, 22)`. You can also drag in the opposite direction.

Only one corner of the upper tile is raised. It lies on the edge next to the bridge. The game adds a foundation. The ramp rises at **1:4** and reaches level 2 at the edge of the bridge. You can remove the ramp and keep the bridge.

| [Build the approach](docs/openttd-plus/ramps/bridge-approach.sav) | [Follow the train](docs/openttd-plus/ramps/bridge-service.sav) |
|---|---|
| [![Preview of a four-tile incline up to the wooden bridge](docs/openttd-plus/ramps/bridge-approach.png)](docs/openttd-plus/ramps/bridge-approach.png) | [![Train passing from the inclined track onto the bridge](docs/openttd-plus/ramps/bridge-service.png)](docs/openttd-plus/ramps/bridge-service.png) |

### Follow a train downhill

Load the [downhill sample](docs/openttd-plus/ramps/descent.sav). Zoom in to 4× and follow the electric train from the canal towards the road. The camera and each wagon follow the grade across all ten tiles.

Enable **Show path reservations for tracks** in **Settings**. The entire ramp turns dark when a train reserves it from either end. The track returns to its usual colour when the train releases the reservation.

| Train descending the ramp | After the last wagon leaves |
|---|---|
| [![Dark track on the reserved ramp above the road](docs/openttd-plus/ramps/reserved.png)](docs/openttd-plus/ramps/reserved.png) | [![The same ramp after the train releases the reservation](docs/openttd-plus/ramps/released.png)](docs/openttd-plus/ramps/released.png) |

## Build a level curve

1. Open **Railroad Construction** and click the arch to open **Rail Curve Shape**.
2. Click the picture for **45°**, **90°**, **135°**, **180°** or **S**. The yellow label shows the selected shape. The first selection is **90°**.
3. Hold the left mouse button on flat ground. The white outline marks the start. Blue outlines show which tiles the selected shape can reach.
4. Drag to a blue tile. Yellow rails show a clear route. Move across the tile to try the other bend if the rails turn red. For an S-curve, select the tile on the side you want to reach.
5. Release to build. Select another picture to change the shape for the next drag. Press **Esc** or close the shape window to cancel the tool.

[![Rail Curve Shape with five track diagrams and the 90° turn selected](docs/openttd-plus/curves/picker.png)](docs/openttd-plus/curves/picker.png)

The toolbar remembers the last shape until you close it. Selecting a picture returns to construction unless you hold **Ctrl**.

Load the [four-route sample game](docs/openttd-plus/curves/bends.sav). Follow the **45°** turn at the top, **135°** on the right, **180°** on the left and the **S** at the bottom.

[![Four working rail routes with different curve shapes](docs/openttd-plus/curves/shapes.png)](docs/openttd-plus/curves/shapes.png)

### Place signals on a curve

Load the [signal test loop](docs/openttd-plus/curves/signals.sav). Four trains run between two stations. Each 90° turn has three block signals. Watch the top curve as a train approaches Oak Hill North. The next train can enter a block as soon as the last wagon leaves it.

[![Four trains on the loop and two separate S-curves in the centre](docs/openttd-plus/curves/signals.png)](docs/openttd-plus/curves/signals.png)

Use the two S-curves in the centre to try the signal tool while the trains run.

1. Open **Railroad Construction** and click the signal button. Choose a signal in **Signal Selection**. To include block signals, set **Show signal types** to **All signals** in **Settings**.
2. Click the track on any tile of a curve. Click the same track again to change the direction.
3. Zoom in on tile `(26, 27)`. Both tracks have a path signal on this tile. Press **R** and click one track to remove its signal. The other signal stays in place. Press **R** again to return to construction.

| Train waiting at the red signal | Two path signals on one tile |
|---|---|
| [![Train stopped at the last signal before Oak Hill North](docs/openttd-plus/curves/signal-stop.png)](docs/openttd-plus/curves/signal-stop.png) | [![Separate signals on the two parallel S-curves](docs/openttd-plus/curves/signal-pair.png)](docs/openttd-plus/curves/signal-pair.png) |

### Build monorail and maglev curves

Hold the railway construction button on the main toolbar. Select **Monorail Construction** or **Maglev Construction**. Click the arch to see all five shapes for that rail type. The preview highlights the monorail beam or the edges of the maglev guideway.

| Monorail | Maglev |
|---|---|
| [![Monorail beam in the curve preview](docs/openttd-plus/curves/monorail.png)](docs/openttd-plus/curves/monorail.png) | [![Maglev guideway beside a monorail curve](docs/openttd-plus/curves/maglev.png)](docs/openttd-plus/curves/maglev.png) |

Load the [2024 sample game](docs/openttd-plus/curves/modern.sav). Follow the four trains through two 90° turns and two S-curves. Zoom in at the ends of each curve to compare the surface with the adjoining straight track.

[![Monorail and maglev trains on four routes](docs/openttd-plus/curves/modern.png)](docs/openttd-plus/curves/modern.png)

### Build two curves side by side

Use the same tool for both tracks. **45°, 90°, 135°, 180° and S-curves** can use opposite halves of a tile. Both tracks on that tile must belong to your company and use the same rail type. The preview checks the gap between the tracks. Each train reserves its own track.

| Shape | First drag | Second drag |
|---|---|---|
| Two S-curves one tile apart | `(10, 10)` to `(17, 13)` | `(10, 11)` to `(17, 14)` |
| Second S-curve one tile longer | `(10, 10)` to `(17, 13)` | `(10, 9)` to `(18, 12)` |
| [Concentric 90° turns](docs/openttd-plus/curves/parallel-90.png) | `(10, 10)` to `(16, 16)` | `(10, 9)` to `(17, 16)` |

For the 90° turns, move the pointer to the left half of each destination tile. Load the [parallel tracks sample game](docs/openttd-plus/curves/parallel.sav) to follow four trains on two electric 90° turns and two S-curves of different lengths.

| Preview of the second S-curve | Four trains on separate tracks |
|---|---|
| [![Yellow rails beside the first S-curve](docs/openttd-plus/curves/parallel-preview.png)](docs/openttd-plus/curves/parallel-preview.png) | [![Electric trains on concentric turns and diesel trains on adjacent S-curves](docs/openttd-plus/curves/parallel.png)](docs/openttd-plus/curves/parallel.png) |

### Choose a shape

On flat ground, try dragging from `(10, 10)` to `(17, 13)`. The same tiles give three different routes. The **45°** and **135°** curves connect a diagonal track to a horizontal or vertical track on the screen. The **S** joins two parallel tracks with two opposite 45° bends. For a **180°** turn, drag along one map axis, for example to `(16, 10)`.

| 45° | 135° |
|---|---|
| [![45° preview](docs/openttd-plus/curves/arc45.png)](docs/openttd-plus/curves/arc45.png) | [![135° preview](docs/openttd-plus/curves/arc135.png)](docs/openttd-plus/curves/arc135.png) |
| **180°** | **S** |
| [![Half turn](docs/openttd-plus/curves/arc180.png)](docs/openttd-plus/curves/arc180.png) | [![S-curve between parallel tracks](docs/openttd-plus/curves/arcS.png)](docs/openttd-plus/curves/arcS.png) |

### Build a 90° turn

Move the same distance along both map axes. A drag from `(1, 1)` to `(3, 3)` gives a radius of two tiles. A drag to `(3, 2)` marks the destination in red. For a horizontal drag on the screen, move the pointer to the upper or lower half of the last tile. For a vertical drag, use the left or right half.

| Available destinations | Invalid destination |
|---|---|
| [![Blue outlines in four directions from the white start tile](docs/openttd-plus/curves/guides.png)](docs/openttd-plus/curves/guides.png) | [![Red outline between two available destinations](docs/openttd-plus/curves/invalid.png)](docs/openttd-plus/curves/invalid.png) |

| Upper half | Lower half |
|---|---|
| [![Upward bend](docs/openttd-plus/curves/upper.png)](docs/openttd-plus/curves/upper.png) | [![Downward bend with the same endpoints](docs/openttd-plus/curves/lower.png)](docs/openttd-plus/curves/lower.png) |

### Remove a curve

Load the [shared tile map](docs/openttd-plus/curves/removal.sav). The two electric turns on the left share tile `(30, 26)`. The two S-curves on the right share tile `(27, 31)`. Try both tools on the same tile. The red rails show the full length of each selected curve.

| Curve tool with **Ctrl** | **Demolition** |
|---|---|
| [![One S-curve in red](docs/openttd-plus/curves/remove-one.png)](docs/openttd-plus/curves/remove-one.png) | [![Both S-curves in red on the same tile](docs/openttd-plus/curves/remove-both.png)](docs/openttd-plus/curves/remove-both.png) |

1. Select the arch on the railway toolbar. Hold **Ctrl** and move the pointer between the two tracks on the shared tile. Click to remove the red curve. Release **Ctrl** to build with the previous shape. Press **R** to keep removal active for several clicks.
2. Reload the map and select **Demolition**. Click the same tile to remove both curves. If a train occupies or reserves either curve, both stay in place. You can still use the curve tool to remove the clear track.
3. Drag **Demolition** across several tiles. Hold **Ctrl** for a diagonal selection. A curve can extend outside the selection. The game charges once per curve.

| Rectangle across the electric turns | Diagonal across one S-curve |
|---|---|
| [![Two complete turns selected by a short drag](docs/openttd-plus/curves/remove-area.png)](docs/openttd-plus/curves/remove-area.png) | [![Diagonal selection at the end of one S-curve](docs/openttd-plus/curves/remove-diagonal.png)](docs/openttd-plus/curves/remove-diagonal.png) |

| [Build the curve](docs/openttd-plus/curves/built.png) | [Demolish one tile](docs/openttd-plus/curves/cleared.png) |
|---|---|
| [![Curve with fences](docs/openttd-plus/curves/built.png)](docs/openttd-plus/curves/built.png) | [![One click removes the whole curve](docs/openttd-plus/curves/cleared.png)](docs/openttd-plus/curves/cleared.png) |

Open the [90° sample game](docs/openttd-plus/curves/curves.sav) to compare three turns with diameters of **6, 12 and 18 tiles**. The inner and outer tracks have straight contact wires between the masts. A diesel train runs on the middle track.

## Start the game

Use the [build instructions](COMPILING.md) to compile the game. Select **New Game** to generate a map or **Load Game** to open a save. The title screen, window caption and **About** window identify the build as OpenTTD++.

[![OpenTTD++ title screen](docs/openttd-plus/images/intro.png)](docs/openttd-plus/images/intro.png)

## Check the curves and ramps

With OpenGFX installed, run the tests from the project directory. The ramp tests include a return trip on each rail type, a train on the lower track and a save and reload during the climb. They check wagon and camera positions at each tick and compare the ramp pixels for both directions of travel and both drawing orders.

The curve tests select each picture and check the shape of the track built on the map. They check the selection after a change of rail type and the removal of the guides when you cancel a drag. They also check construction, conversion, demolition and train movements. Pixel tests compare the ends of 90° turns and the exits of 45° turns with straight track sprites at normal, 2× and 4× zoom.

The incline tests compare the guides and construction costs for both drag directions. They check the height of each vehicle, the camera position and the resistance on the climb and descent. The test saves the game with the locomotive on the curve and a wagon on the approach. After reload, the train completes the return trip.

The fence tests trace a continuous path of pixels from the straight to the far end of the curve. They check 90° turns and S-curves on both sides of the straight. The tests remove two short branches in sequence and check that the fence on the opposite side stays connected. They also check that the connecting fence disappears when you remove the straight.

The removal tests switch tracks within a shared tile, compare **Ctrl** with **Remove** and check rectangular and diagonal selections. They also check that a reservation at the far end of one curve prevents demolition of the shared tile. Pixel tests compare the red rails with the standard **Autorail** graphics. They check the straight branch at all six zoom levels and the ends of curves on all four rail types at 1×, 2× and 4×.

The signal tests stop one train between two signals on a curve and save the game while a second train waits. After reload, they check that the second train waits for the last wagon to clear the section. The tests run with block signals and path signals. They also check signal conversion and removal on shared tiles for all five curve shapes.

```sh
cmake -S . -B build -DOPTION_RAIL_CURVE_TEST=ON
cmake --build build --target rail_curve_test
ctest --test-dir build -R '^rail_curves$' --output-on-failure
```

### Check track clearance

A curve needs **10 map units (⅝ of a tile)** between its centre line and a separate track at the same level. The rule applies to all four rail types. Tracks can meet at their ends or [share a turnout](#build-a-turnout-on-a-straight-track). When you [drag a straight towards a curve](docs/openttd-plus/curves/clearance/straight-preview.png), the tool marks the blocked piece in red.

Load the [single turn](docs/openttd-plus/curves/clearance/first.sav) and select **180°**. Try the two drags below. Bend the second turn towards the first one.

| Too close · `(24, 31) → (31, 31)` | One tile further away · `(24, 32) → (31, 32)` |
|---|---|
| [![Red preview where the two turns touch](docs/openttd-plus/curves/clearance/blocked.png)](docs/openttd-plus/curves/clearance/blocked.png) | [![Yellow preview with a gap between the turns](docs/openttd-plus/curves/clearance/allowed.png)](docs/openttd-plus/curves/clearance/allowed.png) |

Load the [nine updated layouts](docs/openttd-plus/curves/clearance/clear.sav) or see the [clearance check](docs/openttd-plus/curves/clearance/README.md) for before and after images.

## Project guide

- [OpenTTD++ roadmap](docs/openttd-plus/ROADMAP.md) · [Straight rail ramps](#build-a-straight-rail-ramp)
- [Previous prototype, screenshots and test maps](https://github.com/trelak-net/OpenTTD-plus/blob/hallucinated-rejected-main/README.md)
- [Original design documents](docs/openttd-plus/README.md) (Polish)
- [Original OpenTTD README](README-original.md) (English)

We’re not accepting external contributions at this stage. See [Contributing](CONTRIBUTING.md) for the current policy.

## Credits and license

OpenTTD++ builds on the work of the [OpenTTD contributors](CREDITS.md). The project is distributed under the [GNU General Public License, version 2](COPYING.md). Some third-party components have their own licenses. See the [original licensing notes](README-original.md#30-licensing).
