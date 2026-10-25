#include "CityPublicSpaceActor.h"

#include <algorithm>
#include "../Renderer.h"

CityPublicSpaceActor::CityPublicSpaceActor(const world::CityPublicSpace& space, float wealth)
    : Actor(space.bounds.minimum, 1.0f, space.type == world::PublicSpaceType::Plaza
        ? ActorColor{ 0.42f, 0.48f, 0.54f, 1.0f } : (wealth >= 0.75f
            ? ActorColor{ 0.2f, 0.5f, 0.29f, 1.0f } : ActorColor{ 0.27f, 0.32f, 0.16f, 1.0f })),
      space_(space), rich_(wealth >= 0.75f) {}

void CityPublicSpaceActor::Render(Renderer& renderer, const world::FloatingOrigin& origin,
    world::WorldPosition camera, float scale, int viewport) const
{
    float x, z, cx, cz;
    if (!origin.TryToLocal(Position(), x, z) || !origin.TryCameraToLocal(camera, cx, cz)) return;
    x -= cx; z -= cz;
    const float width = static_cast<float>(world::TransportCoordinateDelta(space_.bounds.minimum.x, space_.bounds.maximum.x));
    const float depth = static_cast<float>(world::TransportCoordinateDelta(space_.bounds.minimum.z, space_.bounds.maximum.z));
    const auto quad = [&](float x0, float z0, float x1, float z1, ActorColor color)
    {
        const world::ScreenPoint corners[4] = {
            world::ProjectElevated(x + x0, z + z0, Elevation(), scale),
            world::ProjectElevated(x + x1, z + z0, Elevation(), scale),
            world::ProjectElevated(x + x1, z + z1, Elevation(), scale),
            world::ProjectElevated(x + x0, z + z1, Elevation(), scale) };
        if (!world::IntersectsViewport(corners, viewport, viewport)) return false;
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha); return true;
    };
    const bool groundVisible = quad(0.0f, 0.0f, width, depth, Color());
    if ((!groundVisible && space_.type == world::PublicSpaceType::Park)
        || (std::min)(width, depth) * scale < 8.0f) return;
    const float ex = static_cast<float>(world::TransportCoordinateDelta(space_.bounds.minimum.x, space_.entrance.x));
    const float ez = static_cast<float>(world::TransportCoordinateDelta(space_.bounds.minimum.z, space_.entrance.z));
    const ActorColor path = { 0.53f, 0.52f, 0.41f, 1.0f };
    if (ex == 0.0f || ex == width)
        quad((std::min)(ex, width * 0.5f), depth * 0.5f - 2.0f,
            (std::max)(ex, width * 0.5f), depth * 0.5f + 2.0f, path);
    else quad(width * 0.5f - 2.0f, (std::min)(ez, depth * 0.5f),
        width * 0.5f + 2.0f, (std::max)(ez, depth * 0.5f), path);
    if (space_.type == world::PublicSpaceType::Park)
    {
        if (scale < 0.25f) return;
        if (rich_) quad(width * 0.35f, depth * 0.35f, width * 0.65f, depth * 0.65f,
            ActorColor{ 0.13f, 0.45f, 0.6f, 1.0f });
        for (int i = 0; i < 4; ++i)
        {
            const float tx = width * (i % 2 ? 0.8f : 0.2f);
            const float tz = depth * (i / 2 ? 0.8f : 0.2f);
            quad(tx - 3.0f, tz - 3.0f, tx + 3.0f, tz + 3.0f,
                ActorColor{ 0.12f, rich_ ? 0.38f : 0.26f, 0.15f, 1.0f });
        }
    }
    else
    {
        const auto center = world::ProjectElevated(x + width * 0.5f, z + depth * 0.5f, Elevation(), scale);
        const float radius = 3.0f * scale, height = 18.0f * scale;
        const world::ScreenPoint monument[4] = { { center.x - radius, center.y },
            { center.x + radius, center.y }, { center.x + radius, center.y + height },
            { center.x - radius, center.y + height } };
        if (world::IntersectsViewport(monument, viewport, viewport))
            renderer.DrawSolidQuad(monument, 0.3f, 0.85f, 0.8f, 1.0f);
    }
}
