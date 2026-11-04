#pragma once

#include "../Scene/Actor.h"
#include "WorldSeed.h"

// A coordinate diagnostic only: no terrain, city or world content generation.
class CoordinateGridActor final : public Actor
{
public:
    CoordinateGridActor() : Actor({}, 0, {}) {}
    void Render(Renderer& renderer, const world::FloatingOrigin&,
        const world::CameraView& camera) const override
    {
        const auto bounds = world::VisibleGrid(camera);
        const auto center = world::GridAt(camera.position, bounds.spacing);
        const float offsetX = static_cast<float>(world::FloorMod(camera.position.x, bounds.spacing)) + camera.offset.x;
        const float offsetZ = static_cast<float>(world::FloorMod(camera.position.z, bounds.spacing)) + camera.offset.z;
        const float inset = 0.5f / camera.pixelsPerMeter;
        for (int z = bounds.minimumZ; z <= bounds.maximumZ; ++z)
            for (int x = bounds.minimumX; x <= bounds.maximumX; ++x)
            {
                world::GridCoordinate coordinate;
                if (!world::TryAdd(center.x, x, coordinate.x) || !world::TryAdd(center.z, z, coordinate.z)) continue;
                const float x0 = x * static_cast<float>(bounds.spacing) - offsetX + inset;
                const float z0 = z * static_cast<float>(bounds.spacing) - offsetZ + inset;
                const float x1 = (x + 1) * static_cast<float>(bounds.spacing) - offsetX - inset;
                const float z1 = (z + 1) * static_cast<float>(bounds.spacing) - offsetZ - inset;
                const world::ScreenPoint corners[4] = {
                    world::ProjectGround(x0, z0, camera.pixelsPerMeter), world::ProjectGround(x1, z0, camera.pixelsPerMeter),
                    world::ProjectGround(x1, z1, camera.pixelsPerMeter), world::ProjectGround(x0, z1, camera.pixelsPerMeter)
                };
                if (!world::IntersectsView(corners, camera)) continue;
                const auto key = world::DeriveSeed(world::kWorldSeed, world::SeedCategory::Debug, coordinate);
                const float tint = static_cast<float>(key % 5) * 0.012f;
                renderer.DrawSolidQuad(corners, 0.055f + tint, 0.065f + tint, 0.095f + tint, 1);
            }
    }
};
