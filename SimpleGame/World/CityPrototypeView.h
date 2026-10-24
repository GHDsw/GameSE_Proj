#pragma once

#include <future>
#include "CityLayout.h"
#include "../Scene/SceneGraph.h"

namespace world
{
// One opt-in representative-city prototype, not unrestricted city streaming.
class CityPrototypeView
{
public:
    void Request(const TerrainGenerator& terrain, const CityGenerator& cities,
        const TransportGenerator& transport);
    // Consumes completed CPU generation and creates Actors on the main thread.
    bool Update(WorldPosition& arrival);
    bool IsLoading() const { return pending_.valid(); }
    bool HasLayout() const { return ready_; }
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float pixelsPerMeter, int viewportSize) const;

private:
    struct Result { bool success = false; CityLayout layout; };
    std::future<Result> pending_;
    SceneGraph scene_;
    CityLayout layout_;
    bool ready_ = false;
};
}
