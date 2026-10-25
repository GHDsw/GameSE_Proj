#include "CityBuildingActor.h"

#include <algorithm>
#include <cmath>
#include "../Renderer.h"

namespace
{
ActorColor Facade(const world::CityBuilding& b, world::IndustryType industry, float wealth)
{
    using world::BuildingUse;
    ActorColor color = { 0.38f, 0.43f, 0.5f, 1.0f };
    switch (b.use)
    {
    case BuildingUse::Tenement: color = { 0.32f, 0.27f, 0.25f, 1.0f }; break;
    case BuildingUse::Retail: color = { 0.27f, 0.48f, 0.57f, 1.0f }; break;
    case BuildingUse::Clinic: color = { 0.45f, 0.75f, 0.65f, 1.0f }; break;
    case BuildingUse::ContractOffice: color = { 0.7f, 0.38f, 0.15f, 1.0f }; break;
    case BuildingUse::Factory:
    case BuildingUse::Warehouse: color = { 0.42f, 0.43f, 0.28f, 1.0f }; break;
    case BuildingUse::Workshop: color = { 0.4f, 0.3f, 0.24f, 1.0f }; break;
    case BuildingUse::Government: color = { 0.48f, 0.59f, 0.67f, 1.0f }; break;
    case BuildingUse::Club: color = { 0.65f, 0.2f, 0.48f, 1.0f }; break;
    default: break;
    }
    if (b.use == BuildingUse::OfficeTower)
    {
        if (industry == world::IndustryType::Military) color = { 0.46f, 0.48f, 0.5f, 1.0f };
        else if (industry == world::IndustryType::Medical) color = { 0.55f, 0.75f, 0.69f, 1.0f };
        else if (industry == world::IndustryType::Electronics) color = { 0.25f, 0.55f, 0.72f, 1.0f };
        else color = { 0.43f, 0.36f, 0.66f, 1.0f };
    }
    const float light = 0.72f + wealth * 0.35f;
    color.red *= light; color.green *= light; color.blue *= light;
    return color;
}
}

CityBuildingActor::CityBuildingActor(const world::CityBuilding& building, world::IndustryType industry, float wealth)
    : Actor(building.footprint.minimum, 1.0f, Facade(building, industry, wealth)), building_(building) {}

void CityBuildingActor::Render(Renderer& renderer, const world::FloatingOrigin& origin,
    world::WorldPosition camera, float scale, int viewport) const
{
    const auto& original = building_.footprint;
    const double width = world::TransportCoordinateDelta(original.minimum.x, original.maximum.x);
    const double depth = world::TransportCoordinateDelta(original.minimum.z, original.maximum.z);
    world::CityRectangle f;
    f.minimum = Position();
    world::WorldPosition entrance;
    if (!world::TryMove(f.minimum, static_cast<std::int64_t>(width), static_cast<std::int64_t>(depth), f.maximum)
        || !world::TryMove(f.minimum,
            static_cast<std::int64_t>(world::TransportCoordinateDelta(original.minimum.x, building_.entrance.x)),
            static_cast<std::int64_t>(world::TransportCoordinateDelta(original.minimum.z, building_.entrance.z)), entrance)) return;
    if ((std::min)(width, depth) * scale < 2.0 && !building_.headquarters) return;
    const world::WorldPosition positions[4] = { f.minimum, { f.maximum.x, f.minimum.z },
        f.maximum, { f.minimum.x, f.maximum.z } };
    world::ScreenPoint ground[4], roof[4];
    float cx, cz;
    if (!origin.TryCameraToLocal(camera, cx, cz)) return;
    const bool detailed = scale >= 0.25f || building_.headquarters;
    const float height = detailed ? building_.floors * 4.0f * scale : 0.0f;
    for (int i = 0; i < 4; ++i)
    {
        float x, z;
        if (!origin.TryToLocal(positions[i], x, z)) return;
        ground[i] = world::ProjectElevated(x - cx, z - cz, Elevation(), scale);
        roof[i] = { ground[i].x, ground[i].y + height };
    }
    const world::ScreenPoint bounds[4] = {
        { ground[3].x, ground[0].y }, { ground[1].x, ground[0].y },
        { ground[1].x, roof[2].y }, { ground[3].x, roof[2].y } };
    if (!world::IntersectsViewport(bounds, viewport, viewport)) return;
    const auto color = Color();
    const bool obscuresPlayer = height > 0.0f && ground[3].x < 6.0f && ground[1].x > -6.0f
        && ground[0].y < 6.0f && roof[2].y > -6.0f;
    if (!detailed || obscuresPlayer)
    { renderer.DrawSolidQuad(ground, color.red, color.green, color.blue, 1.0f); return; }
    const world::ScreenPoint left[4] = { ground[0], ground[3], roof[3], roof[0] };
    const world::ScreenPoint right[4] = { ground[1], ground[0], roof[0], roof[1] };
    renderer.DrawSolidQuad(left, color.red * 0.65f, color.green * 0.65f, color.blue * 0.65f, 1.0f);
    renderer.DrawSolidQuad(right, color.red * 0.82f, color.green * 0.82f, color.blue * 0.82f, 1.0f);
    renderer.DrawSolidQuad(roof, color.red, color.green, color.blue, 1.0f);
    // One bounded roof feature instead of per-floor/per-window draw calls.
    if (scale >= 0.5f && (std::min)(width, depth) * scale >= 12.0f)
    {
        world::ScreenPoint feature[4];
        const float inset = building_.facadeVariant == 0 ? 0.25f : 0.4f;
        const world::ScreenPoint center = { (roof[0].x + roof[2].x) * 0.5f, (roof[0].y + roof[2].y) * 0.5f };
        for (int i = 0; i < 4; ++i)
            feature[i] = { roof[i].x * inset + center.x * (1.0f - inset),
                roof[i].y * inset + center.y * (1.0f - inset) };
        renderer.DrawSolidQuad(feature, building_.facadeVariant == 2 ? 0.1f : 0.15f,
            building_.facadeVariant == 2 ? 0.8f : 0.22f, 0.3f, 1.0f);
    }
    if (scale >= 0.5f && (entrance.x == f.minimum.x || entrance.z == f.minimum.z))
    {
        float x, z;
        if (origin.TryToLocal(entrance, x, z))
        {
            const auto point = world::ProjectElevated(x - cx, z - cz, Elevation(), scale);
            renderer.DrawSolidRect(point.x, point.y + 2.0f, 0.0f, 4.0f, 0.25f, 0.9f, 0.8f, 1.0f);
        }
    }
}
