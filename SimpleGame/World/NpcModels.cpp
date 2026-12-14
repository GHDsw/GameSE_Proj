#include "stdafx.h"
#include "NpcModels.h"
#include "TerrainPresentation.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <string_view>

namespace wuxia
{
NpcModels::NpcModels(const std::filesystem::path& assets)
{
    if (assets.empty()) return;
    std::ifstream input(assets / "NpcModels.bin", std::ios::binary);
    if (!input) return;
    const auto read = [&](auto& value)
    { return static_cast<bool>(input.read(reinterpret_cast<char*>(&value), sizeof(value))); };
    char magic[8]{};
    if (!read(magic) || std::string_view(magic, sizeof(magic)) != "WXNPC001") return;
    const auto load = [&](Model& model)
    {
        std::uint32_t triangleCount = 0;
        if (!read(model.pointsPerFrame) || !read(triangleCount) || !model.pointsPerFrame || model.pointsPerFrame > 8000
            || !triangleCount || triangleCount > 8000) return false;
        model.corners.resize(triangleCount * 3);
        for (auto& corner : model.corners)
            if (!read(corner.point) || !read(corner.color) || corner.point >= model.pointsPerFrame) return false;
        for (auto& clip : model.clips)
        {
            if (!read(clip.frames) || !read(clip.duration) || clip.frames > 160
                || !std::isfinite(clip.duration) || (clip.frames && (clip.frames < 2 || clip.duration <= 0))) return false;
            static_assert(sizeof(BakedPoint) == 3 * sizeof(std::int16_t));
            clip.points.resize(clip.frames * model.pointsPerFrame);
            if (!clip.points.empty() && !input.read(reinterpret_cast<char*>(clip.points.data()),
                clip.points.size() * sizeof(BakedPoint))) return false;
        }
        return model.clips.front().frames > 0;
    };
    for (auto& model : models_)
    {
        Model loaded;
        if (!load(loaded))
        {
            std::cerr << "Incomplete NPC model pack\n";
            break;
        }
        model = std::move(loaded);
    }
}

const std::vector<Renderer::SurfaceVertex>& NpcModels::Project(world::WorldPosition origin,
    Point position, double ground, const NpcPose& pose) const
{
    triangles_.clear();
    const auto& model = models_[static_cast<std::size_t>(pose.body)];
    if (model.corners.empty()) return triangles_;
    const auto& requested = model.clips[static_cast<std::size_t>(pose.motion)];
    const auto& clip = requested.frames ? requested : model.clips.front();
    const bool attack = requested.frames && pose.motion >= NpcMotion::Slash;
    const bool guard = requested.frames && pose.motion == NpcMotion::Guard;
    const float progress = attack ? std::clamp(pose.time, 0.0f, 1.0f)
        : guard ? std::clamp(pose.time / clip.duration, 0.0f, 1.0f)
        : std::fmod((std::max)(pose.time, 0.0f), clip.duration) / clip.duration;
    const float frame = progress * (clip.frames - 1);
    const auto first = static_cast<std::uint32_t>(frame);
    const auto second = (std::min)(first + 1, clip.frames - 1);
    const float blend = frame - first;
    const auto length = std::hypot(pose.facing.x, pose.facing.y);
    const Point forward = length > 0.0001 ? Point{pose.facing.x / length, pose.facing.y / length} : Point{0, -1};
    const float offsetX = static_cast<float>(position.x - origin.x), offsetZ = static_cast<float>(position.y - origin.z);
    const float scale = pose.height / 16384.0f;
    projected_.resize(model.pointsPerFrame);
    for (std::size_t i = 0; i < projected_.size(); ++i)
    {
        const auto& from = clip.points[first * model.pointsPerFrame + i];
        const auto& to = clip.points[second * model.pointsPerFrame + i];
        const float lateral = std::lerp(static_cast<float>(from[0]), static_cast<float>(to[0]), blend) * scale;
        const float along = -std::lerp(static_cast<float>(from[1]), static_cast<float>(to[1]), blend) * scale;
        const float h = static_cast<float>(ground) + std::lerp(static_cast<float>(from[2]), static_cast<float>(to[2]), blend) * scale;
        const float x = offsetX + static_cast<float>(along * forward.x - lateral * forward.y);
        const float z = offsetZ + static_cast<float>(along * forward.y + lateral * forward.x);
        projected_[i] = {world::ProjectElevated(x, z, h, 1), world::TerrainViewDepth(x, z, h), 0, 0, 0, 1};
    }
    triangles_.reserve(model.corners.size());
    for (const auto& corner : model.corners)
    {
        auto vertex = projected_[corner.point];
        const float r = corner.color[0] / 255.0f, g = corner.color[1] / 255.0f, b = corner.color[2] / 255.0f;
        const float luma = 0.25f * r + 0.60f * g + 0.15f * b;
        const float skin = std::clamp((r - b - 0.08f) * 4, 0.0f, 1.0f) * std::clamp((r - 0.38f) * 3, 0.0f, 1.0f);
        const float cloth = 0.66f * (1.0f - skin);
        const auto tint = [&](float color, float coat) { return std::lerp(color, luma * (0.55f + 1.2f * coat), cloth); };
        vertex.r = tint(r, pose.coat.red);
        vertex.g = tint(g, pose.coat.green);
        vertex.b = tint(b, pose.coat.blue);
        triangles_.push_back(vertex);
    }
    return triangles_;
}
}
