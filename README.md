# Test tools

Local tools used to test these pull requests. They are not part of any of them.

- [14634](https://github.com/organicmaps/organicmaps/pull/14634): lanes
- [14635](https://github.com/organicmaps/organicmaps/pull/14635): translucent lines
- [14636](https://github.com/organicmaps/organicmaps/pull/14636): ramp penalty
- [14637](https://github.com/organicmaps/organicmaps/pull/14637): second turn

Everything here runs on a desktop. It uses the real Organic Maps router and renderer, but the turn panel and the CarPlay
card are drawn copies. It does not replace a test on a phone or in a car.

## Files

| File | What it does |
|---|---|
| `run-tests.bat` | menu for Windows: choose a test, it builds and runs it |
| `main.cpp`, `drawing.hpp` | `lane-viewer`: drives prepared routes on the real map and shows the turn, lanes and next turn |
| `route_dump.cpp` | `lane_route_dump`: finds random routes past roads with `turn:lanes` |
| `lane_viewer.cmake` | adds both targets to an Organic Maps build without changing its sources |
| `check-routes.ps1` | builds all routes of a CSV file in parallel, one process per map |
| `line_probe.py` | adds timers and overlap counters for translucent lines to a scratch copy of the sources |
| `routes-90.csv`, `routes-600.csv` | start and finish points in 6 regions |
| `areas-5.csv` | areas with many translucent lines: 3 with ramps, a nature reserve, a military area |

## Quick start on Windows

Install what a Windows build of Organic Maps needs: Visual Studio with C++, CMake, Ninja, Python and Qt 6. Set `QT_PATH` to
the Qt folder, e.g. `C:\Qt\6.8.3\msvc2022_64`. Then double-click `run-tests.bat`, enter the folder of your checkout and choose:

| Choice | Checkout | Maps |
|---|---|---|
| 1 Lanes | [14634](https://github.com/organicmaps/organicmaps/pull/14634) | no |
| 2 Translucent lines | [14635](https://github.com/organicmaps/organicmaps/pull/14635) | no |
| 3 Ramp penalty | [14636](https://github.com/organicmaps/organicmaps/pull/14636) | no |
| 4 Second turn | [14637](https://github.com/organicmaps/organicmaps/pull/14637) | no |
| 5 Real routes, 6 Route viewer | 14634, or all four merged | yes, see below |

It builds from source into `build/release` of the checkout. It does not switch branches, and it downloads nothing.
`run-tests.bat <checkout> 1` runs one test without the menu. `OM_BUILD` sets another build folder, `OM_MAPS` the folder with maps.

## Unit tests on macOS and Linux

In a checkout of the pull request:

```
cmake --preset debug -DBUILD_DEV_SANDBOX=OFF
cmake --build --preset debug --target routing_tests drape_frontend_tests
ctest --preset debug -R routing_tests
ctest --preset drape-debug -R drape_frontend_tests
```

The last command needs OpenGL. See "Testing" in `docs/INSTALL.md` of Organic Maps for Linux without a display.

## Build by hand

1. Merge the four branches into one scratch checkout. The viewer needs `LaneInfo::isPreferred` from [14634](https://github.com/organicmaps/organicmaps/pull/14634).
2. Configure with `-DCMAKE_PROJECT_omim_INCLUDE=<path>/lane_viewer.cmake`.
3. Build the `lane-viewer` target.

Tested with MSVC and Qt 6.8.3 on Windows only.

## Maps

Australia_Sydney, Germany_Berlin, Netherlands_Utrecht_Utrecht, US_Maryland_Baltimore, US_Minnesota_Minneapolis, US_Nevada,
version 261110. Put them into `<user data>/261110/`.

## Look at a route

```
lane-viewer --resources=<repo>/data/ --user-data=<user data>/ --routes=routes-90.csv --images=<repo>/iphone/Maps/Resources/Images.xcassets
```

Click the route to jump there. The table lists all turns.

## Compare two versions of the routing code

```
.\check-routes.ps1 -Viewer <old>\lane-viewer.exe -Repo <repo> -Maps <maps>\261110 -Out old
.\check-routes.ps1 -Viewer <new>\lane-viewer.exe -Repo <repo> -Maps <maps>\261110 -Out new
```

Then compare `old\*.txt` with `new\*.txt`. A `turn` line has the coordinates, the arrow and the lanes. A `route` line has
the length and time. A `rejoin` line is a place where the route leaves a road on a ramp and comes back to the same road.

## Measure translucent lines

1. Run `python line_probe.py <copy>/libs/drape_frontend/line_shape.cpp <copy>/libs/drape_frontend/line_shape.hpp`.
   It changes these files, so use a scratch copy.
2. Build `lane-viewer` and run it with `--flash` and one route of `areas-5.csv`.
3. Read stderr. `PT` is the number of lines, segments and milliseconds. With `OM_OVERLAP=1`, `PZ` is the zoom, segments,
   segments which touch another line of the same color, and those of them which still blend twice.
   Don't use the times of a run with `OM_OVERLAP`.
