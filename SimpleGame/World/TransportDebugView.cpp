#include "stdafx.h"

#include "TransportDebugView.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <iostream>
#include <set>
#include <utility>
#include <vector>

#include "ViewProjection.h"

namespace world
{
bool TransportDebugView::Update(const TransportGenerator& generator,
    WorldPosition focus, float pixelsPerMeter)
{
    const bool active = pixelsPerMeter <= 0.12f;
    const GridCoordinate center = GridAt(focus, kMacroRegionSize);
    const int visibleRadius = pixelsPerMeter <= 0.015625f ? 2 : 1;
    const int preloadRadius = visibleRadius + 1;
    bool changed = false;
    bool regionsChanged = false;
    std::set<RegionKey> desired;
    if (active)
    {
        for (int dz = -preloadRadius; dz <= preloadRadius; ++dz)
        {
            for (int dx = -preloadRadius; dx <= preloadRadius; ++dx)
            {
                GridCoordinate coordinate;
                if (TryAdd(center.x, dx, coordinate.x)
                    && TryAdd(center.z, dz, coordinate.z))
                    desired.insert({ coordinate.x, coordinate.z });
            }
        }
    }

    if (pending_.valid()
        && pending_.wait_for(std::chrono::seconds(0))
            == std::future_status::ready)
    {
        try
        {
            PendingRegion result = pending_.get();
            if (result.success && desired.count(pendingKey_) != 0)
            {
                std::shared_ptr<const TransportNetwork> network =
                    std::make_shared<TransportNetwork>(std::move(result.network));
                if (!network->settlements.empty())
                {
                    const std::size_t ownedCities =
                        static_cast<std::size_t>(std::count_if(
                            network->settlements.begin(),
                            network->settlements.end(),
                            [this](const CityAnchor& city)
                            {
                                const GridCoordinate owner = GridAt(
                                    city.position, kMacroRegionSize);
                                return RegionKey{ owner.x, owner.z }
                                    == pendingKey_;
                            }));
                    std::size_t segmentCount = 0;
                    for (const TransportLink& link : network->links)
                        segmentCount += link.routeSurfaces.size();
                    std::cout << "Transport region " << pendingKey_.first
                        << ',' << pendingKey_.second << " | generation "
                        << result.generationMilliseconds << " ms | cities "
                        << ownedCities << " | links "
                        << network->links.size() << " | segments "
                        << segmentCount << " | city lookup "
                        << result.stats.cityLookupMilliseconds << " ms ("
                        << result.stats.cityRegionQueries << " regions)"
                        << " | topology "
                        << result.stats.topologyMilliseconds << " ms"
                        << " | gateways "
                        << result.stats.gatewayMilliseconds << " ms"
                        << " | routes "
                        << result.stats.routeMilliseconds << " ms ("
                        << result.stats.routeCacheHits << " cached, "
                        << result.stats.routeComputations << " computed)"
                        << " | planning " << result.stats.planningMilliseconds
                        << " ms (" << result.stats.planningCacheHits
                        << " cached plans)\n";
                }
                for (std::size_t i = 0; i < network->links.size(); ++i)
                {
                    const auto& link = network->links[i];
                    if (link.route.empty() || knownLinks_.count(link.id) != 0)
                        continue;
                    KnownLink known;
                    known.network = network;
                    known.index = i;
                    known.minimum = known.maximum = GridAt(link.route.front(),
                        kMacroRegionSize);
                    for (WorldPosition position : link.route)
                    {
                        const auto owner = GridAt(position, kMacroRegionSize);
                        known.minimum.x = (std::min)(known.minimum.x, owner.x);
                        known.minimum.z = (std::min)(known.minimum.z, owner.z);
                        known.maximum.x = (std::max)(known.maximum.x, owner.x);
                        known.maximum.z = (std::max)(known.maximum.z, owner.z);
                    }
                    knownLinks_.emplace(link.id, std::move(known));
                }
                regions_[pendingKey_] = std::move(network);
                regionsChanged = true;
                changed = true;
            }
            else if (!result.success)
                failedRegions_.insert(pendingKey_);
        }
        catch (const std::exception& error)
        {
            failedRegions_.insert(pendingKey_);
            std::cerr << "Transport region generation failed: "
                << error.what() << '\n';
        }
    }

    if (auditPending_.valid()
        && auditPending_.wait_for(std::chrono::seconds(0))
            == std::future_status::ready)
    {
        try
        {
            audit_ = auditPending_.get();
            ++auditRevision_;
            changed = true;
        }
        catch (const std::exception& error)
        {
            std::cerr << "Transport audit failed: " << error.what() << '\n';
        }
    }
    if (!active)
        return changed;

    for (auto region = regions_.begin(); region != regions_.end();)
    {
        if (desired.count(region->first) == 0)
        {
            region = regions_.erase(region);
            regionsChanged = true;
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
    auditDirty_ = auditDirty_ || regionsChanged;

    if (auditDirty_ && !auditPending_.valid())
    {
        std::vector<std::pair<GridCoordinate,
            std::shared_ptr<const TransportNetwork>>> snapshots;
        snapshots.reserve(regions_.size());
        for (const auto& region : regions_)
            snapshots.push_back({ { region.first.first, region.first.second },
                region.second });
        auditPending_ = std::async(std::launch::async,
            [snapshots = std::move(snapshots)]()
            {
                std::vector<TransportRegionView> views;
                views.reserve(snapshots.size());
                for (const auto& snapshot : snapshots)
                    views.push_back({ snapshot.first, snapshot.second.get() });
                return AuditTransportRegions(views);
            });
        auditDirty_ = false;
    }

    if (pending_.valid())
        return changed;
    for (int radius = 0; radius <= preloadRadius; ++radius)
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
                const TransportGenerator* source = &generator;
                pending_ = std::async(std::launch::async,
                    [source, coordinate]()
                    {
                        PendingRegion result;
                        const auto start = std::chrono::steady_clock::now();
                        result.success = source->TryGenerateMacroRegion(
                            coordinate, result.network, &result.stats);
                        result.generationMilliseconds =
                            std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - start)
                                .count();
                        return result;
                    });
                return changed;
            }
        }
    }
    return changed;
}

void TransportDebugView::Render(Renderer& renderer, WorldPosition focus,
    float pixelsPerMeter, int viewportSize, GroundOffset cameraOffset)
{
    if (pixelsPerMeter > 0.12f)
        return;
    const GridCoordinate center = GridAt(focus, kMacroRegionSize);

    // Retain a discovered long corridor while crossing its interior, even
    // when both endpoints are far away from the camera.
    constexpr double kKnownLinkReachMacroRegions = 18.0;
    for (auto known = knownLinks_.begin(); known != knownLinks_.end();)
    {
        const TransportLink& link =
            known->second.network->links[known->second.index];
        const KnownLink& bounds = known->second;
        const bool outside = static_cast<double>(center.x)
                < static_cast<double>(bounds.minimum.x) - kKnownLinkReachMacroRegions
            || static_cast<double>(center.x)
                > static_cast<double>(bounds.maximum.x) + kKnownLinkReachMacroRegions
            || static_cast<double>(center.z)
                < static_cast<double>(bounds.minimum.z) - kKnownLinkReachMacroRegions
            || static_cast<double>(center.z)
                > static_cast<double>(bounds.maximum.z) + kKnownLinkReachMacroRegions;
        if (link.route.empty()
            || outside)
            known = knownLinks_.erase(known);
        else
            ++known;
    }
    for (const auto& known : knownLinks_)
    {
        const TransportLink& link =
            known.second.network->links[known.second.index];
        float red = 0.57f;
        float green = 0.59f;
        float blue = 0.62f;
        float width = 1.5f;
        if (link.roadClass == RoadClass::Highway)
        {
            red = 0.86f; green = 0.67f; blue = 0.34f; width = 2.0f;
        }
        else if (link.roadClass == RoadClass::Interstate)
        {
            red = 0.94f; green = 0.85f; blue = 0.49f; width = 2.7f;
        }
        else if (link.roadClass == RoadClass::CorporateExpressway)
        {
            red = 0.25f; green = 0.91f; blue = 0.94f; width = 3.0f;
        }
        for (std::size_t i = 1; i < link.route.size(); ++i)
        {
            float segmentRed = red;
            float segmentGreen = green;
            float segmentBlue = blue;
            if (i - 1 < link.routeSurfaces.size())
            {
                if (link.routeSurfaces[i - 1] == RouteSurface::Bridge)
                {
                    segmentRed = 0.72f;
                    segmentGreen = 0.86f;
                    segmentBlue = 0.96f;
                }
                else if (link.routeSurfaces[i - 1] == RouteSurface::Ferry)
                {
                    segmentRed = 0.17f;
                    segmentGreen = 0.46f;
                    segmentBlue = 0.92f;
                }
            }
            const WorldPosition a = link.route[i - 1];
            const WorldPosition b = link.route[i];
            const ScreenPoint from = ProjectGround(
                static_cast<float>(static_cast<double>(a.x) - focus.x),
                static_cast<float>(static_cast<double>(a.z) - focus.z),
                pixelsPerMeter, cameraOffset);
            const ScreenPoint to = ProjectGround(
                static_cast<float>(static_cast<double>(b.x) - focus.x),
                static_cast<float>(static_cast<double>(b.z) - focus.z),
                pixelsPerMeter, cameraOffset);
            const float dx = to.x - from.x;
            const float dy = to.y - from.y;
            const float length = std::hypot(dx, dy);
            if (length <= 0.01f)
                continue;
            const float normalX = -dy * width / (2.0f * length);
            const float normalY = dx * width / (2.0f * length);
            const ScreenPoint corners[4] = {
                { from.x + normalX, from.y + normalY },
                { to.x + normalX, to.y + normalY },
                { to.x - normalX, to.y - normalY },
                { from.x - normalX, from.y - normalY }
            };
            if (!IntersectsViewport(corners, viewportSize, viewportSize))
                continue;
            renderer.DrawSolidQuad(corners, segmentRed, segmentGreen,
                segmentBlue, 1.0f);
        }
    }

    for (const auto& region : regions_)
    {
        if (!region.second->gatewaySearchExhausted)
            continue;
        for (const CityAnchor& city : region.second->settlements)
        {
            const GridCoordinate owner = GridAt(city.position,
                kMacroRegionSize);
            if (std::make_pair(owner.x, owner.z) != region.first)
                continue;
            const ScreenPoint point = ProjectGround(
                static_cast<float>(static_cast<double>(city.position.x)
                    - focus.x),
                static_cast<float>(static_cast<double>(city.position.z)
                    - focus.z), pixelsPerMeter, cameraOffset);
            const float visibleLimit = 0.5f * viewportSize + 25.0f;
            if (std::fabs(point.x) > visibleLimit
                || std::fabs(point.y) > visibleLimit)
                continue;
            renderer.DrawSolidRect(point.x, point.y, 0.0f, 25.0f,
                1.0f, 0.08f, 0.08f, 1.0f);
            renderer.DrawSolidRect(point.x, point.y, 0.0f, 20.0f,
                0.08f, 0.02f, 0.08f, 1.0f);
        }
    }
}
}
