# OpenTTD++ roadmap

Build each route with the tools on the railway toolbar. Check the preview on the map, then drag to build. For parallel lines, build one track at a time with the same tool.

## Available on main

| Stage | Feature | In the game |
|---|---|---|
| 1 | Level rail curves | Drag to build 45°, 90°, 135° and 180° turns or S-curves. The tool highlights reachable tiles. Demolition removes the selected curve. |
| 2 | Parallel rail curves | Build concentric turns and offset S-curves. Two routes on opposite halves of a tile have separate reservations. [Sample game](curves/parallel.sav) |
| 3 | Monorail and maglev | Use all five shapes on conventional rail, electric rail, monorail and maglev. [Sample game](curves/modern.sav) |
| 4 | Track clearance | The preview and construction command check the gap to nearby tracks. All four rail types use the same minimum distance. [Examples and test maps](curves/clearance/README.md) |

## Next steps

| Stage | Feature | First playable check |
|---|---|---|
| 5.1 | Straight gradients | Build five tiles uphill at 1:8. Save and reload at a rise of 5/8 of a level. Extend the track by three tiles to reach the next level. Repeat downhill. |
| 5.2 | Curves on slopes | Build a 90° turn with a height change of one level. Run a train in both directions. Save and reload with part of the train on the slope. |
| 6 | Curved turnouts | Connect a branch to a curve. Send a train along each route and check conflicting reservations. |
| 7 | Railway tunnels | Follow a train between two portals under a street. Save and reload with part of the train in a portal. |
| 8 | Underground stations | Add a turnout and a level platform under the town. Check platform access and the return trip with two trains. |
| 9 | Bridges and viaducts | Build an elevated route over an existing line. Check both train movements and the transitions at each end. |

### Stage 5.1 · Proposed controls

[![Toolbar concept with the gradient menu and a five-tile preview](images/straight-gradients.png)](images/straight-gradients.png)

*Interaction study for discussion. The screenshot shows a mock-up.*

1. Select the ramp beside the curve tool to reuse the last gradient. The proposed initial setting is **Uphill 1:8**. Open the arrow menu to select **Uphill** or **Downhill** and a ratio in one click. Select **Level** to keep the current track height.
2. Start at the end of a track and drag in a straight line. The selected direction applies from the start of the drag. At 1:8, each eight tiles change the height by one level.
3. Use blue outlines to find whole levels. Intermediate tiles are valid endpoints. Show the length, gradient, start and end heights and cost beside the pointer. Use yellow for a valid route and red for an obstruction.
4. Release to build or press **Esc** to cancel. Continue at the exact end height. For example, after five tiles at 1:8, the next whole level is three tiles away.

The mock-up illustrates one direction on the map. The construction cost and obstruction checks belong to the game. See [F04](03-Mapa.md) and [T07](08-Odbior.md) for the original gradient and save requirements.

## Verification

For each stage, record what the player can build, the regression results and the effect on existing saves. Include a sample game and a screenshot in the [README](../../README.md).

The [original design documents](README.md) and [prototype](https://github.com/trelak-net/OpenTTD-plus/tree/hallucinated-rejected-main) use a separate milestone sequence. Their F and T identifiers still refer to the original requirements and acceptance scenarios.
