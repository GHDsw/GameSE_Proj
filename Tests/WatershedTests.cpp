#include "../SimpleGame/World/Continent.h"
#include "../SimpleGame/World/WatershedPreparation.h"
#include <chrono>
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
    std::filesystem::remove(file);
    std::filesystem::remove(cache);
    std::cout << "Watershed years " << generated.years << ", converged " << generated.converged << '\n';
    if (!failures) std::cout << "Watershed tests passed.\n";
    return failures != 0;
}
