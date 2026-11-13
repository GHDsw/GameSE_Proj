#include "../SimpleGame/World/Continent.h"
#include "../SimpleGame/World/WatershedPreparation.h"
#include "../SimpleGame/World/WatershedSurface.h"
#include "../SimpleGame/World/CitySiteSurvey.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <thread>

int main(int argc, char** argv)
{
    using namespace world;
    int failures = 0;
    const auto check = [&](bool value, const char* message)
    {
        if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
    };
    WatershedRequest request;
    request.spacing = 4096;
    request.maximumYears = 4;
    WatershedRequest ocean = request;
    ContinentField field(request.seed);
    for (int x = 0; !field.Describe(request.slot).present && x < 30; ++x) ++request.slot.x;
    for (int x = 0; field.Describe(ocean.slot).present && x < 30; ++x) ++ocean.slot.x;
    const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto cache = std::filesystem::path(argc > 1 ? argv[1] : ".build") / ("watershed-test-" + std::to_string(nonce));
    const auto generated = PrepareWatershed(request, cache);
    check(generated.status == HydrologyStatus::Ready && !generated.ocean && !generated.fromCache
        && generated.cells.size() == 121 * 121, "continental preparation yields bounded CPU data");
    if (generated.status != HydrologyStatus::Ready || generated.ocean) return 1;
    const auto loaded = PrepareWatershed(request, cache);
    check(loaded.fromCache && loaded.cells.size() == generated.cells.size() && loaded.years == generated.years,
        "reopening a watershed restores the cached snapshot");
    if (loaded.cells.size() == generated.cells.size())
        for (std::size_t i = 0; i < generated.cells.size(); ++i)
            check(loaded.cells[i].highFlow == generated.cells[i].highFlow && loaded.cells[i].receiver == generated.cells[i].receiver,
                "cached drainage and flow are reproducible");
    const auto file = std::filesystem::directory_iterator(cache)->path();
    { std::ofstream corrupted(file, std::ios::binary | std::ios::trunc); corrupted << "incomplete"; }
    const auto recovered = PrepareWatershed(request, cache);
    check(recovered.status == HydrologyStatus::Ready && !recovered.fromCache, "truncated cache regenerates");
    check(PrepareWatershed(request, cache).fromCache, "recovery publishes a readable replacement");
    {
        std::fstream contents(file, std::ios::binary | std::ios::in | std::ios::out);
        contents.seekg(-1, std::ios::end);
        char last = 0;
        contents.get(last);
        contents.seekp(-1, std::ios::end);
        contents.put(static_cast<char>(last ^ 1));
    }
    check(!PrepareWatershed(request, cache).fromCache, "invalid checksum forces regeneration");
    const auto sea = PrepareWatershed(ocean, cache);
    check(sea.status == HydrologyStatus::Ready && sea.ocean && sea.cells.empty(), "empty ocean requires no analysis grid");
    auto oversized = request;
    oversized.spacing = 512;
    check(PrepareWatershed(oversized, cache).status == HydrologyStatus::BudgetExceeded, "analysis budget enforced before allocation");
    const std::atomic_bool canceled{true};
    check(PrepareWatershed(request, cache, &canceled).status == HydrologyStatus::Canceled, "canceled request cannot load a snapshot");
    {
        WatershedPreparation queue(cache);
        queue.Request(request);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        std::shared_ptr<const PreparedWatershed> latest;
        do
        {
            latest = queue.Request(ocean);
            if (!latest) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        } while (!latest && std::chrono::steady_clock::now() < deadline);
        check(latest && latest->request == ocean && latest->ocean, "superseded work never publishes the previous continent");
        check(latest && queue.Request(ocean) == latest, "repeated polling reuses the ready snapshot");
    }
    const auto surface = WatershedSurface::Build(std::make_shared<const PreparedWatershed>(recovered));
    check(surface && !surface->Reaches().empty(), "prepared continental data yields river geometry");
    if (surface && !surface->Reaches().empty())
    {
        const auto& reach = surface->Reaches()[surface->Reaches().size() / 2];
        WorldPosition center;
        const std::atomic_bool running{false};
        const auto sampler = [&](WorldPosition point, EnvironmentSample& sample)
        {
            WatershedSurfaceSample ground, west, east, north, south;
            if (!surface->TrySample(point, WaterSeason::High, ground)
                || !surface->TrySample({point.x - 4, point.z}, WaterSeason::High, west)
                || !surface->TrySample({point.x + 4, point.z}, WaterSeason::High, east)
                || !surface->TrySample({point.x, point.z - 4}, WaterSeason::High, north)
                || !surface->TrySample({point.x, point.z + 4}, WaterSeason::High, south)) return false;
            sample.height = ground.ground;
            sample.waterHeight = ground.waterHeight;
            sample.waterCoverage = ground.wetMargin >= 0 ? 1.0f : 0.0f;
            sample.slope = std::hypot(east.ground - west.ground, south.ground - north.ground) / 8;
            return true;
        };
        if (TryMove(surface->AnalysisOrigin(), std::llround((reach.x0 + reach.x1) / 2),
            std::llround((reach.z0 + reach.z1) / 2), center))
        {
            const auto survey = SurveyCitySites(center, sampler, running);
            check(survey.status == CitySurveyStatus::Ready && !survey.sites.empty(),
                "real watershed provides a buildable city site");
            for (const auto& site : survey.sites)
            {
                EnvironmentSample sample;
                check(sampler(site.center, sample) && sample.waterCoverage == 0, "watershed city centers stay dry");
            }
            std::cout << "Watershed city survey: " << survey.sites.size() << " sites, "
                << survey.connections.size() << " connections\n";
        }
    }
    {
        auto paired = std::make_shared<PreparedWatershed>(recovered);
        for (auto& cell : paired->cells)
        {
            cell.receiver = kNoHydrologyCell;
            cell.lowFlow = cell.highFlow = cell.lowDepth = cell.highDepth = 0;
        }
        const auto side = paired->side;
        HydrologyIndex main = kNoHydrologyCell;
        for (std::size_t z = 2; z + 2 < side && main == kNoHydrologyCell; ++z)
            for (std::size_t x = 2; x + 5 < side && main == kNoHydrologyCell; ++x)
            {
                bool inland = true;
                for (int dz = -1; dz <= 1; ++dz) for (int dx = 0; dx < 4; ++dx)
                    inland &= paired->cells[(z + dz) * side + x + dx].ground > 40;
                if (inland) main = static_cast<HydrologyIndex>(z * side + x);
            }
        check(main != kNoHydrologyCell, "parallel channel fixture has room on land");
        if (main != kNoHydrologyCell)
        {
            const auto parallel = main + static_cast<HydrologyIndex>(side);
            const auto tributary = main + 1 - static_cast<HydrologyIndex>(side);
            const auto connect = [&](HydrologyIndex from, HydrologyIndex to, float flow)
            {
                auto& cell = paired->cells[from];
                cell.receiver = to;
                cell.highFlow = flow;
                cell.lowFlow = flow * 0.5f;
            };
            for (HydrologyIndex i = 0; i < 3; ++i)
            {
                connect(main + i, main + i + 1, 1.8f);
                connect(parallel + i, parallel + i + 1, 0.3f);
            }
            connect(tributary, main + 1, 0.35f);
            const auto valleys = WatershedSurface::Build(paired);
            check(valleys && valleys->Reaches().size() == 4, "weak parallel branch removed while main and joining tributary remain");
            if (valleys)
                check(std::any_of(valleys->Reaches().begin(), valleys->Reaches().end(), [&](const auto& reach)
                { return reach.source == tributary && reach.receiver == main + 1; }), "tributary retains its confluence");
        }
    }
    if (surface)
    {
        bool sampledRiver = false;
        for (const auto& reach : surface->Reaches())
        {
            for (unsigned season = 0; season < 2; ++season)
                check(reach.startLevel[season] >= reach.endLevel[season], "no reach climbs downstream");
            WorldPosition middle;
            if (!TryMove(surface->AnalysisOrigin(), static_cast<std::int64_t>(std::round((reach.x0 + reach.x1) / 2 + reach.bendX)),
                static_cast<std::int64_t>(std::round((reach.z0 + reach.z1) / 2 + reach.bendZ)), middle)) continue;
            WatershedSurfaceSample wet, dry;
            if (!surface->TrySample(middle, WaterSeason::High, wet) || !surface->TrySample(middle, WaterSeason::Low, dry)
                || !wet.channel || wet.wetMargin <= 0) continue;
            sampledRiver = true;
            check(wet.ground == dry.ground && wet.waterHeight > wet.ground, "season keeps the channel bed and raises water above it");
            const WorldPosition corner{middle.x - FloorMod(middle.x, 16) - 16, middle.z - FloorMod(middle.z, 16) - 16};
            WatershedPatch whole, left, right, low;
            check(surface->TryBuildPatch(corner, 4, 4, WaterSeason::High, whole)
                && surface->TryBuildPatch(corner, 2, 4, WaterSeason::High, left)
                && surface->TryBuildPatch({corner.x + 32, corner.z}, 2, 4, WaterSeason::High, right)
                && surface->TryBuildPatch(corner, 4, 4, WaterSeason::Low, low), "render input builds for adjacent river patches");
            check(!whole.waterTriangles.empty() && whole.waterTriangles.size() == left.waterTriangles.size() + right.waterTriangles.size(),
                "a sub-terrace-width river survives clipping and split patches preserve geometry");
            check(whole.groundCells.size() == low.groundCells.size() && whole.walls.size() == left.walls.size() + right.walls.size(),
                "split patches own every ground wall exactly once");
            if (whole.groundCells.size() == low.groundCells.size())
                for (std::size_t i = 0; i < whole.groundCells.size(); ++i)
                {
                    const auto& material = whole.groundCells[i].sample;
                    check(material.height == low.groundCells[i].sample.height && std::fmod(material.height, 4.0f) == 0,
                        "season does not move four-metre terrace ground");
                    check(std::abs(material.rock + material.grass + material.soil - 1) < 1e-5f
                        && material.waterCoverage >= 0 && material.waterCoverage <= 1,
                        "terrain material weights stay normalized at river banks");
                }
            const auto boundary = [](const WatershedPatch& patch, float x)
            {
                std::vector<std::pair<float, float>> points;
                for (const auto& v : patch.waterTriangles)
                    if (std::abs(v.x - x) < 1e-5f) points.emplace_back(v.z, v.height);
                std::sort(points.begin(), points.end());
                points.erase(std::unique(points.begin(), points.end(), [](const auto& a, const auto& b)
                { return std::abs(a.first - b.first) < 1e-4f && std::abs(a.second - b.second) < 1e-4f; }), points.end());
                return points;
            };
            const auto a = boundary(left, 32), b = boundary(right, 0);
            check(!a.empty() && a.size() == b.size(), "water boundary exists on both sides of a patch seam");
            if (a.size() == b.size())
                for (std::size_t i = 0; i < a.size(); ++i)
                    check(std::abs(a[i].first - b[i].first) < 1e-4f && std::abs(a[i].second - b[i].second) < 1e-4f,
                        "neighboring patches agree on water seam coordinates and height");
            WatershedPatch invalid;
            check(!surface->TryBuildPatch(corner, 33, 4, WaterSeason::High, invalid)
                && !surface->TryBuildPatch(corner, 4, 4, WaterSeason::High, invalid, &canceled), "mesh budgets and cancellation enforced");
            break;
        }
        check(sampledRiver, "at least one mapped reach produces a wet carved channel");
    }
    {
        const auto oceanSurface = WatershedSurface::Build(std::make_shared<const PreparedWatershed>(sea));
        WorldPosition point;
        const auto descriptor = field.Describe(ocean.slot);
        check(oceanSurface && descriptor.TryCenter(point), "ocean surface available without a land grid");
        point.x -= FloorMod(point.x, 16);
        point.z -= FloorMod(point.z, 16);
        WatershedPatch patch;
        check(oceanSurface && oceanSurface->TryBuildPatch(point, 8, 8, WaterSeason::High, patch)
            && patch.waterTriangles.size() == 8 * 8 * 6 && patch.walls.empty(),
            "full flat ocean tiles use two water triangles per cell");
        for (std::size_t i = 0; i + 2 < patch.waterTriangles.size(); i += 3)
        {
            const auto& a = patch.waterTriangles[i];
            const auto& b = patch.waterTriangles[i + 1];
            const auto& c = patch.waterTriangles[i + 2];
            check(a.height == 0 && b.height == 0 && c.height == 0
                && (b.z - a.z) * (c.x - a.x) - (b.x - a.x) * (c.z - a.z) > 0,
                "ocean triangles sit at sea level and face up");
        }
    }
    if (argc > 2)
    {
        request.spacing = 1024;
        request.maximumYears = WatershedRequest{}.maximumYears;
        const auto start = std::chrono::steady_clock::now();
        const auto snapshot = std::make_shared<const PreparedWatershed>(PrepareWatershed(request));
        const auto geometry = WatershedSurface::Build(snapshot);
        check(geometry && !geometry->Reaches().empty() && snapshot->cells.size() == 481 * 481, "default request prepares a usable world surface");
        std::cout << "Default grid: " << snapshot->cells.size() << " cells, " << snapshot->years << " years, converged "
            << snapshot->converged << ", " << (geometry ? geometry->Reaches().size() : 0) << " reaches, "
            << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " seconds\n";
        if (geometry && !geometry->Reaches().empty())
        {
            float narrow = 1000, wide = 0;
            for (const auto& reach : geometry->Reaches())
            {
                narrow = (std::min)(narrow, reach.startValley);
                wide = (std::max)(wide, reach.startValley);
            }
            check(narrow < 200 && wide > 400, "same continent contains narrow and broad valley cross sections");
            std::cout << "Valley half-widths: " << narrow << " to " << wide << " m\n";
            const WorldPosition bank{-13174, -43520};
            const WorldPosition midstream{-13254, -43520};
            WatershedSurfaceSample bed, nearBank, farBank;
            check(geometry->TrySample(midstream, WaterSeason::High, bed) && bed.wetMargin > 0
                && bed.waterHeight - bed.ground < 2.5f
                && geometry->TrySample(bank, WaterSeason::High, nearBank) && nearBank.wetMargin < 0
                && geometry->TrySample({midstream.x + 160, midstream.z}, WaterSeason::High, farBank)
                && farBank.wetMargin < 0 && std::abs(farBank.ground - nearBank.ground) < 3,
                "default showcase has a wet channel and a broad dry valley floor");
            std::cout << "Showcase cross-section: bed " << bed.ground << ", 80 m bank " << nearBank.ground
                << ", 160 m bank " << farBank.ground << " m\n";
            const auto& reach = geometry->Reaches()[geometry->Reaches().size() / 2];
            WorldPosition corner;
            if (TryMove(geometry->AnalysisOrigin(), static_cast<std::int64_t>((reach.x0 + reach.x1) / 2) - 256,
                static_cast<std::int64_t>((reach.z0 + reach.z1) / 2) - 256, corner))
            {
                corner.x -= FloorMod(corner.x, 16);
                corner.z -= FloorMod(corner.z, 16);
                WatershedPatch patch;
                const auto patchStart = std::chrono::steady_clock::now();
                check(geometry->TryBuildPatch(corner, 32, 32, WaterSeason::High, patch), "default watershed creates a 512-metre patch");
                std::cout << "Patch: " << patch.groundCells.size() << " ground cells, " << patch.walls.size()
                    << " walls, " << patch.waterTriangles.size() / 3 << " water triangles, "
                    << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - patchStart).count() << " ms\n";
            }
        }
    }
    std::filesystem::remove(file);
    std::filesystem::remove(cache);
    std::cout << "Watershed years " << generated.years << ", converged " << generated.converged << '\n';
    if (!failures) std::cout << "Watershed tests passed.\n";
    return failures != 0;
}
