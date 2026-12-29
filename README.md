<img src="docs/openttd-plus/images/openttd-plus.png" alt="OpenTTD++" width="96" align="right">

# OpenTTD++

OpenTTD++ is an independent fork of [OpenTTD](https://github.com/OpenTTD/OpenTTD). It uses the original isometric map and tile-based construction tools.

## Build a level curve

1. Open **Railroad Construction**. Select the arch between the four straight track buttons and **Autorail**.
2. Press and hold the left mouse button on flat ground. The white outline marks the start. Each blue outline marks a tile you can reach with at least one 90° curve.
3. Drag to a blue tile. For a horizontal drag on the screen, move the pointer to the upper or lower half of the tile. For a vertical drag, use the left or right half. Yellow rails show a clear route. If the rails turn red, try the other half.
4. Release the button to build or press **Esc** to cancel. Start each straight approach on the next free tile. You can build the curve with conventional or electric rail.

The blue tiles have the same distance from the start along both map axes. A drag from `(1, 1)` to `(3, 3)` gives a radius of two tiles. A drag to `(3, 2)` marks the destination in red.

| Available destinations | Invalid destination |
|---|---|
| [![Blue outlines in four directions from the white start tile](docs/openttd-plus/curves/guides.png)](docs/openttd-plus/curves/guides.png) | [![Red outline between two available destinations](docs/openttd-plus/curves/invalid.png)](docs/openttd-plus/curves/invalid.png) |

| Upper half | Lower half |
|---|---|
| [![Upward bend](docs/openttd-plus/curves/upper.png)](docs/openttd-plus/curves/upper.png) | [![Downward bend with the same endpoints](docs/openttd-plus/curves/lower.png)](docs/openttd-plus/curves/lower.png) |

**Demolition** removes the entire curve when you select any of its tiles. The game charges once for the curve. Wait for trains and reservations to clear. Straight approaches outside the selection stay in place.

| [Build the curve](docs/openttd-plus/curves/built.png) | [Demolish one tile](docs/openttd-plus/curves/cleared.png) |
|---|---|
| [![Curve with fences](docs/openttd-plus/curves/built.png)](docs/openttd-plus/curves/built.png) | [![One click removes the whole curve](docs/openttd-plus/curves/cleared.png)](docs/openttd-plus/curves/cleared.png) |

Open the [sample game](docs/openttd-plus/curves/curves.sav) to compare three turns with diameters of **6, 12 and 18 tiles**. The inner and outer tracks have straight contact wires between the masts. A diesel train runs on the middle track.

## Start the game

Use the [build instructions](COMPILING.md) to compile the game. Select **New Game** to generate a map or **Load Game** to open a save. The title screen, window caption and **About** window identify the build as OpenTTD++.

[![OpenTTD++ title screen](docs/openttd-plus/images/intro.png)](docs/openttd-plus/images/intro.png)

## Check the curves

With OpenGFX installed, run the preview, construction, demolition and train tests from the project directory.

```sh
cmake -S . -B build -DOPTION_RAIL_CURVE_TEST=ON
cmake --build build --target rail_curve_test
ctest --test-dir build -R '^rail_curves$' --output-on-failure
```

## Project guide

- [Previous prototype, screenshots and test maps](https://github.com/trelak-net/OpenTTD-plus/blob/hallucinated-rejected-main/README.md)
- [Original design documents](docs/openttd-plus/README.md) (Polish)
- [Original OpenTTD README](README-original.md) (English)

We’re not accepting external contributions at this stage. See [Contributing](CONTRIBUTING.md) for the current policy.

## Credits and license

OpenTTD++ builds on the work of the [OpenTTD contributors](CREDITS.md). The project is distributed under the [GNU General Public License, version 2](COPYING.md). Some third-party components have their own licenses. See the [original licensing notes](README-original.md#30-licensing).
