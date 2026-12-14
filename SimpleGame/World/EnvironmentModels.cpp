#include "stdafx.h"
#include "EnvironmentModels.h"
#include "TerrainPresentation.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>

namespace wuxia
{
namespace
{
Point RotateModelPoint(Point point, unsigned turns)
{
    switch (turns % 4)
    {
    case 1: return {point.y, -point.x};
    case 2: return {-point.x, -point.y};
    case 3: return {-point.y, point.x};
    default: return point;
    }
}

struct RoadModel
{
    unsigned connections;
    std::string_view stone, dirt;
};

constexpr RoadModel roadModels[]{
    {Port(South), "Road/Stone_End", "Road/Dirt_End"},
    {Port(North) | Port(South), "Road/Stone_Straight", "Road/Dirt_Straight"},
    {Port(North) | Port(East), "Road/Stone_Bend", "Road/Dirt_Bend"},
    {Port(North) | Port(East) | Port(South), "Road/Stone_Tee", "Road/Dirt_Tee"},
    {15, "Road/Stone_Cross", "Road/Dirt_Cross"}
};
}

EnvironmentModels::EnvironmentModels(const std::filesystem::path& assets)
{
    if (assets.empty()) return;
    std::ifstream input(assets / "EnvironmentModels.bin", std::ios::binary);
    if (!input) return;

    char magic[8]{};
    std::uint32_t size = 0;
    input.read(magic, sizeof(magic));
    input.read(reinterpret_cast<char*>(&size), sizeof(size));
    if (!input || std::string_view(magic, sizeof(magic)) != std::string_view("WXMODEL1", 8) || size > 256)
    {
        std::cerr << "Invalid environment model pack header\n";
        return;
    }

    decltype(models_) models;
    for (std::uint32_t i = 0; i < size; ++i)
    {
        std::uint32_t nameSize = 0, vertices = 0;
        input.read(reinterpret_cast<char*>(&nameSize), sizeof(nameSize));
        input.read(reinterpret_cast<char*>(&vertices), sizeof(vertices));
        if (!input || !nameSize || nameSize > 128 || !vertices || vertices % 3 || vertices > 12000) break;
        std::string name(nameSize, '\0');
        input.read(name.data(), nameSize);
        Model model;
        model.vertices.resize(vertices);
        static_assert(sizeof(ModelVertex) == 6 * sizeof(float));
        input.read(reinterpret_cast<char*>(model.vertices.data()), vertices * sizeof(ModelVertex));
        if (!input) break;

        model.minimum = model.maximum = model.vertices.front();
        for (const auto& vertex : model.vertices)
        {
            model.minimum.x = (std::min)(model.minimum.x, vertex.x);
            model.minimum.y = (std::min)(model.minimum.y, vertex.y);
            model.minimum.height = (std::min)(model.minimum.height, vertex.height);
            model.maximum.x = (std::max)(model.maximum.x, vertex.x);
            model.maximum.y = (std::max)(model.maximum.y, vertex.y);
            model.maximum.height = (std::max)(model.maximum.height, vertex.height);
        }
        if (!models.emplace(std::move(name), std::move(model)).second) break;
    }
    if (models.size() == size) models_ = std::move(models);
    else std::cerr << "Incomplete environment model pack\n";
}

const EnvironmentModels::Model* EnvironmentModels::Find(std::string_view name) const
{
    const auto item = models_.find(name);
    return item == models_.end() ? nullptr : &item->second;
}

void EnvironmentModels::Append(Renderer::RetainedSurface& surface, world::WorldPosition anchor,
    const Model& model, Point position, double ground, Point pivot, Point scale, double heightScale, unsigned turns,
    double passageHalf, double modelPassageHalf)
{
    const Point offset{position.x - anchor.x, position.y - anchor.z};
    const double outerScale = modelPassageHalf > 0
        ? ((model.maximum.x - pivot.x) * scale.x - passageHalf) / (model.maximum.x - pivot.x - modelPassageHalf)
        : scale.x;
    for (const auto& vertex : model.vertices)
    {
        const double localX = vertex.x - pivot.x;
        double fittedX = localX * scale.x;
        if (modelPassageHalf > 0)
        {
            const double distance = std::abs(localX);
            const double fittedDistance = distance <= modelPassageHalf ? distance * passageHalf / modelPassageHalf
                : passageHalf + (distance - modelPassageHalf) * outerScale;
            fittedX = std::copysign(fittedDistance, localX);
        }
        const auto local = RotateModelPoint({fittedX, (vertex.y - pivot.y) * scale.y}, turns);
        const auto x = static_cast<float>(offset.x + local.x), y = static_cast<float>(offset.y + local.y);
        const auto height = static_cast<float>(ground + (vertex.height - model.minimum.height) * heightScale);
        surface.vertices.push_back({world::ProjectElevated(x, y, height, 1), world::TerrainViewDepth(x, y, height),
            vertex.red, vertex.green, vertex.blue, 1});
    }
}

bool EnvironmentModels::AppendBuilding(Renderer::RetainedSurface& surface, world::WorldPosition anchor,
    std::string_view name, Rect footprint, double ground, double height, unsigned turns,
    double passageWidth, double modelPassageWidth) const
{
    const auto* model = Find(name);
    if (!model) return false;
    const auto& low = model->minimum;
    const auto& high = model->maximum;
    if (high.x <= low.x || high.y <= low.y || high.height <= low.height) return false;
    const auto pivot = Point{(low.x + high.x) * 0.5, (low.y + high.y) * 0.5};
    const auto center = Point{(footprint.left + footprint.right) * 0.5, (footprint.bottom + footprint.top) * 0.5};
    const auto size = Point{footprint.right - footprint.left, footprint.top - footprint.bottom};
    if (passageWidth >= (turns % 2 ? size.y : size.x) || modelPassageWidth >= high.x - low.x) return false;
    const Point scale = turns % 2 ? Point{size.y / (high.x - low.x), size.x / (high.y - low.y)}
        : Point{size.x / (high.x - low.x), size.y / (high.y - low.y)};
    Append(surface, anchor, *model, center, ground, pivot, scale, height / (high.height - low.height), turns,
        passageWidth * 0.5, modelPassageWidth * 0.5);
    return true;
}

void EnvironmentModels::AppendRoad(Renderer::RetainedSurface& surface, world::WorldPosition anchor, Point center,
    double ground, const std::array<double, 4>& lengths, unsigned connections, bool stone) const
{
    if (!connections || models_.empty()) return;
    constexpr double halfPiece = 2;
    for (const auto& shape : roadModels)
    {
        for (unsigned turns = 0; turns < 4; ++turns)
        {
            if (ModuleMap::RotatePorts(shape.connections, turns) != connections) continue;
            if (const auto* tile = Find(stone ? shape.stone : shape.dirt))
                Append(surface, anchor, *tile, center, ground, {}, {1, 1}, 1, turns);
            break;
        }
    }
    const auto* straight = Find(stone ? roadModels[1].stone : roadModels[1].dirt);
    if (!straight) return;
    for (int direction = North; direction <= West; ++direction)
    {
        const auto remainder = lengths[direction] - halfPiece;
        if (!(connections & Port(direction)) || remainder <= 0) continue;
        const auto pieces = static_cast<int>(std::ceil(remainder / (2 * halfPiece)));
        const double length = remainder / pieces;
        for (int piece = 0; piece < pieces; ++piece)
        {
            const double distance = halfPiece + (piece + 0.5) * length;
            const Point position{center.x + directionX[direction] * distance, center.y + directionY[direction] * distance};
            Append(surface, anchor, *straight, position, ground, {}, {1, length / (2 * halfPiece)}, 1, direction);
        }
    }
}

std::string_view CompoundModel(CompoundStyle style, CompoundUse use, std::size_t building)
{
    using enum CompoundUse;
    const bool first = building == 0;
    switch (style)
    {
    case CompoundStyle::Wudang:
        switch (use)
        {
        case Hall: return first ? "Wudang/Daoist_Main_Hall" : "Wudang/Side_Hall_East";
        case SideCourt: return "Wudang/Lookout_Pavilion";
        case Lodging: return first ? "Wudang/Disciple_Quarters" : "Wudang/Guest_House";
        case Annex: return first ? "Wudang/High_Shrine" : "Wudang/Scripture_House";
        default: return {};
        }
    case CompoundStyle::Shaolin:
        switch (use)
        {
        case Hall: return first ? "Shaolin/Main_Hall" : "Shaolin/Side_Hall";
        case Lodging:
            if (building == 0) return "Shaolin/Monk_Quarters";
            if (building == 1) return "Shaolin/Kitchen_Dining";
            return building == 2 ? "Shaolin/Guest_House" : "Shaolin/Food_Wood_Store";
        case Annex: return first ? "Shaolin/Bell_Tower" : "Shaolin/Scripture_House";
        default: return {};
        }
    case CompoundStyle::Huizhou:
        switch (use)
        {
        case Court: return "HuiXu/Alley_House";
        case Hall: return first ? "HuiXu/Ancestral_Shrine" : "HuiXu/Reception_Hall";
        case SideCourt: return first ? "HuiXu/One_Story_House" : "HuiXu/Two_Story_House";
        case Lodging: return building % 2 ? "HuiXu/Side_Residence" : "HuiXu/Inner_House";
        case Annex: return first ? "HuiXu/Lineage_House" : "HuiXu/Storehouse";
        default: return {};
        }
    case CompoundStyle::Manor:
        if (use == Hall) return first ? "Village/Headman_House" : "Village/Inn";
        if (use == Annex) return "Village/Storehouse";
        return first ? "Village/House" : "Village/House_Variant";
    case CompoundStyle::Guild:
        if (use == Annex) return "Village/Storehouse";
        if (use == Court || use == SideCourt) return "Village/Market_Stall";
        return first ? "Village/Inn" : "Village/House";
    case CompoundStyle::River:
        if (use == Annex || use == Gate) return "Camp/River_Storehouse";
        return first ? "Village/Workshop" : "Village/Storehouse";
    }
    return {};
}

std::string_view CityModel(CityUse use, std::size_t building)
{
    using enum CityUse;
    switch (use)
    {
    case Street: return {};
    case SouthGate: return {};
    case Market: return building % 2 ? "Village/Market_Stall" : "Village/Shop";
    case Administration: return building == 0 ? "Village/Headman_House" : "Village/Storehouse";
    case Housing: return building % 2 ? "Village/House_Variant" : "Village/House";
    case Shops: return building % 2 ? "Village/Workshop" : "Village/Shop";
    }
    return {};
}
}
