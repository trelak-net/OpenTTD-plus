# OpenTTD++

OpenTTD++ is an independent fork of [OpenTTD](https://github.com/OpenTTD/OpenTTD). We want to keep the familiar isometric map and tile-based building tools while giving players more freedom to design transport networks above and below ground.

**Project status: early development.** The features below describe our plans. The [development roadmap](docs/openttd-plus/01-Etapy.md) and [acceptance scenarios](docs/openttd-plus/08-Odbior.md) are written in Polish.

## Our first goal

Imagine a busy city street. One level below it, a regional train takes a turnout and stops at an underground platform. A metro train crosses beneath the station on a separate line. The street stays open, and the buildings above both lines remain in place.

We’re starting with the smallest part of that scene. Players should be able to build two independent tracks beneath the same street, switch between levels, save and reload the game, then remove either track without disturbing the other. The next step is to follow a train through a portal, along the underground track and back to the surface.

## What we plan to build

- **Underground railways.** Place signals, junctions, depots and stations inside tunnels. Run conventional trains underground or build a dedicated metro network.
- **Smoother routes.** Choose wider curves and gentler gradients, build up to eight parallel tracks at once and keep classic tight corners where space is scarce.
- **Multi-level interchanges.** Combine platforms, through tracks and surface entrances in one station. Carry several routes on shared bridge supports or build junctions on elevated roads.
- **Planning before construction.** Mark two points to propose a route, adjust its curves and elevation, then compare costs and estimated travel times. Plan while paused and build in stages as funds become available.
- **Network management.** Name corridors, reuse construction templates, coordinate services and share infrastructure with other companies.

Longer-term plans include private traffic, walking and cycling, city growth shaped by public transport, and an optional day/night cycle. We also aim to load existing OpenTTD saves and support as much of the NewGRF ecosystem as possible.

## Project guide

- [OpenTTD++ design documents and implementation plan](docs/openttd-plus/README.md) (Polish)
- [M0 classic tunnel baseline and regression test](docs/openttd-plus/M0.md) (English)
- [Build instructions](COMPILING.md) (English)
- [Original OpenTTD README](README-original.md) (English)

We’re not accepting external contributions at this stage. See [Contributing](CONTRIBUTING.md) for the current policy.

## Credits and license

OpenTTD++ builds on the work of the [OpenTTD contributors](CREDITS.md). The project is distributed under the [GNU General Public License, version 2](COPYING.md). Some third-party components have their own licenses. See the [original licensing notes](README-original.md#30-licensing).
