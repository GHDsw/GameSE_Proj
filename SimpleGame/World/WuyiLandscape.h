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
    void Render(Renderer& renderer, const FloatingOrigin& origin, const CameraView& camera) const override;

private:
    WuyiMap map_;
    mutable Renderer::RetainedSurface surface_;
    std::vector<GLint> starts_;
    std::vector<GLsizei> counts_;
    std::optional<WorldPosition> destination_ = WuyiMap::village;
};
}
