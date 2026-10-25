#include "CityDebugView.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <iostream>
#include <vector>

#include "ViewProjection.h"

namespace world
{
bool CityDebugView::Update(const CityGenerator& cities, WorldPosition focus,
    float pixelsPerMeter)
{
    const bool active = pixelsPerMeter <= 0.12f;
    const GridCoordinate center = GridAt(focus, kMacroRegionSize);
    constexpr int kVisibleRadius = 2;
    constexpr int kPreloadRadius = kVisibleRadius + 1;
    std::set<RegionKey> desired;
    if (active)
    {
        for (int dz = -kPreloadRadius; dz <= kPreloadRadius; ++dz)
        {
            for (int dx = -kPreloadRadius; dx <= kPreloadRadius; ++dx)
            {
                GridCoordinate coordinate;
                if (TryAdd(center.x, dx, coordinate.x)
                    && TryAdd(center.z, dz, coordinate.z))
                    desired.insert({ coordinate.x, coordinate.z });
            }
        }
    }
    bool changed = false;
    if (pending_.valid()
        && pending_.wait_for(std::chrono::seconds(0))
            == std::future_status::ready)
    {
        try
        {
            PendingRegion result = pending_.get();
            if (result.success && desired.count(pendingKey_) != 0)
            {
                regions_[pendingKey_] = std::move(result.anchors);
                changed = true;
            }
            else
                failedRegions_.insert(pendingKey_);
        }
        catch (const std::exception& error)
        {
            failedRegions_.insert(pendingKey_);
            std::cerr << "City region generation failed: "
                << error.what() << '\n';
        }
    }
    if (!active)
        return changed;
    for (auto region = regions_.begin(); region != regions_.end();)
    {
        if (desired.count(region->first) == 0)
        {
            region = regions_.erase(region);
            changed = true;
        }
        else
            ++region;
    }
    for (auto failed = failedRegions_.begin();
        failed != failedRegions_.end();)
    {
        if (desired.count(*failed) == 0)
            failed = failedRegions_.erase(failed);
        else
            ++failed;
    }
    if (pending_.valid())
        return changed;

    for (int radius = 0; radius <= kPreloadRadius; ++radius)
    {
        for (int dz = -radius; dz <= radius; ++dz)
        {
            for (int dx = -radius; dx <= radius; ++dx)
            {
                if ((std::max)(std::abs(dx), std::abs(dz)) != radius)
                    continue;
                GridCoordinate coordinate;
                if (!TryAdd(center.x, dx, coordinate.x)
                    || !TryAdd(center.z, dz, coordinate.z))
                    continue;
                const RegionKey key = { coordinate.x, coordinate.z };
                if (regions_.count(key) != 0
                    || failedRegions_.count(key) != 0)
                    continue;
                pendingKey_ = key;
                const CityGenerator* source = &cities;
                pending_ = std::async(std::launch::async,
                    [source, coordinate]()
                    {
                        PendingRegion result;
                        result.success = source->TryGenerateMacroRegion(
                            coordinate, result.anchors);
                        return result;
                    });
                return changed;
            }
        }
    }
    return changed;
}

void CityDebugView::Render(Renderer& renderer, WorldPosition focus,
    float pixelsPerMeter, int viewportSize, GroundOffset cameraOffset) const
{
    // City anchors are diagnostic markers, not constructed world Actors yet.
    if (pixelsPerMeter > 0.12f)
        return;

    const GridCoordinate center = GridAt(focus, kMacroRegionSize);
    for (std::int64_t dz = -2; dz <= 2; ++dz)
    {
        for (std::int64_t dx = -2; dx <= 2; ++dx)
        {
            GridCoordinate macro;
            if (!TryAdd(center.x, dx, macro.x)
                || !TryAdd(center.z, dz, macro.z))
                continue;
            const auto found = regions_.find({ macro.x, macro.z });
            if (found == regions_.end())
                continue;

            for (const CityAnchor& city : found->second)
            {
                // Nearby macro regions guarantee that the difference fits int64.
                const float localX = static_cast<float>(city.position.x - focus.x);
                const float localZ = static_cast<float>(city.position.z - focus.z);
                const ScreenPoint point = ProjectGround(localX, localZ, pixelsPerMeter, cameraOffset);
                const float markerSize = 9.0f + 2.0f * static_cast<float>(city.type);
                const float visibleLimit = 0.5f * viewportSize + markerSize;
                if (std::fabs(point.x) > visibleLimit
                    || std::fabs(point.y) > visibleLimit)
                    continue;
                const bool urban = city.type >= SettlementType::City;
                renderer.DrawSolidRect(point.x, point.y, 0.0f, markerSize,
                    urban ? 0.95f : 0.94f,
                    urban ? 0.17f : 0.75f,
                    urban ? 0.21f : 0.19f, 1.0f);
            }
        }
    }
}
}
