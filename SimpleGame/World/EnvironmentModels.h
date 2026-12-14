#pragma once

#include "../Renderer.h"
#include "CityLayout.h"
#include "CompoundLayout.h"

#include <filesystem>
#include <map>
#include <string_view>

namespace wuxia
{
class EnvironmentModels
{
public:
    explicit EnvironmentModels(const std::filesystem::path& assets);
    bool AppendBuilding(Renderer::RetainedSurface& surface, world::WorldPosition anchor,
        std::string_view name, Rect footprint, double ground, double height, unsigned turns,
        double passageWidth = 0, double modelPassageWidth = 0) const;
    bool AppendScenery(Renderer::RetainedSurface& surface, world::WorldPosition anchor, std::string_view name,
        Point center, double ground, double maxSpan, unsigned turns = 0) const;
    std::size_t Count() const { return models_.size(); }
    std::string_view Name(std::size_t index) const;
    void DrawPreview(Renderer& renderer, const world::CameraView& camera, std::size_t index) const;

private:
    struct ModelVertex { float x, y, height, red, green, blue; };
    struct Model
    {
        std::vector<ModelVertex> vertices;
        ModelVertex minimum, maximum;
    };

    const Model* Find(std::string_view name) const;
    static void Append(Renderer::RetainedSurface& surface, world::WorldPosition anchor,
        const Model& model, Point position, double ground, Point pivot, Point scale, double heightScale,
        unsigned turns, double passageHalf = 0, double modelPassageHalf = 0);
    std::map<std::string, Model, std::less<>> models_;
    mutable Renderer::RetainedSurface preview_;
    mutable std::optional<std::size_t> previewIndex_;
};

std::string_view CompoundModel(CompoundStyle style, CompoundUse use, std::size_t building);
std::string_view CityModel(CityUse use, std::size_t building);
std::string_view CompoundProp(CompoundStyle style, CompoundUse use, std::uint64_t seed);
std::string_view SettlementProp(CityUse use, std::uint64_t seed);
}
