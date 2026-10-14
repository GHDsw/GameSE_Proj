#pragma once

#include "CityPlacement.h"
#include "../Renderer.h"

namespace world
{
class CityDebugView
{
public:
    void Render(Renderer& renderer, const CityGenerator& cities,
        WorldPosition focus, float pixelsPerMeter, int viewportSize) const;
};
}
