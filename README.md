# OpenTTD++

OpenTTD++ is an independent fork of [OpenTTD](https://github.com/OpenTTD/OpenTTD). We want to keep the familiar isometric map and tile-based building tools while giving players more freedom to design transport networks above and below ground.

**Early development.** You can edit railway geometry in plan and profile views, save a template and try it on another map. See the [development roadmap](docs/openttd-plus/01-Etapy.md) and [acceptance scenarios](docs/openttd-plus/08-Odbior.md) in Polish.

## Run a train over a curve

Build a 90° turn or two 45° turns on flat ground in **Rail design**. Use **Railroad Construction** to extend the track from the first free tile at each end. Connect a station to each approach and give the train orders for both stations.

| [Train window and main map](docs/openttd-plus/Playtest/curve-follow.png) | [Track released behind the train](docs/openttd-plus/Playtest/curve-release.png) |
|---|---|
| [![Train on the curve in both views](docs/openttd-plus/Playtest/curve-follow.png)](docs/openttd-plus/Playtest/curve-follow.png) | [![Coaches leave the curve on the return trip](docs/openttd-plus/Playtest/curve-release.png)](docs/openttd-plus/Playtest/curve-release.png) |

Each coach follows the centre line of the curve. The camera follows the locomotive on the same path. With track reservations visible, the game darkens each reserved section. The normal colours return when the train releases the section.

| Free track | The same curve with all sections reserved |
|---|---|
| [![Both joins with the conventional approaches](docs/openttd-plus/Playtest/curve-clear.png)](docs/openttd-plus/Playtest/curve-clear.png) | [![The reservation ends where the conventional track starts](docs/openttd-plus/Playtest/curve-reserved.png)](docs/openttd-plus/Playtest/curve-reserved.png) |

At maximum zoom, the three fence wires follow the straight track into the curve. The posts at each end line up with the posts on the approach.

| Entry to the curve | Exit from the curve |
|---|---|
| [![Fence at the start of the curve](docs/openttd-plus/Playtest/fence-entry.png)](docs/openttd-plus/Playtest/fence-entry.png) | [![Fence at the end of the curve](docs/openttd-plus/Playtest/fence-exit.png)](docs/openttd-plus/Playtest/fence-exit.png) |

A drag across the curve stops at the occupied track. Press **A** to [bring the construction toolbar forward](docs/openttd-plus/Playtest/toolbar-front.png). See the [sample game commands](docs/openttd-plus/Playtest.md#repeat-the-surface-checks) and [frame checks](docs/openttd-plus/Playtest.md#pt-014--keep-the-coaches-steady-through-a-curve).

## Electric trains on curves

Select **Electrified railway construction** and drag the conversion tool across the curve and its approaches. Include the stations and the depot. Each section of contact wire runs straight between two supports. On tighter curves the game places the masts closer together to keep the wire above the track.

[![Three SH '30' trains on curves with diameters of 6, 12 and 18 tiles](docs/openttd-plus/Playtest/electric-curves.png)](docs/openttd-plus/Playtest/electric-curves.png)

Open the [sample game](docs/openttd-plus/Playtest/electric-curves.sav) in OpenTTD++. From the inside out, the three 90° turns have diameters of **6, 12 and 18 tiles**. Each SH '30' runs between two stations with two coaches. See the [close-up of the inner curve](docs/openttd-plus/Playtest/electric-inner.png).

## First playtest · Build a curve

1. Open the railway construction toolbar. Click the blue **Design** button next to **Z-** or press **Shift+D**.
2. Click **New**, then click a clear tile on the map. **Auto level** sets the starting height from that tile.
3. Open **Straight / Curves** below the plan. Select **Curve 45°** or **Curve 90°**. Click **Radius** to make the curve wider. **Ctrl+click** decreases the radius.
4. Check the yellow preview and the price. Click **Build**. The map shows the finished surface track while the editor stays open.

Drag the lower right corner to resize the editor. Use the mouse wheel over the charts to scroll them. The controls stay in place.

| Select a curve at 1280 × 720, 150% scale | Preview a 90° curve after resizing |
|---|---|
| [![Railway toolbar and open shape menu](docs/openttd-plus/Playtest/curves.png)](docs/openttd-plus/Playtest/curves.png) | [![Quarter turn with a radius of five tiles and the Build button in view](docs/openttd-plus/Playtest/preview.png)](docs/openttd-plus/Playtest/preview.png) |

Click **Presets** once to try the double track below. Place it on level ground and click **Build**. Scroll over the map to see the rails, sleepers and ballast. If you change the radius, the editor highlights the proposed changes.

| Double track immediately after construction | The same curve at a closer zoom |
|---|---|
| [![Completed tracks with the design window open](docs/openttd-plus/Playtest/fenced-editor.png)](docs/openttd-plus/Playtest/fenced-editor.png) | [![Rails and sleepers on the straight sections and both curves](docs/openttd-plus/Playtest/fenced-pair.png)](docs/openttd-plus/Playtest/fenced-pair.png) |

The [start screen](docs/openttd-plus/Playtest/intro.png) shows both plus signs and the build identifier. See the [playtest results](docs/openttd-plus/Playtest.md) for PT-001 to PT-008.

## M6.1 · Main lines and level crossings

[Read the M6.1 verification report and connection graph decision](docs/openttd-plus/M6.1-report.md).

A road can cross an unsignalled straight section of a surface main line. The railway stays in the main line register. You can reload the game and complete the next stage. These two saves show the same double track at terrain level 3. The second stage is still reserved.

| First stage on the plateau | Same stage after road construction and reload |
|---|---|
| [![Two surface tracks at level 3](docs/openttd-plus/M6.1/plateau.png)](docs/openttd-plus/M6.1/plateau.png) | [![A road crosses both tracks](docs/openttd-plus/M6.1/road.png)](docs/openttd-plus/M6.1/road.png) |

**Design** and **Copy track** keep the position and height of parallel tracks. The editor reports incompatible profiles and spacing. A train longer than 12 tiles waits outside an underground stop. A through service can use both sectors until its last car clears the tunnel.

## M6 · Rail design

Press **Shift+D** to open the editor. Drag a point in the plan to change the length or curve radius. Drag it in the profile to change the height. Select one track to give it a separate grade. The map and the six charts follow the edit.

| Two tracks at the same level | Separate grades on the first two sections |
|---|---|
| [![Level double track with a quarter turn](docs/openttd-plus/M6/before.png)](docs/openttd-plus/M6/before.png) | [![Separate heights in the same project after two mouse drags](docs/openttd-plus/M6/split.png)](docs/openttd-plus/M6/split.png) |

[Run the M6 example](docs/openttd-plus/M6.md) to compare the cost, preview a wider template and upgrade a selected line. Use **Shift+M** and **Plan parallel track** to extend an existing main line through the investment manager.

## M5 · Investment projects

Press **Shift+P**, click **New** and mark the start, any intermediate points and the destination. Click **Calculate** to get one route and a quote. Use **Test run** to see where the train accelerates and brakes.

| Preview before construction | One of two stages complete |
|---|---|
| [![Train position and speed profile on the proposed route](docs/openttd-plus/M5/trip.png)](docs/openttd-plus/M5/trip.png) | [![Completed section in green and reserved section in blue](docs/openttd-plus/M5/stage.png)](docs/openttd-plus/M5/stage.png) |

[Run the M5 example](docs/openttd-plus/M5.md) to try the £11,700 tunnel project. The company pays £2,925 to reserve space. Each stage deducts its share of this payment from the amount due.

## M4 · Main lines

Press **Shift+M** and click **New section**. Set the number of tracks at each end, then click two tiles on the same axis. Check the price and click **Build**. The ground tracks use ordinary OpenTTD rail and path signals. **Ctrl** decreases a setting. A negative level puts parallel tracks in tunnels. Positive levels create elevated decks.

| Two tracks expand to eight | Four pairs of tunnels below the tracks |
|---|---|
| [![Surface turnouts and a passing loop](docs/openttd-plus/M4/fan.png)](docs/openttd-plus/M4/fan.png) | [![Four groups of two tracks selected below the surface](docs/openttd-plus/M4/tracks.png)](docs/openttd-plus/M4/tracks.png) |

[Run the M4 example](docs/openttd-plus/M4.md) to inspect the two decks on shared piers or follow the ship through an aqueduct and a drawbridge.

## M3 · An interchange under the town

Two trains approach from opposite ends of the tunnel. Each stops in its own half of a 12-tile platform. The metro crosses below them. The streets and buildings above the station stay in place.

| Before construction | Both levels in service |
|---|---|
| [![Two tracks crossing under the town](docs/openttd-plus/M3/before.png)](docs/openttd-plus/M3/before.png) | [![The railway and metro platforms below the same street](docs/openttd-plus/M3/crossing.png)](docs/openttd-plus/M3/crossing.png) |
| **Z = −1** · Trains 2 and 5 at sectors A and B | **Z = −2** · 24 passengers transfer to the metro |
| [![Two trains at the underground platform and both sectors occupied](docs/openttd-plus/M3/station.png)](docs/openttd-plus/M3/station.png) | [![Metro train at the interchange and the transfer counter at 24](docs/openttd-plus/M3/metro.png)](docs/openttd-plus/M3/metro.png) |

[Build and run the M3 example](docs/openttd-plus/M3.md). Press **Shift+U** and select the upper track to see the reservations. Go down one level and select the metro track to see both services. Click the diagram to centre the map on the interchange.

## Build your own line

Press **Shift+U** to open the [underground rail tool](docs/openttd-plus/M1.1.md). Build a straight track at Z = −1 and leave one flat, clear tile at sea level beyond each end. Select the track and click **Portals**. Connect both ends to surface rail. You can now [follow a train under the town](docs/openttd-plus/M1.2.md) and watch it return to the surface.

Select an empty track with portals and click **Geometry** to [add a grade and a turnout](docs/openttd-plus/M2.md). Select the route before the train reserves the track. The train slows down before the curve and keeps the speed limit until the last coach clears it.

For a station, start with a level track at least 17 tiles long. Click **Station** and select **Short turn** to let trains return through their entry portals. Build a second track at Z = −2 with its midpoint below the first station. Leave this track without portals. Click **Station**, then **+ Line**. Add an **Entrance** for local passengers. Passengers can transfer between levels even when all entrances are closed.

| M1.1 · Select a level | M1.2 · Follow a train | M2 · Select a turnout route |
|---|---|---|
| [![Track below the town](docs/openttd-plus/M1.1/z1.png)](docs/openttd-plus/M1.1/z1.png) | [![Train under the houses](docs/openttd-plus/M1.2/tunnel.png)](docs/openttd-plus/M1.2/tunnel.png) | [![Train on the diverging route](docs/openttd-plus/M2/turn.png)](docs/openttd-plus/M2/turn.png) |

## What we plan to build

- **Underground railways.** Connect stations with junctions and depots. Extend signalling to the whole network.
- **Smoother routes.** Choose wider curves and gentler gradients, combine parallel tracks with graded curves and keep classic tight corners where space is scarce.
- **Multi-level interchanges.** Add through tracks and more platform layouts. Carry several routes on shared bridge supports or build junctions on elevated roads.
- **Network management.** Name corridors, coordinate services and share infrastructure with other companies.

Longer-term plans include private traffic, walking and cycling, city growth shaped by public transport, and an optional day/night cycle. We also aim to load existing OpenTTD saves and support as much of the NewGRF ecosystem as possible.

## Project guide

- [OpenTTD++ design documents and implementation plan](docs/openttd-plus/README.md) (Polish)
- [M0 classic tunnel baseline and regression test](docs/openttd-plus/M0.md) (English)
- [Build instructions](COMPILING.md) (English)
- [Original OpenTTD README](README-original.md) (English)

We’re not accepting external contributions at this stage. See [Contributing](CONTRIBUTING.md) for the current policy.

## Credits and license

OpenTTD++ builds on the work of the [OpenTTD contributors](CREDITS.md). The project is distributed under the [GNU General Public License, version 2](COPYING.md). Some third-party components have their own licenses. See the [original licensing notes](README-original.md#30-licensing).
