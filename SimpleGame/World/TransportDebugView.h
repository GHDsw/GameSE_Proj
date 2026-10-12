#pragma once

#include "Transport.h"
#include "../Renderer.h"

namespace world
{
class TransportDebugView
{
public:
    void Render(Renderer& renderer, const TransportGenerator& generator,
        WorldPosition focus, float pixelsPerMeter);

private:
    bool cached_ = false;
    GridCoordinate cachedCenter_;
    TransportNetwork network_;
};
}
