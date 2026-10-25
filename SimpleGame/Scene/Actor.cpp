#include "Actor.h"

#include <cmath>
#include "../Renderer.h"

void Actor::Render(Renderer& renderer, const world::FloatingOrigin& origin,
    world::WorldPosition camera, float pixelsPerMeter, int viewportSize) const
{
    float x, z, cameraX, cameraZ;
    if (!origin.TryToLocal(Position(), x, z)
        || !origin.TryCameraToLocal(camera, cameraX, cameraZ)) return;
    const auto point = world::ProjectElevated(x + renderOffsetX_ - cameraX, z + renderOffsetZ_ - cameraZ,
        Elevation(), pixelsPerMeter);
    if (std::fabs(point.x) > viewportSize * 0.5f + Size()
        || std::fabs(point.y) > viewportSize * 0.5f + Size()) return;
    const auto color = Color();
    renderer.DrawSolidRect(point.x, point.y, 0.0f, Size(),
        color.red, color.green, color.blue, color.alpha);
}
