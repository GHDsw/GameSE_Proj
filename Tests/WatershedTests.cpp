#include "../SimpleGame/World/Continent.h"
#include "../SimpleGame/World/WatershedPreparation.h"
#include "../SimpleGame/World/WatershedSurface.h"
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
    }
    const auto surface = WatershedSurface::Build(std::make_shared<const PreparedWatershed>(recovered));
    check(surface && !surface->Reaches().empty(), "prepared continental data yields river geometry");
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
            check(whole.terraceHeights == low.terraceHeights, "season does not move terrace ground");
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
    if (argc > 2)
    {
        request.spacing = 1024;
        request.maximumYears = 12;
        const auto start = std::chrono::steady_clock::now();
        const auto snapshot = std::make_shared<const PreparedWatershed>(PrepareWatershed(request));
        const auto geometry = WatershedSurface::Build(snapshot);
        check(geometry && !geometry->Reaches().empty() && snapshot->cells.size() == 481 * 481, "default request prepares a usable world surface");
        std::cout << "Default grid: " << snapshot->cells.size() << " cells, " << snapshot->years << " years, converged "
            << snapshot->converged << ", " << (geometry ? geometry->Reaches().size() : 0) << " reaches, "
            << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " seconds\n";
    }
    std::filesystem::remove(file);
    std::filesystem::remove(cache);
    std::cout << "Watershed years " << generated.years << ", converged " << generated.converged << '\n';
    if (!failures) std::cout << "Watershed tests passed.\n";
    return failures != 0;
}
