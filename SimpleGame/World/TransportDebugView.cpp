#include "stdafx.h"

#include "TransportDebugView.h"

#include <cmath>
#include <set>
#include <utility>

#include "ViewProjection.h"

namespace world
{
void TransportDebugView::Render(Renderer& renderer,
    const TransportGenerator& generator, WorldPosition focus,
    float pixelsPerMeter)
{
    if (pixelsPerMeter > 0.12f)
        return;
    const GridCoordinate center = GridAt(focus, kMacroRegionSize);
    const std::int64_t radius = pixelsPerMeter <= 0.015625f ? 2 : 1;
    std::set<std::pair<std::int64_t, std::int64_t>> visibleRegions;
    for (std::int64_t dz = -radius; dz <= radius; ++dz)
    {
        for (std::int64_t dx = -radius; dx <= radius; ++dx)
        {
            GridCoordinate coordinate;
            if (!TryAdd(center.x, dx, coordinate.x)
                || !TryAdd(center.z, dz, coordinate.z))
                continue;
            const auto key = std::make_pair(coordinate.x, coordinate.z);
            visibleRegions.insert(key);
            if (regions_.find(key) != regions_.end())
                continue;
            TransportNetwork generated;
            if (generator.TryGenerateMacroRegion(coordinate, generated))
            {
                for (const TransportLink& link : generated.links)
                    knownLinks_.emplace(link.id, link);
                regions_.emplace(key, std::move(generated));
            }
        }
    }
    for (auto region = regions_.begin(); region != regions_.end();)
    {
        if (visibleRegions.count(region->first) == 0)
            region = regions_.erase(region);
        else
            ++region;
    }

    // Keep discovered long links while crossing empty macro regions. Evict
    // them once both endpoints are well outside the possible view corridor.
    constexpr double kKnownLinkReachMacroRegions = 10.0;
    for (auto known = knownLinks_.begin(); known != knownLinks_.end();)
    {
        const TransportLink& link = known->second;
        const auto nearFocus = [center, kKnownLinkReachMacroRegions](
            WorldPosition position)
        {
            const GridCoordinate owner = GridAt(position, kMacroRegionSize);
            return std::fabs(static_cast<double>(owner.x) - center.x)
                <= kKnownLinkReachMacroRegions
                && std::fabs(static_cast<double>(owner.z) - center.z)
                    <= kKnownLinkReachMacroRegions;
        };
        if (link.route.empty()
            || (!nearFocus(link.route.front())
                && !nearFocus(link.route.back())))
            known = knownLinks_.erase(known);
        else
            ++known;
    }
    for (const auto& known : knownLinks_)
    {
        const TransportLink& link = known.second;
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
                pixelsPerMeter);
            const ScreenPoint to = ProjectGround(
                static_cast<float>(static_cast<double>(b.x) - focus.x),
                static_cast<float>(static_cast<double>(b.z) - focus.z),
                pixelsPerMeter);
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
            renderer.DrawSolidQuad(corners, segmentRed, segmentGreen,
                segmentBlue, 1.0f);
        }
    }
}
}
