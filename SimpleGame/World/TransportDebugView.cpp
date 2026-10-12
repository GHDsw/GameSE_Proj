#include "stdafx.h"

#include "TransportDebugView.h"

#include <cmath>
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
    if (!cached_ || center.x != cachedCenter_.x || center.z != cachedCenter_.z)
    {
        TransportNetwork generated;
        if (!generator.TryGenerateNeighborhood(center, generated))
            return;
        network_ = std::move(generated);
        cachedCenter_ = center;
        cached_ = true;
    }

    for (const TransportLink& link : network_.links)
    {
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
            renderer.DrawSolidQuad(corners, red, green, blue, 1.0f);
        }
    }
}
}
