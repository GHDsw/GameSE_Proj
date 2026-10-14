#pragma once

#include <map>
#include <utility>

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
    std::map<std::pair<std::int64_t, std::int64_t>, TransportNetwork> regions_;
    std::map<std::uint64_t, TransportLink> knownLinks_;
};
}
