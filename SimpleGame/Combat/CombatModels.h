#pragma once

#include "Combat.h"

#include <filesystem>
#include <memory>

namespace wuxia::combat
{
enum class Motion { Idle, CombatIdle, Run, Guard, Hit, Fall, Slash, Pierce, Strike };

struct ModelPose
{
    Motion motion = Motion::Idle;
    float seconds = 0.0f;
};

class CombatModels
{
public:
    explicit CombatModels(const std::filesystem::path& assets);
    ~CombatModels();
    void Begin(int width, int height, float pixelsPerMeter, float yOffset) const;
    void DrawFighter(const Fighter& fighter, Weapon equipped, ModelPose pose, bool player);
    void DrawScenery(float seconds);
    void End() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
