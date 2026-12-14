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

template<std::size_t N>
std::string_view Pick(const std::string_view (&list)[N], std::uint64_t seed)
{
    return list[seed % N];
}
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
    if (!input || std::string_view(magic, sizeof(magic)) != std::string_view("WXMODEL1", 8) || size > 512)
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

bool EnvironmentModels::AppendScenery(Renderer::RetainedSurface& surface, world::WorldPosition anchor,
    std::string_view name, Point center, double ground, double maxSpan, unsigned turns) const
{
    const auto* model = Find(name);
    if (!model) return false;
    const auto& lo = model->minimum;
    const auto& hi = model->maximum;
    const double span = (std::max)({hi.x - lo.x, hi.y - lo.y, hi.height - lo.height});
    if (span <= 0) return false;
    const double scale = (std::min)(1.0, maxSpan / span);
    const Point pivot{(lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5};
    Append(surface, anchor, *model, center, ground, pivot, {scale, scale}, scale, turns);
    return true;
}

std::string_view EnvironmentModels::Name(std::size_t index) const
{
    return index < models_.size() ? std::next(models_.begin(), index)->first : std::string_view{};
}

void EnvironmentModels::DrawPreview(Renderer& renderer, const world::CameraView& camera, std::size_t index) const
{
    const auto* model = Find(Name(index));
    if (!model) return;
    const auto& lo = model->minimum;
    const auto& hi = model->maximum;
    const double span = (std::max)({hi.x - lo.x, hi.y - lo.y, hi.height - lo.height});
    if (span <= 0) return;
    if (previewIndex_ != index)
    {
        preview_.vertices.clear();
        const double scale = 8.0 / span;
        const Point pivot{(lo.x + hi.x) * 0.5, (lo.y + hi.y) * 0.5};
        Append(preview_, {}, *model, {}, -0.5 * (hi.height - lo.height) * scale,
            pivot, {scale, scale}, scale, 0);
        preview_.uploadedVertices = 0;
        previewIndex_ = index;
    }
    const float zoom = (std::min)(camera.width, camera.height) / 15.0f;
    const Renderer::SurfaceTransform view{2 * zoom / camera.width, 2 * zoom / camera.height, 0.2f, 0, 1.0f / 512, 0.5f};
    renderer.DrawRetainedSurface(preview_, {0}, {static_cast<GLsizei>(preview_.vertices.size())}, view, false);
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

std::string_view CompoundProp(CompoundStyle style, CompoundUse use, std::uint64_t seed)
{
    using enum CompoundUse;
    constexpr std::string_view wudangGate[]{"Wudang/Entry_Stone_Marker", "Wudang/Sect_Flag", "Wudang/Gate_Wall",
        "Wudang/Trail_Gate", "Wudang/Rock_Trail_Marker", "Wudang/Guard_House"};
    constexpr std::string_view wudangCourt[]{"Wudang/Herb_Drying_Area", "Wudang/Practice_Yard", "Wudang/Cliff_Stone_Rail",
        "Wudang/Visitor_Shelter", "Wudang/Ceremony_Court"};
    constexpr std::string_view wudangHall[]{"Wudang/Sect_Plaque", "Wudang/Crest_Panel", "Wudang/Hanging_Cloth", "Wudang/Hanging_Lantern"};
    constexpr std::string_view wudangService[]{"Wudang/Kitchen_Dining", "Wudang/Rainwater_Store", "Wudang/Side_Hall_West", "Wudang/Storehouse"};
    constexpr std::string_view shaolinGate[]{"Shaolin/Sect_Flag", "Shaolin/Outer_Shelter", "Shaolin/Gate_Enclosure_Wall",
        "Shaolin/Outer_Stone_Wall", "Shaolin/Visitor_Shelter", "Shaolin/Outer_Procession_Path"};
    constexpr std::string_view shaolinCourt[]{"Shaolin/Earth_Practice_Yard", "Shaolin/Flagstone_Practice_Yard", "Shaolin/Training_Stone",
        "Shaolin/Main_Court", "Shaolin/Stele_Base", "Shaolin/Low_Stone_Pagoda"};
    constexpr std::string_view shaolinHall[]{"Shaolin/Sect_Plaque", "Shaolin/Crest_Panel", "Shaolin/Hanging_Cloth", "Shaolin/Hanging_Lantern",
        "Shaolin/Stone_Pagoda", "Shaolin/Drum_Tower"};
    constexpr std::string_view clanGate[]{"HuiXu/Village_Paifang", "HuiXu/Village_Marker", "HuiXu/Guard_House", "HuiXu/Side_Gate",
        "HuiXu/High_Tiled_Wall", "HuiXu/Sect_Flag"};
    constexpr std::string_view clanCourt[]{"HuiXu/Guest_Court", "HuiXu/Ritual_Court", "HuiXu/Walled_Outdoor_Court",
        "HuiXu/Ancestral_Gate_Shut", "HuiXu/Low_Stone_Wall", "HuiXu/Laundry_Bench"};
    constexpr std::string_view clanHall[]{"HuiXu/Sect_Plaque", "HuiXu/Crest_Panel", "HuiXu/Hanging_Cloth", "HuiXu/Hanging_Lantern",
        "HuiXu/House_Back_Wall", "HuiXu/House_Side_Wall"};
    constexpr std::string_view clanService[]{"HuiXu/Granary", "HuiXu/Inn", "HuiXu/Servant_Quarters", "HuiXu/Shop", "HuiXu/Workshop"};
    constexpr std::string_view training[]{"Props/Weapon_Rack", "Props/Training_Pillar", "Props/Training_Stone", "Props/Sandbag_Stand",
        "Props/Wooden_Dummy", "Props/Stone_Lantern"};
    constexpr std::string_view ritual[]{"Props/Ritual_Table", "Props/Incense_Burner", "Props/Candlestick", "Props/Stele",
        "Props/Bell", "Props/Drum", "Props/Brazier"};
    if (use == Gate)
    {
        switch (style)
        {
        case CompoundStyle::Wudang: return Pick(wudangGate, seed);
        case CompoundStyle::Shaolin: return Pick(shaolinGate, seed);
        case CompoundStyle::Huizhou: return Pick(clanGate, seed);
        default: return "Road/Waymark_Post";
        }
    }
    const bool commonProp = (seed % 3) == 0;
    const auto variant = seed / 3;
    if (IsCompoundCourt(use))
    {
        if (!commonProp)
        {
            switch (style)
            {
            case CompoundStyle::Wudang: return Pick(wudangCourt, variant);
            case CompoundStyle::Shaolin: return Pick(shaolinCourt, variant);
            case CompoundStyle::Huizhou: return Pick(clanCourt, variant);
            default: break;
            }
        }
        return Pick(training, variant);
    }
    if (use == Hall)
    {
        if (!commonProp)
        {
            switch (style)
            {
            case CompoundStyle::Wudang: return Pick(wudangHall, variant);
            case CompoundStyle::Shaolin: return Pick(shaolinHall, variant);
            case CompoundStyle::Huizhou: return Pick(clanHall, variant);
            default: break;
            }
        }
        return Pick(ritual, variant);
    }
    if (!commonProp && style == CompoundStyle::Wudang) return Pick(wudangService, variant);
    if (!commonProp && style == CompoundStyle::Huizhou) return Pick(clanService, variant);
    return SettlementProp(CityUse::Housing, variant);
}

std::string_view SettlementProp(CityUse use, std::uint64_t seed)
{
    constexpr std::string_view market[]{"Props/Display_Crate", "Props/Display_Shelf", "Props/Market_Scale", "Props/Sign_Stand",
        "Props/Stall_Canopy", "Props/Wrapped_Goods", "Props/Hand_Cart", "Props/Hitching_Post", "Props/Street_Lantern"};
    constexpr std::string_view household[]{"Props/Barrel", "Props/Basin", "Props/Basket", "Props/Crate", "Props/Firewood",
        "Props/Grain_Drying_Rack", "Props/Herb_Drying_Rack", "Props/Jar", "Props/Sack", "Props/Stacking_Rack", "Props/Warehouse_Stack",
        "Props/Water_Jug", "Props/Well", "Props/Wood_Stacking_Stand", "Props/Work_Table", "Village/Timber_Fence"};
    constexpr std::string_view street[]{"Road/Beacon", "Road/Rest_Pavilion", "Road/Wayfinding_Sign", "Road/Waymark_Post",
        "Props/Street_Lantern", "Props/Trail_Stone_Marker"};
    if (use == CityUse::Market || use == CityUse::Shops) return Pick(market, seed);
    if (use == CityUse::Street || use == CityUse::SouthGate) return Pick(street, seed);
    return Pick(household, seed);
}
}
