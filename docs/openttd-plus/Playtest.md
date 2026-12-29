# OpenTTD++ playtest

The first playtest covered the start screen and the steps to [build a curve with the mouse](M6.md#build-a-curve-with-the-mouse).

## PT-001 · Show OpenTTD++ in the game version

The version used to start with `OpenTTD 2026…`. The start screen, window title and version output now use `OpenTTD++` and keep the generated build identifier.

- [x] Check the [start screen](Playtest/intro.png) and the window title. Both show the game name followed by the build identifier.

## PT-002 · Add both plus signs to the start screen logo

The logo used to end at the last `D`. The game now centres the letters and two gold plus signs above the menu.

- [x] Check that both plus signs are visible at 1280 × 800 (100%), 1280 × 720 (150%) and 2560 × 1371 (200%).

[![Start screen with the OpenTTD++ logo and version](Playtest/intro.png)](Playtest/intro.png)

## PT-003 · Fit the Rail Design window on the screen

The editor used to extend below the screen. It now adjusts to the available area when it opens and when the game window changes size. The chart area has its own scrollbar. The controls stay in place when the charts scroll.

- [x] Open the editor with **Shift+D** at 2560 × 1371 (200%). Select a start tile and build a 90° curve.
- [x] At 1280 × 720 (150%), drag the lower right corner to make the editor smaller. Scroll the charts with the mouse wheel. Click **Build**. The game charged £600 for the eight tiles in the [preview](Playtest/preview.png).
- [x] At 100% scale, reduce the game window from 1280 × 800 to 640 × 480 with the editor open. Check that the map, resize handle and **Build** button are still visible.

## PT-004 · Open Rail Design from the railway construction toolbar

The blue **Design** button (**Projektuj** in Polish) opens the editor next to the map.

- [x] Use only the mouse to open the railway construction toolbar and click **Design**.
- [x] Open the same editor with **Shift+D**.

## PT-005 · Make the curve selector easy to find

The old button showed only the current shape. The [**Straight / Curves** menu](Playtest/curves.png) lists the available shapes and angles.

- [x] Start a new design, click a clear tile and select a curve. Check the preview on the plan and the map before construction.
- [x] Build a [45° curve](Playtest/built.png) with the Polish controls and a [90° curve](Playtest/preview.png) with the English controls.

## Regression checks for PT-001 to PT-005

CTest passed all 108 tests in Debug and all 108 tests in Release. The interface checks used separate game configurations, virtual displays and copies of the test map.

## PT-006 · Show the built track on the map

Reproduced on `98d3e076eb` with a straight section and a 45° curve on level ground. After **Build**, the game charged the construction cost and changed the button to **Upgrade**. The [yellow design line](Playtest/built.png) still covered the track. Closing the editor revealed a [thin black and white line with square endpoints](Playtest/closed.png).

- [x] Keep the yellow preview for planned geometry. After a successful build, show the [finished track](Playtest/surface.png) while the editor is still open.
- [x] Draw rails, sleepers and ballast along straight sections and curves. Check that the track remains visible after closing the editor and [zooming in](Playtest/double-track.png).
- [x] Build a straight section, a 45° curve and a 90° curve. Check each section before and after **Build**, then save and reload the game.

The three tests ran at 1280 × 720 with the interface scale set to 150%. Each save opened in a separate process. The 1280 × 595 map area between the toolbars matched the image before saving in all three cases.

| Additional check | Result |
|---|---|
| Start a new design on a plateau at level 3 | **Auto level** selected level 3. An explicit setting of level 1 stayed at level 1 on the same tile. |
| Build a straight and a 90° curve, then change the radius from 5 to 6 | The editor kept the second leg selected. The [preview](Playtest/change.png) highlighted the changed curve. The straight remained visible. |
| Click **Undo**, **Redo** and **Upgrade** | The preview cleared, returned and cleared again. The new curve stayed visible. |
| Run `m2_alignment` and `m6_design` | The geometry checks cover the gauge and direction of the sleepers. The design checks cover retained sections after loading and after an edit to both tracks. |

## PT-007 · Match conventional track on the map

At maximum zoom, the [original curve](Playtest/approach-before.png) had wider, brighter rails and a different pixel size. The [updated view](Playtest/approach-after.png) uses the base railway pixel scale. The surface renderer projects the rail spacing, sleepers and ballast along the curve.

- [x] Match the rail spacing, steel, sleepers and ballast of the standard railway at the tangent points.
- [x] Inspect a straight, a 90° turn and parallel curves at multiple zoom levels, including the point where a conventional track continues past a curve.

## PT-008 · Follow the track with the railway fence

The conventional fence crossed the curve. The renderer now checks both sides of the boundary. It leaves space for the bend and keeps the fence on the far side of the straight. The [parallel tracks](Playtest/fenced-pair.png) share a perimeter. Turning off [full detail](Playtest/detail-off.png) hides both types of fence.

- [x] Follow the outside edges of surface track with posts and wires. Check the spacing and colours next to conventional track.
- [x] Keep fences clear of rails and the gap between adjacent tracks. Check the junction, both sides of a curve and the full detail setting.

### Repeat the surface checks

Run these commands from the build directory with the [M0 test tools](M0.md#build-and-repeat). The game opens with a locomotive and two coaches on a radius 5 curve. Click the locomotive to open its window. Use `curve.sav.split.sav` for the two 45° turns in the opposite direction.

```sh
sample=$(mktemp -d "$PWD/surface.XXXXXX")
./openttd_m0 m11-create "$sample/before.sav" "$sample/base.sav"
./openttd_m0 m6-surface "$sample/base.sav" "$sample/curve.sav"
./openttd -X -x -c "$sample/openttd.cfg" -s null -m null -g "$sample/curve.sav"
```

## PT-009 · Match the rail pixels at both ends of a curve

The [original joins](Playtest/curve-join.png) had a visible change in rail width and shade. The renderer now carries the centre line to the middle of the connecting tile edge. It shades the rail head across its width and draws the first fence section even when the end point belongs to the adjacent tile.

- [x] Inspect the [rails, sleepers and ballast at maximum zoom](Playtest/curve-tangents.png).
- [x] Check the [posts and wires on both sides](Playtest/curve-return.png) at a second zoom level.

## PT-010 · Prevent conventional track from overlapping a built curve

The [original 45° track](Playtest/curve-overlap.png) crossed an existing curve at the same height. A conventional rail command now checks the occupied tiles. A drag builds up to the obstruction and charges for the completed section.

- [x] Test both construction orders, all six single track orientations and a drag across the curve. Check the balance and the existing track after rejection.
- [x] Connect conventional approaches at both ends. Build a conventional track one level above a separate underground alignment.
- [x] Check the fences along the two approaches. Check parallel tracks after a radius change, a save and reload, and **Discard**.

## PT-011 · Bring the active window in front of Rail Design

The **A** shortcut used to activate the tool behind the editor. The editor now leaves space for the construction toolbar on opening when the screen has sufficient height.

- [x] Overlap the two windows. Press **A** and check the [active toolbar](Playtest/toolbar-front.png). Bring each window to the front with a click.
- [x] Repeat with the [train window](Playtest/train-front.png) and the editor.

## PT-012 · Run trains over a surface curve built in Rail Design

The [original train](Playtest/train-curve.png) reported “Cannot reach Fort Marhill Valley”. Level surface designs now use ordinary rail connections for routing, reservations and movement. Each vehicle follows the centre line of its own track on the screen.

- [x] Connect two stations with a single 90° curve. Attempt to add conventional track over the bend. Repeat with two 45° turns in the opposite direction.
- [x] Check the locomotive and both coaches on each trip. Save on the bend, reload, reach the second station and return to the first.
- [x] Check that the game rejects a change to an occupied curve. Load a test save with the earlier geometry-only layout and verify the restored track connections.

## PT-013 · Show the built curve in the train window

The [original train window](Playtest/train-curve.png) showed grass between the approaches. Each viewport now draws the surface track below the vehicle sprites at its own zoom level.

- [x] Compare the [main map and train window](Playtest/curve-service.png) with the editor closed and open.
- [x] Follow the train through the curve and check that the track stays visible as the view scrolls.

### Regression results for PT-009 to PT-013

CTest passed all 108 tests in Debug and all 108 in Release. The `m6_design` test includes both services. The train stopped at the first station on tick 214, at the second on tick 775 and at the first again on tick 1291 in both test layouts. The window checks used separate configurations at 1280 × 720 and 1400 × 800 with 150% interface scale.

## PT-014 · Keep the coaches steady through a curve

At 2× zoom the first coach moved 20 pixels horizontally from frame 491 to 492. It then moved back four pixels from frame 512 to 514. The sprite followed the curve, but its origin still changed with the direction of the underlying tile track.

The game now maps each movement step to a position on the curve. It projects that position before it rounds the screen coordinates. The [train window](Playtest/curve-follow.png) follows the same path. The eight standard sprite views use a common pivot when the vehicle turns. NewGRF vehicles keep their own sprite offsets.

The check used 941 frames per layout, from tick 250 through 1190. At each movement step it compared the screen centre of the locomotive and both coaches with the previous frame. Both services ran in both directions and reloaded a save on the curve.

| Layout at 2× zoom | Largest displacement before | Largest displacement after | Steps with a stationary or reversing sprite after |
|---|---:|---:|---:|
| [One 90° turn](Playtest/curve-release.png) | 20.88 px | 8.00 px | 0 |
| [Two 45° turns](Playtest/curve-coaches.png) | 13.42 px | 4.47 px | 0 |

## PT-015 · Keep the rails straight at the join

The renderer samples the two rail heads at the pixel positions of the conventional track. It continues the steel across the tile edge at each [connection to a straight](Playtest/curve-clear.png). The sleepers and ballast stop at the edge.

The `m6_design` regression renders both ends of each layout with OpenGFX at normal and maximum zoom. It checks the two rows of each rail head in eight columns on each side of the joint. The rows follow the 2:1 slope of the straight.

## PT-016 · Show reservations on curves

The renderer checks the reservation bit for each track and applies the same palette as the conventional railway. The fences keep their company colour. The [return trip](Playtest/curve-release.png) shows the section that the last coach has released.

The regression reserves the track at each end of the curve. It checks that the image changes and then compares the pixels with the original frame after hiding the reservation and after releasing it. Both comparisons match. The [free](Playtest/curve-clear.png) and [reserved](Playtest/curve-reserved.png) examples show the same view with all curve sections free or reserved.

## PT-017 · Align the fences at both ends of a curve

The [original view](Playtest/fence-before.png) shows a step in the wires where the straight track meets the curve. At the other end, the last two posts stand too close together and a column of wire is missing.

The renderer now places the foot of each post one column to the right and two rows above the projected ground point. This matches the flat OpenGFX fence. The renderer fits a whole number of fence panels between the [entry](Playtest/fence-entry.png) and the [exit](Playtest/fence-exit.png).

The `m6_design` regression waits for the train to reach the second station. It checks all three wires and the six pixels of each post on both sides of each joint. The test covers a 90° turn and two consecutive 45° turns at 1×, 2× and 4× zoom.

At the centre of each turn, the test compares the rail pixels with the fences visible and hidden. The renderer draws the steel last to keep both rails visible under the wire shadows.

## PT-018 · Run straight contact wires between the masts

The conversion tool now electrifies level surface curves in Rail Design. Each mast follows the track geometry. A straight wire connects each pair of suspension points. The maximum span is two tiles. The game reduces the spacing until the wire stays within one movement unit of the track centre at each sample.

The [sample game](Playtest/electric-curves.sav) shows [three passenger services](Playtest/electric-curves.png) in 1985. Each curve shares its end masts with the straight approaches.

| Curve | Diameter in tiles | Masts including both ends | Wire spans |
|---|---:|---:|---:|
| [Inner](Playtest/electric-inner.png) | 6 | 6 | 5 |
| Middle | 12 | 8 | 7 |
| Outer | 18 | 9 | 8 |

The `m6_design` regression checks the contact wire pixels on all three diameters. It removes and restores a single section, checks transparency and visibility, and verifies the track counts after a radius change and conversion back to conventional rail. A separate service reloads the game with an SH '30' on the curve and completes the return trip.
