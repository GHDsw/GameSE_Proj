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
    void AppendRoad(Renderer::RetainedSurface& surface, world::WorldPosition anchor, Point center,
        double ground, const std::array<double, 4>& lengths, unsigned connections, bool stone) const;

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
};

std::string_view CompoundModel(CompoundStyle style, CompoundUse use, std::size_t building);
std::string_view CityModel(CityUse use, std::size_t building);
}
