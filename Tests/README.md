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
