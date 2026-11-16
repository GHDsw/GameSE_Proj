#pragma once

#include <optional>

#include "../Scene/Actor.h"
#include "WuyiMap.h"

namespace world
{
class WuyiLandscape final : public Actor
{
public:
    explicit WuyiLandscape(const std::filesystem::path& asset);
    void SetDestination(std::optional<WorldPosition> destination) { destination_ = destination; }
    float GroundHeight(const CameraView& camera) const;
    bool GroundOccluded(const CameraView& camera) const;
    void Render(Renderer& renderer, const FloatingOrigin& origin, const CameraView& camera) const override;

private:
    WuyiMap map_;
    mutable Renderer::RetainedSurface surface_;
    std::vector<GLint> terrainStarts_{0}, sceneryStarts_;
    std::vector<GLsizei> terrainCounts_, sceneryCounts_, combinedCounts_;
    std::optional<WorldPosition> destination_ = WuyiMap::village;
};
}
