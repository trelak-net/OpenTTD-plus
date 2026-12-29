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

Run these commands from the build directory with the [M0 test tools](M0.md#build-and-repeat). The example places a radius 5 curve and adds conventional rails at both ends. One straight continues past the bend.

```sh
sample=$(mktemp -d "$PWD/surface.XXXXXX")
./openttd_m0 m11-create "$sample/before.sav" "$sample/base.sav"
./openttd_m0 m6-surface "$sample/base.sav" "$sample/curve.sav"
./openttd -X -x -c "$sample/openttd.cfg" -s null -m null -g "$sample/curve.sav"
```

The `m6_design` test checks the fence on both sides of the conventional track before saving and after loading. It also checks that the original track and ground type stay intact. The Debug and Release runs each passed all 108 tests. The same map area matched pixel for pixel in both builds at four zoom levels.

## PT-009 · Match the rail pixels at both ends of a curve

At maximum zoom, the [joins between the curve and the straight sections](Playtest/curve-join.png) are still visible. The rails change width and shade at the joins. The fence also has uneven gaps along the bend.

- [ ] Inspect both joins pixel by pixel. Match the rail edges, spacing and shading to the straight track. Check the sleeper spacing and the ballast edges.
- [ ] Check the posts and wires on both sides of the curve at maximum zoom and at normal zoom.

## PT-010 · Prevent conventional track from overlapping a built curve

Build a surface curve in **Rail Design**. Then use **Railroad Construction** to lay a conventional track at 45° across the curve at the same height. The game accepts the track. In the [resulting layout](Playtest/curve-overlap.png), the rails overlap and a fence crosses the lower branch.

- [ ] Check both construction orders. Test a single tile and a drag across several tiles. Reject the conflicting section and leave the existing track intact. Check that the cost covers only the sections built.
- [ ] Check that a straight can still meet the end of a curve and that tracks with sufficient vertical clearance can pass above or below each other.
- [ ] Inspect the fences at both ends of the curve. Keep posts and wires clear of all rails.

## PT-011 · Bring the active window in front of Rail Design

Move **Rail Design** over part of **Railroad Construction**. Click the visible part of **Railroad Construction**. The toolbar becomes active, but **Rail Design** still covers its controls.

- [ ] Bring the active toolbar to the front and check that its controls respond to clicks in the area that was covered.
- [ ] Click **Rail Design** to bring it back to the front. Repeat with another overlapping window.

## PT-012 · Run trains over a surface curve built in Rail Design

The [train near Brindworth Falls South](Playtest/train-curve.png) reports “Cannot reach Fort Marhill Valley”. The main map shows a curve between the two station approaches. This layout also contains the overlapping track from PT-010.

- [ ] Connect two stations with conventional approaches and a single surface curve. Keep the curve as the only route between the stations. Repeat the test with the layout from PT-010.
- [ ] Give the train orders for both stations. Check that it finds the route, that the locomotive and all wagons follow the curve, and that the train arrives at each station.
- [ ] Save and reload the game. Check the return trip.

## PT-013 · Show the built curve in the train window

In the [same view](Playtest/train-curve.png), the main map on the right shows the curve. The train window on the left shows grass between the conventional tracks.

- [ ] Compare the same section in both views with **Rail Design** open and closed. Check the rails, sleepers and fences at both zoom levels shown in the screenshot.
- [ ] Follow the train through the curve. Check that the track stays visible under the train as the view scrolls.
