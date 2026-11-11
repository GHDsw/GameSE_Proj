#pragma once
#include "WaterBalance.h"
#include <filesystem>
#include <future>
#include <memory>

namespace world
{
struct WatershedRequest
{
    std::uint64_t seed = kWorldSeed;
    GridCoordinate slot{};
    std::int64_t spacing = 1024;
    unsigned maximumYears = 32;
    bool operator==(const WatershedRequest& other) const
    {
        return seed == other.seed && slot.x == other.slot.x && slot.z == other.slot.z
            && spacing == other.spacing && maximumYears == other.maximumYears;
    }
};
struct WatershedCell
{
    float ground = 0;
    float lowDepth = 0, highDepth = 0, lowFlow = 0, highFlow = 0;
    float aridity = 0, moisture = 0, rainfall = 0; // Rainfall normalized for terrain materials.
    HydrologyIndex receiver = kNoHydrologyCell;
};
struct PreparedWatershed
{
    WatershedRequest request;
    HydrologyStatus status = HydrologyStatus::InvalidInput;
    GridCoordinate origin{}; // Analysis lattice units.
    std::size_t side = 0;
    unsigned years = 0;
    bool converged = false, ocean = false, fromCache = false;
    std::vector<WatershedCell> cells;
};

PreparedWatershed PrepareWatershed(const WatershedRequest& request, const std::filesystem::path& cacheDirectory = {},
    const std::atomic_bool* cancel = nullptr);

// Call from one owner thread. Null means pending. Retain returned snapshots as needed.
class WatershedPreparation
{
public:
    explicit WatershedPreparation(std::filesystem::path cacheDirectory = {});
    ~WatershedPreparation();
    std::shared_ptr<const PreparedWatershed> Request(const WatershedRequest& request);
private:
    std::filesystem::path cacheDirectory_;
    WatershedRequest running_;
    std::shared_ptr<std::atomic_bool> cancel_;
    std::future<PreparedWatershed> worker_;
    std::shared_ptr<const PreparedWatershed> ready_;
};
}
