#include "CityDebugView.h"

#include <cmath>
#include <vector>

#include "ViewProjection.h"

namespace world
{
void CityDebugView::Render(Renderer& renderer, const CityGenerator& cities,
    WorldPosition focus, float pixelsPerMeter, int viewportSize) const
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
            std::vector<CityAnchor> anchors;
            if (!cities.TryGenerateMacroRegion(macro, anchors))
                continue;

            for (const CityAnchor& city : anchors)
            {
                // Nearby macro regions guarantee that the difference fits int64.
                const float localX = static_cast<float>(city.position.x - focus.x);
                const float localZ = static_cast<float>(city.position.z - focus.z);
                const ScreenPoint point = ProjectGround(localX, localZ, pixelsPerMeter);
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
