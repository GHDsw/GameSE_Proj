#pragma once

#include "../Scene/Actor.h"
#include "ModuleMap.h"
#include "PlayerMovement.h"
#include <memory>
#include <string>

namespace wuxia
{
class ModulePrototype final : public Actor
{
public:
    explicit ModulePrototype(std::uint64_t seed);
    void Regenerate(std::uint64_t seed);
    void Tick(double seconds, world::MovementInput input);
    void Key(unsigned char key);
    void ToggleDebug();
    bool EditingSeed() const { return editingSeed_; }
    void CancelSeedEdit();
    void Follow(world::CameraView& camera) const;
    std::wstring Title(double fps) const;
    void Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const override;
    void RenderFigure(Renderer& renderer, const world::CameraView& camera, bool enemy) const;

private:
    void BuildGeometry();
    void Attack(Strike kind);
    void MoveEnemy(double seconds);
    double PlayerHeight() const;

    ModuleMap map_;
    std::uint64_t seed_ = 0;
    std::unique_ptr<Renderer::RetainedSurface> surface_;
    std::vector<GLint> terrainStarts_{0}, debugStarts_;
    std::vector<GLsizei> terrainCounts_, debugCounts_;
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
