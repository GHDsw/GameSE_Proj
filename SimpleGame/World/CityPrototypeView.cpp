#include "CityPrototypeView.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <iostream>
#include <map>

namespace world
{
namespace
{
bool Project(const FloatingOrigin& origin, WorldPosition position, WorldPosition camera,
    float scale, ScreenPoint& result)
{
    float x, z, cx, cz;
    if (!origin.TryToLocal(position, x, z) || !origin.TryToLocal(camera, cx, cz)) return false;
    result = ProjectGround(x - cx, z - cz, scale);
    return true;
}

class GroundCellActor final : public Actor
{
public:
    GroundCellActor(const UrbanCell& cell, std::int64_t meters)
        : Actor(cell.position, static_cast<float>(meters),
            { 0.11f + cell.flatness * 0.05f, 0.14f, 0.19f, 1.0f }) {}
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float scale, int viewport) const override
    {
        ScreenPoint center;
        if (!Project(origin, Position(), camera, scale, center)) return;
        const float half = Size() * 0.5f;
        ScreenPoint corners[4] = { ProjectGround(-half, -half, scale),
            ProjectGround(half, -half, scale), ProjectGround(half, half, scale),
            ProjectGround(-half, half, scale) };
        for (auto& corner : corners) { corner.x += center.x; corner.y += center.y; }
        if (!IntersectsViewport(corners, viewport, viewport)) return;
        const auto color = Color();
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    }
};

class CityLineActor final : public Actor
{
public:
    CityLineActor(WorldPosition a, WorldPosition b, float meters, ActorColor color)
        : Actor(a, meters, color), end_(b) {}
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float scale, int viewport) const override
    {
        ScreenPoint a, b;
        if (!Project(origin, Position(), camera, scale, a)
            || !Project(origin, end_, camera, scale, b)) return;
        const float dx = b.x - a.x, dy = b.y - a.y;
        const float length = std::hypot(dx, dy);
        if (length < 0.001f) return;
        const float half = (std::max)(1.0f, Size() * scale) * 0.5f;
        const float nx = -dy * half / length, ny = dx * half / length;
        const ScreenPoint corners[4] = { { a.x + nx, a.y + ny }, { b.x + nx, b.y + ny },
            { b.x - nx, b.y - ny }, { a.x - nx, a.y - ny } };
        if (!IntersectsViewport(corners, viewport, viewport)) return;
        const auto color = Color();
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    }
private:
    WorldPosition end_;
};

ActorColor CenterColor(UrbanCenterType type)
{
    switch (type)
    {
    case UrbanCenterType::Downtown: return { 1.0f, 0.95f, 0.75f, 1.0f };
    case UrbanCenterType::TransitHub: return { 1.0f, 0.55f, 0.15f, 1.0f };
    case UrbanCenterType::CorporateCenter: return { 0.75f, 0.35f, 1.0f, 1.0f };
    case UrbanCenterType::IndustrialCenter: return { 0.35f, 0.85f, 0.45f, 1.0f };
    case UrbanCenterType::CommercialCenter: return { 0.2f, 0.75f, 1.0f, 1.0f };
    default: return { 0.85f, 0.55f, 0.6f, 1.0f };
    }
}
}

void CityPrototypeView::Request(const TerrainGenerator& terrain, const CityGenerator& cities,
    const TransportGenerator& transport)
{
    if (pending_.valid()) return;
    pending_ = std::async(std::launch::async, [&terrain, &cities, &transport]()
    {
        Result result;
        const int span = TransportParameters{}.planningRegionMacroRegions;
        std::vector<CityAnchor> anchors;
        for (int z = 0; z < span; ++z)
            for (int x = 0; x < span; ++x)
            {
                std::vector<CityAnchor> region;
                if (!cities.TryGenerateMacroRegion({ x, z }, region)) return result;
                for (const auto& city : region)
                {
                    const auto sample = terrain.Sample(city.position);
                    if (!sample.ocean && !sample.river) anchors.push_back(city);
                }
            }
        const auto* representative = SelectRegionalRepresentative(anchors);
        if (!representative) return result;
        TransportNetwork network;
        if (!transport.TryGenerateMacroRegion(GridAt(representative->position, kMacroRegionSize),
            network)) return result;
        result.success = CityLayoutGenerator(terrain).TryGenerate(*representative, network, result.layout);
        if (result.success)
        {
            const auto issues = AuditCityLayout(result.layout);
            if (!issues.empty())
            {
                std::cerr << "City prototype audit: " << issues.front() << '\n';
                result.success = false;
            }
        }
        return result;
    });
}

bool CityPrototypeView::Update(WorldPosition& arrival)
{
    if (!pending_.valid()
        || pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
    Result result;
    try { result = pending_.get(); }
    catch (const std::exception& error)
    { std::cerr << "City prototype generation failed: " << error.what() << '\n'; return false; }
    if (!result.success) { std::cerr << "City prototype generation failed.\n"; return false; }
    scene_.Clear();
    layout_ = std::move(result.layout);
    for (const auto& cell : layout_.cells)
        scene_.AddRootActor(std::make_unique<GroundCellActor>(cell, layout_.cellMeters));
    for (const auto& ring : layout_.boundary)
        for (std::size_t i = 0; i < ring.size(); ++i)
            scene_.AddRootActor(std::make_unique<CityLineActor>(ring[i], ring[(i + 1) % ring.size()],
                5.0f, ActorColor{ 0.15f, 0.85f, 0.9f, 1.0f }));
    std::map<std::uint64_t, WorldPosition> nodes;
    for (const auto& node : layout_.roadNodes) nodes.emplace(node.id, node.position);
    for (const auto& edge : layout_.roads)
        scene_.AddRootActor(std::make_unique<CityLineActor>(nodes.at(edge.a), nodes.at(edge.b),
            16.0f, ActorColor{ 0.65f, 0.7f, 0.8f, 1.0f }));
    for (const auto& center : layout_.centers)
        scene_.AddRootActor(std::make_unique<Actor>(center.position, 10.0f, CenterColor(center.type)));
    ready_ = true;
    arrival = layout_.anchor.position;
    std::cout << "Phase5 city " << layout_.anchor.id << " | cells " << layout_.cells.size()
        << " | rings " << layout_.boundary.size() << " | centers " << layout_.centers.size()
        << " | roads " << layout_.roads.size() << " | gateways " << layout_.gateways.size()
        << " | growth limited " << layout_.growthLimited << '\n';
    return true;
}

void CityPrototypeView::Render(Renderer& renderer, const FloatingOrigin& origin,
    WorldPosition camera, float pixelsPerMeter, int viewportSize) const
{
    if (ready_ && pixelsPerMeter >= 0.015625f)
        scene_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
}
}
