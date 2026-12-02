# World core tests

`WorldCoreTests.cpp` is a standalone C++17 console test, separate from the OpenGL project.
It checks all four coordinate levels at positive and negative edges and corners,
`int64` limits, floating-origin conversion, derived seeds, stable IDs, generation order,
and fixed quarter-view projection.

From a Visual Studio Developer PowerShell in the repository root:

```powershell
cl /nologo /std:c++17 /EHsc /W4 Tests\WorldCoreTests.cpp /Fe:WorldCoreTests.exe
.\WorldCoreTests.exe
```

The executable is intentionally not part of the game project.

## v3 environment

Run `Tests/VerifyV3Environment.ps1 -Configuration Debug` (or Release) from the repository root.
It compiles and runs the world, movement/viewport and environment CPU tests in `.build/v3-environment`.
These tests do not certify OpenGL visuals, hydrology completeness or urban buildability.
See `Doc/V3_ENVIRONMENT_STATUS.md` and `Doc/CONTROLS.txt` for scope and manual checks.

## v3 retained render cache

`Tests/VerifyV3RenderCache.ps1 -Configuration Release` (or Debug) runs the CPU suite,
builds into a unique folder, and checks actual OpenGL terrain upload reuse, window handoff,
framebuffer movement and display-mode invalidation. It writes a BMP and verification log.
The native executable also accepts `--verify-render-cache` and optional
`--verify-render-cache-image=<path.bmp>` for a previously built binary.

## H1a/H1b hydrology

`Tests/VerifyV3Environment.ps1 -Configuration Debug` (or Release) also runs HydrologyTests.
This checks finite-domain drainage, explicit terminals (including inland basins), flat handling,
potential lake storage, and a minimax oracle on 100 random small terrains.
Nested and multiway plateau fixtures also check depression storage and contracted flow graphs.
An independent inundation-component oracle checks hierarchy membership/counts at every ground
level in 100 small random terrains. The 512x512 fixture reports analysis plus validation time.
These tests do not certify real-world water balance, actual lake levels or game rendering.
See `Doc/V3_LAKE_TOPOLOGY_STATUS.md` for the remaining terminal-basin and integration limits.

## C0 continent fields

The same CPU script now includes ContinentTests, covering bounded continent layouts,
coast/height agreement, ocean collars, global-coordinate limits and deterministic cache eviction.
A whole-continent fixture is passed into BuildHydrology without searching for a coast during play.
The test writes `continent-map.bmp` beside its executable: left is a 3x3-slot overview,
right is one continent group. This is a sampled CPU diagnostic, not game LOD or final environment art.
See `Doc/V3_CONTINENT_STATUS.md` for runtime integration limits.

## H2a finite-event water balance

WaterBalanceTests covers rainfall partition, baseflow without double counting, external flow
through arid terrain, channel attenuation, nested fill/spill and uniform lake recession.
It checks 100 random water ledgers, plateau routing, climate coordinates and a continent fixture.
Both the full CPU suite and `-Tests WaterBalanceTests` can be used with Debug or Release.
This solver starts dry, routes a finite runoff event, then applies recession. It does not yet
simulate a resumable multi-year equilibrium or render the new water in the game.
See `Doc/V3_WATER_BALANCE_STATUS.md` for units, ordering and remaining H2b work.

## Distant DEM world verification

`Tests/VerifyV3Environment.ps1 -Configuration Release -Tests FarDemTests` (or Debug)
loads all three real regional DEM assets and checks 36 distant regions across four quadrants
and three seeds. Axis distances range from 534.528km to 34,209.792km in game space.
Reflecting each input DEM separately preserves the common patch span while checking its
influence on both continuous height and whole gameplay levels. Preview sampling is read-only;
generated cells, collision heights, seam movement and preparation order are checked together.
The report is `.build/v3-environment/<Configuration>/tests/FarDemTests/far-dem-report.txt`.
These checks validate transformed DEM use, not literal geographic placement or preservation
of every original ridge. No terrain generation or height rules are changed by this test.

## DEM conversion shape comparison

`Tools/CompareDemShape.ps1` writes aligned stage images and numeric reports for all three
regional DEM assets to `.build/dem-shape-comparison`. It reads the actual filtered expansion
template through PrepareDemTemplate, rather than reimplementing the filter in the diagnostic.
MacroTerrainTests covers a constant template, an interior impulse with known 9x9 mass,
and the production filter's clamped edge behavior. The comparison executable checks its
statistics against identity, affine, inverted and flat height fixtures before processing DEMs.
See `Doc/WUXIA_DEM_MODULES.md` for units, normalization and comparison limits.
