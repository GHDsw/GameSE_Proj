# World core tests

`WorldCoreTests.cpp` is a standalone C++17 console test, separate from the OpenGL project.
It checks all four coordinate levels at positive and negative edges and corners,
`int64` limits, floating-origin conversion, derived seeds, stable IDs, generation order,
and fixed quarter-view projection.
It also checks conservative viewport rejection for interior, exterior,
edge-touching, and long crossing quads.

From a Visual Studio Developer PowerShell in the repository root:

```powershell
cl /nologo /std:c++17 /EHsc /W4 Tests\WorldCoreTests.cpp /Fe:WorldCoreTests.exe
.\WorldCoreTests.exe
```

The executable is intentionally not part of the game project.

For continuous WASD input, normalized diagonal movement, running, zoom-scaled
speed, and delayed-frame clamping:

```powershell
cl /nologo /std:c++17 /EHsc /W4 Tests\PlayerMovementTests.cpp /Fe:PlayerMovementTests.exe
.\PlayerMovementTests.exe
```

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
cl /nologo /std:c++17 /EHsc /W4 Tests\TransportTests.cpp SimpleGame\World\Terrain.cpp SimpleGame\World\CityPlacement.cpp SimpleGame\World\Transport.cpp SimpleGame\World\TransportAudit.cpp /Fe:TransportTests.exe
.\TransportTests.exe
```

At zoom levels `0.0625` and below, the terrain view overlays roads. Gray is a
local road, amber is a highway, yellow is an interstate, and cyan is a
corporate expressway. Each macro region now generates the same incident road
links regardless of camera position. Shared links use identical stable IDs,
routes and chunk coverage; the debug view deduplicates them. Local minimum
connections and nearest-city gateways connect all 8-neighbor-adjacent occupied
macro regions. Bounded sparse-region links extend that graph through gaps.

Transport v3 adds a bounded backbone search through up to three empty macro
regions in four corridor directions. A city with no adjacent settlement can
also connect to the nearest city on the first populated outer ring. Road
classes now use different terrain-penalty scales when finding paths. A gap
beyond the configured search limit is intentionally left unconnected rather
than causing an unbounded scan. This is not a proof of continent-wide
connectivity.

Transport v4 labels every route segment as land, bridge, or ferry. Short ocean
crossings and rivers use pale bridge segments; longer ocean crossings use blue
ferry segments. A route containing a ferry is not eligible for through freight
rail. The span classification samples terrain every 1024 meters along each
route segment. It is a transport-plan/debug visualization, not yet a built
bridge model, dock, boat, or playable travel interaction. A* still chooses the
route, and searches beyond the bounded macro gap remain future work.

Transport v5 extends the sparse-city search to eight macro regions in all
eight compass directions. Both endpoints reproduce a directional gateway,
including when one endpoint has other nearby cities. The debug map retains
discovered links while the camera crosses empty regions and evicts them after
both ends are far away. `gatewaySearchExhausted` marks a populated macro region
whose search found no external gateway. It is a local warning, not a proof that
the city is globally isolated. The next version extends straight regional
corridors, while the off-axis search remains local.

Transport v6 adds a bounded regional corridor search through sixteen macro
regions in the eight compass directions. Routes that do not fit the detailed
4096-meter A* window are first planned at 16384-meter cells, then each short
section is replanned at the detailed resolution before surface and chunk
classification. Discovered regional links remain visible while crossing the
empty intervening regions. The off-axis outer-ring search remains limited to
eight macro regions, and longer or unaligned gaps may still report gateway
exhaustion. This is not yet continent-wide connectivity.

The transport audit merges a bounded set of generated macro-region snapshots
and checks shared IDs/data, city endpoints, refined route segments, surface
metadata, exact crossed-chunk coverage, local gateway exhaustion, and observed
connected components. An observed disconnected component can still connect
through uninspected regions when the audit boundary is open. The tests include
deliberately corrupted links and disconnected major cities.
The runtime transport overlay audits its cached nearby macro regions whenever
that cache changes, without copying route data. At transport-map zoom the
window title shows observed city/link/component and warning counts. A red
outline marks a city in a macro region whose bounded gateway search was
exhausted. An open audit boundary or disconnected observed component is not
proof of global isolation. The owning and non-owning audit inputs are compared
in tests.

Transport v7 searches 2:1 off-axis corridors out to the same sixteen-macro
regional boundary (eight corridor steps). Both endpoints generate the same
link even if one endpoint has another adjacent city. The audit also reports a
missing reciprocal link only when both endpoint-owning macro regions were
sampled. Arbitrary off-axis directions and gaps beyond the search boundary
remain unresolved; the local outer-ring fallback can still create a one-sided
link, which the audit now exposes when both owners are inspected.

The debug world map now keeps one macro-region ring beyond its visible city
and transport region windows. City placement, transport generation, and the
bounded transport audit each have at most one in-flight background task;
rendering reads only completed immutable results. This avoids doing
macro-region generation inside a display callback, while a rapid jump may
temporarily show terrain before city markers and roads finish loading. The
existing city, terrain, and transport tests exercise concurrent deterministic
generation; the UI cache lifecycle still needs an interactive check.

## Current Phase 4 verification (transport v14)

The earlier version notes above describe historical behavior. The current
generator builds MST/economic links inside each owning macro region and uses
symmetric city-pair rules for links between regions. Equal-distance pairs use
canonical city IDs. Redundant distant corridors are removed only when a city
inside the full diameter disk can bridge both ends within the eight-region
backbone range. Adjacent gateways remain available.

An upper plan now covers a fixed 32-by-32 macro-region tile. Every city's
incident MST/economic links are materialized from that shared plan. The
highest-grade, highest-population city is the tile's representative; stable
IDs break ties. Representatives connect adjacent occupied planning tiles.
A diagonal is omitted when one of its two corner tiles already provides
cardinal connections. A parent tile covers four-by-four planning tiles
(128-by-128 macro regions with the defaults). Its MST connects the occupied
child representatives across empty child tiles; only incident links are
materialized by each representative's owner. The two levels share a bounded
32-entry immutable topology cache, keyed by level and coordinates, separately
from the detailed route cache. Adaptive coarse-to-fine routing supports the
longer inter-plan roads while retaining fine surface and chunk metadata.
Parent representatives also connect adjacent occupied parent tiles, using the
same symmetric corner rule. Only the owning parent representative performs
this additional search; ordinary child representatives do not.
Parent construction requests representative-only child summaries, not every
child's complete MST. Summaries share the existing 32-entry cache budget.
An individual neighbor search retains at most eight summaries until its
corner checks finish, even if the global LRU evicts their entries meanwhile.

Tests include closed sparse layouts at offsets (19,11), (37,23), negative
coordinates, and a (63,47) ocean corridor. These layouts connect without
outside endpoints. Additional closed layouts test two empty planning tiles
between clusters, arbitrary directions up to (127,127), and negative parent
coordinates. Source failures in both levels preserve the caller's output;
retries, invalid parent dimensions, and an isolated-city query budget are tested.
The previously disconnected clusters at macro X=96/97 and 192/193 now connect
in a closed audit, as do negative parent boundaries and diagonal-only parents.
Four occupied corner parents retain four cardinal links, not redundant diagonals.
Entirely empty parent tiles can still disconnect more distant components;
a separate closed example at macro X=0 and 384 verifies that the audit reports
this limitation rather than accepting local gateways as proof.
This implementation does not yet prove infinite-world connectivity.

City siting memoizes up to 8,192 candidate probes in fixed hash slots (at most
one MiB of payload per generator). Collisions replace only cached values;
placement rules and generator versions are unchanged. Tests pin full-city
snapshots from four seeds before optimization, compare concurrent generation,
and return to an evicted region after a 48-by-48 region traversal.

Run the full verification from PowerShell at the repository root:

```powershell
.\Tests\VerifyPhase4.ps1 -Configuration Debug
.\Tests\VerifyPhase4.ps1 -Configuration Release
```

The script finds Visual Studio when needed, builds and runs all five test
executables plus the planning benchmark, audits ten procedural-world windows across four seeds, builds the
OpenGL application, and runs seven hidden-window loading/zoom/return scenarios,
including real child and parent representatives' long-distance roads.
The game checks OpenGL errors, cache completion, and structural audit issues,
then saves local, regional, and parent-gateway BMP frames. The default toolset is v145; use `-PlatformToolset v143`
when running with a compatible older installation. `-SkipGame` runs the CPU
tests and surveys only. Generated files stay under `.build/phase4`.

Survey windows total 5,219 macro-region observations; windows overlap. Each
survey reports owned cities, unique links, observed components, timing, cache
reuse, and detailed structural errors. An open boundary is reported explicitly;
disconnected observations across that boundary are warnings rather than proof
of global isolation. Gateway exhaustion and structural errors fail the survey.

To inspect another window after running the script:

```powershell
.\.build\phase4\Release\TransportSurvey.exe -11 13 8 7
.\.build\phase4\Release\TransportSurvey.exe -5 -5 11 11 42
```

Arguments are minimum macro X/Z, width, height, and an optional world seed.
See `Doc/PHASE4_STATUS.md` for measured results and remaining completion work.

`TransportPlanningBenchmark.exe` takes no arguments. It measures three fresh
generators at the default plan's representative, then immediately repeats each
query with warm caches. Representative discovery is outside the timed section.
The benchmark checks cold/warm route identity, not a timing threshold. New
generator versions may intentionally change the old v13 route fingerprint;
machine load must not make correctness tests flaky. The verification
script saves these measurements to `planning.log`. To compare implementations,
compile the same benchmark against each version and run sequentially with the
same configuration; do not compare overlapping Debug/Release verification runs.
