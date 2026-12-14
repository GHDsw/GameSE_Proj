#pragma once

#include "../Combat/Combat.h"
#include "../Scene/Actor.h"
#include "ModuleMap.h"

#include <array>
#include <filesystem>
#include <optional>
#include <vector>

namespace wuxia
{
enum class NpcBody { Villager, MartialArtist };
enum class NpcMotion { Idle, Walk, Run, Talk, CombatIdle, Guard, Slash, Pierce, Strike };

struct NpcPose
{
    NpcBody body = NpcBody::Villager;
    NpcMotion motion = NpcMotion::Idle;
    Point facing{0, -1};
    float time = 0;
    float height = 1.82f;
    ActorColor coat;
    std::optional<combat::Weapon> weapon;
};

class NpcModels
{
public:
    explicit NpcModels(const std::filesystem::path& assets);
    const std::vector<Renderer::SurfaceVertex>& Project(world::WorldPosition origin,
        Point position, double ground, const NpcPose& pose) const;

private:
    using BakedPoint = std::array<std::int16_t, 3>;
    struct Corner { std::uint16_t point; std::array<std::uint8_t, 3> color; };
    using HandSocket = std::array<BakedPoint, 4>;
    struct WeaponCorner { BakedPoint point; std::array<std::uint8_t, 3> color; };
    struct Clip
    {
        std::uint32_t frames = 0;
        float duration = 0;
        std::vector<BakedPoint> points;
        std::vector<HandSocket> sockets;
    };
    struct Model
    {
        std::uint32_t pointsPerFrame = 0;
        std::vector<Corner> corners;
        std::array<Clip, static_cast<std::size_t>(NpcMotion::Strike) + 1> clips;
    };
    std::array<Model, 2> models_;
    std::array<std::vector<WeaponCorner>, static_cast<std::size_t>(combat::Weapon::Staff) + 1> weapons_;
    mutable std::vector<Renderer::SurfaceVertex> projected_, triangles_;
};
}
