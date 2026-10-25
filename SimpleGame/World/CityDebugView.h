#pragma once

#include <cstddef>
#include <cstdint>
#include <future>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "CityPlacement.h"
#include "../Renderer.h"

namespace world
{
class CityDebugView
{
public:
    // Returns true when cached markers change and the scene needs a redraw.
    bool Update(const CityGenerator& cities, WorldPosition focus,
        float pixelsPerMeter);
    void Render(Renderer& renderer, WorldPosition focus,
        float pixelsPerMeter, int viewportSize, GroundOffset cameraOffset = {}) const;
    std::size_t CachedRegionCount() const { return regions_.size(); }
    bool IsLoading() const { return pending_.valid(); }

private:
    using RegionKey = std::pair<std::int64_t, std::int64_t>;
    struct PendingRegion
    {
        bool success = false;
        std::vector<CityAnchor> anchors;
    };

    std::map<RegionKey, std::vector<CityAnchor>> regions_;
    std::set<RegionKey> failedRegions_;
    std::future<PendingRegion> pending_;
    RegionKey pendingKey_;
};
}
