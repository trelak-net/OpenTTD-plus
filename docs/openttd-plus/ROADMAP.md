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
| 5 | Curves on slopes | Build a 90° turn with a height change of one level. Run a train in both directions. Save and reload with part of the train on the slope. |
| 6 | Curved turnouts | Connect a branch to a curve. Send a train along each route and check conflicting reservations. |
| 7 | Railway tunnels | Follow a train between two portals under a street. Save and reload with part of the train in a portal. |
| 8 | Underground stations | Add a turnout and a level platform under the town. Check platform access and the return trip with two trains. |
| 9 | Bridges and viaducts | Build an elevated route over an existing line. Check both train movements and the transitions at each end. |

For each stage, record what the player can build, the regression results and the effect on existing saves. Include a sample game and a screenshot in the [README](../../README.md).

The [original design documents](README.md) and [prototype](https://github.com/trelak-net/OpenTTD-plus/tree/hallucinated-rejected-main) use a separate milestone sequence. Their F and T identifiers still refer to the original requirements and acceptance scenarios.
