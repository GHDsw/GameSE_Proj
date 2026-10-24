#pragma once

#include "Actor.h"
#include "../World/CityLayout.h"

class CityPublicSpaceActor final : public Actor
{
public:
    CityPublicSpaceActor(const world::CityPublicSpace& space, float wealth);
    void Render(Renderer& renderer, const world::FloatingOrigin& origin, world::WorldPosition camera,
        float scale, int viewport) const override;
private:
    world::CityPublicSpace space_;
    bool rich_;
};
