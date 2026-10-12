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

For Phase 2 terrain boundaries and deterministic sampling:

```powershell
cl /nologo /std:c++17 /EHsc /W4 Tests\TerrainTests.cpp SimpleGame\World\Terrain.cpp /Fe:TerrainTests.exe
.\TerrainTests.exe
```

The game prototype uses `1`–`7` for biome, elevation, moisture, temperature,
resources, hazard and human-environment views. `+`/`-` zoom, WASD moves in screen directions, Shift moves faster, and
Page Up/Page Down jumps one macro-region diagonally. Thin pale lines mark macro
boundaries when zoomed out. These are debug views, not final world art.

For Phase 3 settlement placement, border ownership, spacing and reproducibility:

```powershell
cl /nologo /std:c++17 /EHsc /W4 Tests\CityPlacementTests.cpp SimpleGame\World\Terrain.cpp SimpleGame\World\CityPlacement.cpp /Fe:CityPlacementTests.exe
.\CityPlacementTests.exe
```

Press `8` for the CityScore heatmap. Red markers are cities and larger urban
settlements; yellow markers are smaller towns, villages and outposts. The
window title shows the site's flatness, water access, resource access,
transport potential and hazard penalties. Road-network centrality is not
available until Phase 4.

For the Phase 4 transport graph, terrain-aware routes, deterministic IDs and
chunk coverage:

```powershell
cl /nologo /std:c++17 /EHsc /W4 Tests\TransportTests.cpp SimpleGame\World\Terrain.cpp SimpleGame\World\CityPlacement.cpp SimpleGame\World\Transport.cpp /Fe:TransportTests.exe
.\TransportTests.exe
```

At zoom levels `0.0625` and below, the terrain view overlays roads. Gray is a
local road, amber is a highway, yellow is an interstate, and cyan is a
corporate expressway. Each macro region now generates the same incident road
links regardless of camera position. Shared links use identical stable IDs,
routes and chunk coverage; the debug view deduplicates them. Local minimum
connections and nearest-city gateways connect all 8-neighbor-adjacent occupied
macro regions. Sparse regions separated by empty macro regions still need a
higher-level backbone before continent-wide connectivity can be guaranteed.
