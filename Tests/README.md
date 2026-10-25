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

## Current Phase 4 verification (transport v15)

Earlier notes above are historical. The runtime/world API is
`TransportGenerator::TryGenerateMacroRegion`; its explicit alias is
`TryGenerateConnectedMacroRegion`. The regional-only diagnostic is now named
`TryGenerateRegionalPlan` so it cannot be mistaken for a complete world.

City placement and regional MST/economic roads remain unchanged. Each regional
representative attaches to a separate logical routing junction. A fixed
32-by-32 macro-region backbone cell has one seed-jittered junction and shares
cardinal links with adjacent cells. Empty cells also provide these links.
Junctions are not cities, buildings, or population. Routes use the same
terrain-cost A*, bridge/ferry classification, and exact chunk coverage.

The backbone's coordinate graph is connected: any two cells have a finite
Manhattan path, including negative coordinates and clipped int64 world edges.
Each city's regional MST reaches its representative, which reaches the backbone.
This is a construction invariant, not an inference from finite survey windows.
Only requested corridors are materialized; the entire world is not precomputed.

Audits treat city and junction endpoints separately, verify complete incident
backbone links for every requested region, and detect deleted representative
attachments, malformed/duplicate junctions, duplicate local links, inconsistent
shared routes, surfaces, and chunks. City attachments are owned by the city
representative, not replicated by the junction's region.

Run from the repository root:

```powershell
.\Tests\VerifyPhase4.ps1 -Configuration Debug
.\Tests\VerifyPhase4.ps1 -Configuration Release
```

The script initializes Visual Studio, builds/runs seven test executables, runs
the three-trial planning benchmark, audits ten procedural windows across four
seeds, then builds and executes the OpenGL application. The project and tests
use C++17. The default toolset is v145; use `-PlatformToolset v143` on a compatible
older installation. `-SkipGame` omits the application build/run only.

Tests cover unchanged full-city snapshots, generation order, concurrent cold
and warm caches, cache eviction/return, both world-coordinate extremes,
co-located city/junction transfers, source failure, mountain road-class response,
and ferry classification without through freight rail. The explicit empty-cell
corridor from macro (0,0) to (384,0) and a negative-coordinate diagonal sea route
connect distant cities without inventing additional settlements.

The surveys observe 5,219 macro regions and 2,010 owned cities in overlapping
windows. Junctions do not affect city counts. Each survey requires every region
to have a complete backbone. Open-boundary disconnected observations remain
warnings, not proof of global isolation; structural errors fail the survey.
Global connectivity is established by the construction invariant plus explicit
materialized witness-path tests, not by ignoring boundary warnings.

Eight hidden-window OpenGL scenarios check zoom, adjacent movement, a real
city representative, a distant region, return travel, a backbone junction, and
a distant empty focus region. They wait for loading/auditing, require the
verified backbone-region count to match the loaded count, and check GL errors.
The captures are `phase4-frame.bmp`, `.regional.bmp`, `.backbone.bmp`, and
`.empty.bmp` beneath `.build/phase4/<Configuration>`.

Inspect another window after running the script:

```powershell
.\.build\phase4\Release\TransportSurvey.exe -11 13 8 7
.\.build\phase4\Release\TransportSurvey.exe -5 -5 11 11 42
```

Arguments are minimum macro X/Z, width, height, and optional world seed.
`TransportPlanningBenchmark.exe` measures three fresh generators at the default
representative, then repeats each with warm caches. Representative discovery
is outside the timed section. Cold/warm route identity is checked; there is no
machine-dependent timing assertion. Measurements are saved to `planning.log`.

City candidate probes occupy at most 8,192 fixed slots (one MiB of payload).
The other bounds remain 1,024 city regions, 32 plans, and 128 detailed routes.
See `Doc/PHASE4_STATUS.md` for completion evidence and the Phase 5 handoff.

## Phase 5 city layout and districts (not yet executed)

`CityLayoutTests.cpp` covers connected terrain-based growth, ring/footprint area,
coastal exclusion, center/gateway reachability, incoming-link order, concurrent
generation, mutation detection, failure preservation, and world-edge failure.
Version 2 adds connected district growth, full-mask assignment, district profiles,
center-role matching, all settlement grades, terrain-limited district counts,
and malformed district/profile detection. Fingerprints include district data.
Version 3 adds district-specific Collector/Local/Alley streets, shared junctions,
and simple bounded road-face blocks with explicit frontage and area. It checks
missing/duplicate faces, overlap, boundary/frontage/area/district/label validity,
street attributes, and fingerprints their data. Synthetic 7x7-land fixtures
compare 256m downtown blocks with 768m industrial blocks, repeat generation with
reordered inputs, and exclude water holes and narrow unclosed land.
Complex faces with spurs/holes remain unmaterialized.
Version 4 clips disjoint conservative buildable rectangles from orthogonal blocks,
reserving half the logical road width plus a 2m sidewalk. It subdivides road-facing
parcels by district and records entrance/access points. Tests cover exact arterial
and alley setbacks, concave notches, consumed narrow blocks, int64-limit precision,
input-order determinism, overlap, invalid frontage/entrance/parent and tampered
setbacks. Fingerprints include buildable regions and parcel data. Unfronted inner
land remains vacant.
Version 5 adds one set-back building per parcel, district-dependent uses, floors,
capacities, opening hours, entrance alignment, interior seeds, headquarters and
feasible rich/poor service reservations. Tests include reordered inputs,
missing/duplicate/out-of-lot buildings, invalid doors/hours, tallest-headquarters
and feasible contract-office requirements. A sparse fixture permits fewer uses.
Building metadata is fingerprinted. The building Actor is not part of CPU tests;
application compilation and visual checks remain the user's responsibility.
Version 6 adds a fallback one-cell service loop for otherwise unserved rich/poor
districts with a complete 2x2 land patch. Public spaces reserve overlapping parcels
before buildings, protecting feasible service-land counts. Large rich parks,
small poor parks and civic plazas have explicit road access. Tests cover fallback
geometry, park size differences, retained service capacity, repeated/reordered
reservations, overlap, access and orphan reservation mutations. Public spaces and
parcel reservation IDs are fingerprinted. Park/plaza Actors are not CPU-tested.
Read-only city diagnostics now summarize district generation stages, facilities,
public land and road reachability without changing generator version 6. A separate
access audit rejects off-road access points even on connected graphs. Tests cover
statistics, non-mutation, reordered data, missing-stage observations, disconnected
and off-road access, int64-limit precision and bounded report output. Runtime
report writing, F2 handling and the window title are not executed by CPU tests.
See `Doc/PHASE5_CHECKLIST.txt` for the user's integration/visual verification steps.
Version 7 protects connected district cores before competitive growth. Tests cover
input-order determinism, disjoint cores, preservation of other center seeds,
3x3-to-2x2-to-single-cell fallback, invalid owners/spans/extreme coordinates,
core audit mutations, corporate blocks/headquarters on ample land and explicit
headquarters fallback diagnostics. Fingerprints include core origin and span.
The stored version-6 report is a baseline, not evidence that version 7 passes.

Version 8 extends missing-loop fallback to all districts. Industrial/logistics
districts prefer a two-cell block on a complete 3x3 patch, then a one-cell block
on a 2x2 patch. Existing full-size loops retain their spacing. Tests cover those
fallback sizes, civic fallback, input reordering/repetition, downstream lots and
buildings, narrow corridors and foreign-district corners. The stored version-7
runtime report has zero structural issues and a corporate headquarters, but no
logistics blocks; it is not evidence that version 8 passes. Builds and test
execution remain with the user under the recorded verification preference.
Street-stage validation additionally rejects unsupported core spans and extreme
core origins before grid-alignment arithmetic or output mutation. Regression
cases are authored but not executed.
Presentation-only city view modes are CPU-tested for a three-state cycle and
mutually exclusive parcel/building layers. Normal buildings omit debug parcels;
parcel inspection omits buildings; district/road inspection also omits public
spaces. Mode switching does not change generator version 8. These tests do not
execute F3 input, Scene Graph rendering, culling, draw-call counts or window titles.

```powershell
.\Tests\VerifyPhase5.ps1 -Configuration Debug
.\Tests\VerifyPhase5.ps1 -Configuration Release
```

These commands build and execute the CPU tests only; build the application
normally in Visual Studio and press C to visit the representative city prototype.
Builds and execution normally remain with the user after Phase 4. On explicit
one-task delegation, Debug/Release Phase 5 CPU tests and x64 application builds
passed on 2026-10-25. Debug UI inspection covered C, the F3 cycle and zoomed
layers; see `Doc/PHASE5_VERIFICATION_2026-10-25.md` for limits and warning fixes.
Fractional-camera regressions passed in the final Debug/Release verification:
PlayerMovementTests now checks 4/8/16 zoom, direction changes, diagonal/running
input, stop/reset, chunk rebasing and int64-limit-local projection. It compares
per-frame projected motion to unquantized movement and checks player centering
and terrain/Actor alignment. VerifyPhase5.ps1 now also builds/runs this suite.
The earlier partial run is superseded by Doc/PHASE5_COMPLETION.md.
CityInspection CPU cases passed in both configurations. They cover stable
landmark ordering, one minimum-ID retail sample per district, read-only target
extraction, real lot road-access destinations, reordered inputs, empty/orphan
data and forward/backward wrap. F4/Shift+F4 UI events, focus arrival, minimum
zoom and yellow Actor markers require application verification separately.
The final default-representative integration case additionally requires zero
observations, complete access coverage, one headquarters, at least three contract
offices, all six inspection categories, source road-access destinations and a
matching fingerprint after input-link reordering. It prints representative metrics.
These final assertions passed in both configurations. They are specific to the default
representative, not a requirement for every terrain-limited settlement.

VerifyPhase5.ps1 preserves per-run city-build/city-tests/movement-build/movement-tests
logs and summary.json under .build/phase5/<configuration>/verification-*.
The latest verification-summary.json records running/passed/failed, stage, completed
checks, timestamps and Git metadata. A passed CPU receipt does not certify the
application, visual quality or Phase completion. See Doc/PHASE5_ACCEPTANCE.md.
Final verification of source revision ec64162 passed with a clean source tree.
Both CPU configurations produced fingerprint 6090510711547106494, 2963/2963
reachable buildings and 3/3 public spaces. Debug UI inspection visited all 13
facility stops; Release received a generation/navigation/layer smoke check.
The separate completion record combines this evidence; CPU receipts alone
remain CPU-only. Long-duration movement/FPS and collision/interiors are not certified.
See `Doc/PHASE5_STATUS.md` for expected colors, limitations and the next milestone.

## Phase 6 city variation (version 12)

Run VerifyPhase6.ps1 -Configuration Debug or Release. It reuses the maintained
city/movement regression runner but writes receipts and logs to .build/phase6.
New CPU cases compare controlled corporate/industrial metropolitan profiles and
a small town: neighborhood eligibility, density, block spacing, height limits,
building-use weights, existing-anchor selection, ID tie breaks, missing/invalid
candidates, generated invariants and deterministic regeneration. These cases are
authored but not executed. Version-8 Phase 5 receipts do not validate version 12.
Street fixtures explicitly use a medium-density City to keep their fixed-geometry
expectations meaningful rather than implicitly relying on default Outpost data.
F5 UI selection, real-world candidate availability and new layouts require user
application verification. See Doc/PHASE6_STATUS.md for the first-slice scope and gaps.

Comparison CPU cases cover all 11 building uses (exclusive residential/office/
industrial/other groups), cell area, mean/maximum floors, access and error counts,
empty-layout zero denominators and order-independent formatting. These additions
are not yet executed. Application verification should visit C and three F5 samples,
inspect .build/phase6/city_comparison.txt, repeat a city without duplicating its ID,
and use F2 to resave. Only successful structural audits enter the session history;
it retains at most four compact summaries, not four layouts or Actor scenes.

Version 10 replaces enum-prefix center selection with profile-scored role requests
bounded by settlement grade. City+ reserves a corporate center before optional
centers. Terrain can reduce the realized set. Connected district expansion uses
positive profile-derived speeds, including the protected-core initial cost; these
are preferences, not exact area quotas. Tests cover equal-grade role differences,
grade budgets, unique/deterministic requests, production industry, positive finite
weights at profile endpoints, realized-role membership and complete area accounting.
Comparison reports now include actual center counts and district cell-area shares,
including unknown/invalid references; empty and reordered data remain covered.
These new tests are not executed. Verify C and the three F5 categories on version 10,
checking both geometry/access audits and planning observations. Old reports do not
certify the new layout; road geometry is still orthogonal, not curved or rotated.

Version 11 merges disjoint groups of two or three original simple road faces.
Only homogeneous land districts and removable Local/Alley dividers are eligible.
Arterial/Collector and semantic anchor incident roads are protected. Rooted road
components now prevent redundant connectors, without assuming isolated loops
are rooted. Corporate/state grids stay ordered; industrial/freight pairs become
elongated rectangles; low-regularity neighborhoods prefer concave triples and
mixed rectangular pairs. Canonical boundaries and stable hashes order candidates.
Tests cover actual concave faces, area conservation, connectivity, protected roads,
rebuild/input-order determinism, parcels/buildings/access, corporate/state controls,
freight elongation, terrain holes and known/unknown shape statistics. Fixed-grid
fixtures explicitly set roadRegularity=1. The old four industrial blocks can merge
but must retain their large scale. These new cases have not been run.
Inspect version-11 C/F5 reports and F3 road/parcel views; compare rectangular,
concave and elongated counts. No diagonal/curved roads or Phase-6 completion is certified.

Version 12 reserves one contract office per available district before filling
any remaining quota in shared districts. HQ and the previously reserved income-band
clinics/retail remain protected. District use priority and building ID break ties.
AnalyzeCityContracts conservatively counts coverage without replacing any existing
retail, clinic or HQ. Feasible concentration is both an audit error and a Korean
planning observation; comparison reports show office count and occupied/eligible
district counts. Tests add three-district coverage, one/two-district fallback,
deliberately concentrated placement detection and comparison metadata, retaining
the existing service and order-determinism assertions. These tests are unexecuted.
The existing version-11 comparison files recorded three samples with zero errors/
observations and complete building road access, but do not validate version 12.
