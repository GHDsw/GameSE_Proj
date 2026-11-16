#pragma once

#include "../Scene/Actor.h"
#include "MacroTerrain.h"
#include "PlayerMovement.h"
#include <memory>
#include <string>

namespace wuxia
{
class ModulePrototype final : public Actor
{
public:
    explicit ModulePrototype(std::uint64_t seed, std::optional<MacroTerrain> macro = {});
    void Regenerate(std::uint64_t seed);
    void Tick(double seconds, world::MovementInput input);
    void Key(unsigned char key);
    void ToggleDebug();
    void CycleAtlas();
    void TogglePreviewSize();
    void SelectRegion(int dx, int dy);
    bool EditingSeed() const { return editingSeed_; }
    void CancelSeedEdit();
    void Follow(world::CameraView& camera) const;
    std::wstring Title(double fps) const;
    void Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const override;
    void RenderFigure(Renderer& renderer, const world::CameraView& camera, bool enemy) const;

private:
    void BuildGeometry();
    void RenderAtlas(Renderer& renderer, const world::CameraView& camera) const;
    void Attack(Strike kind);
    void MoveEnemy(double seconds);
    double PlayerHeight() const;
    int PreviewWidth() const;
    int PreviewDepth() const;

    struct DrawRange { GLint first = 0; GLsizei count = 0; };
    struct RenderBlock
    {
        float left, right, bottom, top;
        DrawRange terrain, debug;
    };

    ModuleMap map_;
    std::optional<MacroTerrain> macro_;
    std::vector<std::vector<std::size_t>> routes_;
    int regionX_ = 0, regionY_ = 0, atlasMode_ = 0;
    bool fullMap_ = true;
    std::uint64_t seed_ = 0;
    std::unique_ptr<Renderer::RetainedSurface> surface_;
    std::vector<RenderBlock> blocks_;
    DrawRange debugRoutes_;
    Point player_, enemy_, facing_{1, 0}, strikeOrigin_, strikeFacing_;
    Strike strike_ = Strike::Slash;
    double strikeTimer_ = 0, strikeHeight_ = 0;
    int enemyHealth_ = 3;
    bool debug_ = false, editingSeed_ = false;
    std::string seedInput_;
};

class ModuleFigure final : public Actor
{
public:
    ModuleFigure(const ModulePrototype& prototype, bool enemy)
        : Actor({}, 0, {}), prototype_(prototype), enemy_(enemy) {}
    void Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const override
    { prototype_.RenderFigure(renderer, camera, enemy_); }
private:
    const ModulePrototype& prototype_;
    bool enemy_;
};
}
