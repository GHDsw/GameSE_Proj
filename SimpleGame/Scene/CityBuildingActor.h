#pragma once

#include "Actor.h"
#include "../World/CityLayout.h"

class CityBuildingActor final : public Actor
{
public:
    CityBuildingActor(const world::CityBuilding& building, world::IndustryType industry, float wealth);
    void Render(Renderer& renderer, const world::FloatingOrigin& origin, world::WorldPosition camera,
        float pixelsPerMeter, int viewportSize) const override;
private:
    world::CityBuilding building_;
};
