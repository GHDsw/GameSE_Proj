#include "CityPrototypeView.h"
#include "../Scene/CityBuildingActor.h"
#include "../Scene/CityPublicSpaceActor.h"
#include "CityDiagnostics.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>

namespace world
{
namespace
{
constexpr std::size_t kMaximumComparisonCities = 4;

bool Project(const FloatingOrigin& origin, WorldPosition position, WorldPosition camera,
    float scale, ScreenPoint& result)
{
    float x, z, cx, cz;
    if (!origin.TryToLocal(position, x, z) || !origin.TryCameraToLocal(camera, cx, cz)) return false;
    result = ProjectGround(x - cx, z - cz, scale);
    return true;
}

class GroundCellActor final : public Actor
{
public:
    GroundCellActor(const UrbanCell& cell, std::int64_t meters, ActorColor color)
        : Actor(cell.position, static_cast<float>(meters), color) {}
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

class ParcelAreaActor final : public Actor
{
public:
    ParcelAreaActor(CityRectangle bounds, ActorColor color, bool parcel)
        : Actor(bounds.minimum, 1.0f, color), bounds_(bounds), parcel_(parcel) {}
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float scale, int viewport) const override
    {
        const double width = TransportCoordinateDelta(bounds_.minimum.x, bounds_.maximum.x);
        const double depth = TransportCoordinateDelta(bounds_.minimum.z, bounds_.maximum.z);
        // Parcel detail is suppressed while zoomed out; coarse buildable
        // regions remain visible instead of submitting sub-pixel lot quads.
        if ((std::min)(width, depth) * scale < (parcel_ ? 6.0 : 2.0)) return;
        WorldPosition minimum = bounds_.minimum, maximum = bounds_.maximum;
        if (parcel_ && (!TryMove(minimum, 1, 1, minimum) || !TryMove(maximum, -1, -1, maximum))) return;
        const WorldPosition positions[4] = { minimum, { maximum.x, minimum.z }, maximum,
            { minimum.x, maximum.z } };
        ScreenPoint corners[4];
        for (int i = 0; i < 4; ++i)
            if (!Project(origin, positions[i], camera, scale, corners[i])) return;
        if (!IntersectsViewport(corners, viewport, viewport)) return;
        const auto color = Color();
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    }
private:
    CityRectangle bounds_;
    bool parcel_;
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

ActorColor DistrictColor(const UrbanDistrict& district)
{
    ActorColor color = { 0.35f, 0.32f, 0.18f, 1.0f };
    switch (district.type)
    {
    case DistrictType::Commercial: color = { 0.12f, 0.35f, 0.5f, 1.0f }; break;
    case DistrictType::ResidentialHigh: color = { 0.35f, 0.55f, 0.4f, 1.0f }; break;
    case DistrictType::ResidentialLow: color = { 0.3f, 0.28f, 0.22f, 1.0f }; break;
    case DistrictType::Industrial: color = { 0.32f, 0.38f, 0.12f, 1.0f }; break;
    case DistrictType::Corporate: color = { 0.4f, 0.23f, 0.58f, 1.0f }; break;
    case DistrictType::Slum: color = { 0.24f, 0.16f, 0.17f, 1.0f }; break;
    case DistrictType::Entertainment: color = { 0.5f, 0.18f, 0.38f, 1.0f }; break;
    case DistrictType::Logistics: color = { 0.44f, 0.28f, 0.12f, 1.0f }; break;
    case DistrictType::Government: color = { 0.27f, 0.4f, 0.5f, 1.0f }; break;
    default: break;
    }
    return color;
}
}

void CityPrototypeView::Request(const TerrainGenerator& terrain, const CityGenerator& cities,
    const TransportGenerator& transport, CitySampleKind sample)
{
    if (pending_.valid()) return;
    sampleCursor_ = sample;
    pending_ = std::async(std::launch::async, [&terrain, &cities, &transport, sample]()
    {
        Result result;
        result.sample = sample;
        const int span = TransportParameters{}.planningRegionMacroRegions;
        std::vector<CityAnchor> anchors;
        for (int z = 0; z < span; ++z)
            for (int x = 0; x < span; ++x)
            {
                std::vector<CityAnchor> region;
                if (!cities.TryGenerateMacroRegion({ x, z }, region))
                { result.report = "City sample: representative settlement discovery failed.\n"; return result; }
                for (const auto& city : region)
                {
                    const auto sample = terrain.Sample(city.position);
                    if (!sample.ocean && !sample.river) anchors.push_back(city);
                }
            }
        const auto* representative = SelectCitySample(anchors, sample);
        if (!representative)
        { result.report = "City sample: no eligible land city for the requested category. Previous scene is preserved.\n"; return result; }
        TransportNetwork network;
        if (!transport.TryGenerateMacroRegion(GridAt(representative->position, kMacroRegionSize),
            network)) { result.report = "City sample: representative transport preparation failed.\n"; return result; }
        const auto start = std::chrono::steady_clock::now();
        result.success = CityLayoutGenerator(terrain).TryGenerate(*representative, network, result.layout);
        if (result.success)
        {
            const auto issues = AuditCityLayout(result.layout);
            const auto diagnostics = AnalyzeCity(result.layout);
            result.summary = SummarizeCity(result.layout, diagnostics, issues.size());
            result.observations = diagnostics.observations.size();
            result.report = FormatCityDiagnostics(result.layout, diagnostics, issues);
            result.report += "\nGeneration and diagnostics (ms): " + std::to_string(
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count()) + '\n';
            if (!issues.empty())
            {
                std::cerr << "City prototype audit: " << issues.front() << '\n';
                result.success = false;
            }
        }
        else result.report = "City sample: city layout generation failed for city " + std::to_string(representative->id)
            + ". Previous scene is preserved; no partial layout is reported as valid.\n";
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
    {
        lastReport_ = std::string("City sample generation exception: ") + error.what() + '\n';
        WriteDiagnostics();
        std::cerr << "City prototype generation failed: " << error.what() << '\n'; return false;
    }
    if (result.success)
    {
        const auto existing = std::find_if(comparisonSummaries_.begin(), comparisonSummaries_.end(),
            [&](const CityComparisonSummary& s) { return s.city == result.summary.city; });
        if (existing != comparisonSummaries_.end()) *existing = result.summary;
        else
        {
            if (comparisonSummaries_.size() >= kMaximumComparisonCities)
                comparisonSummaries_.erase(comparisonSummaries_.begin());
            comparisonSummaries_.push_back(result.summary);
        }
    }
    lastReport_ = std::move(result.report);
    WriteDiagnostics();
    if (!result.success) { std::cerr << "City prototype generation failed.\n"; return false; }
    observations_ = result.observations;
    groundScene_.Clear(); parcelScene_.Clear(); publicSpaceScene_.Clear();
    streetScene_.Clear(); buildingScene_.Clear(); markerScene_.Clear();
    layout_ = std::move(result.layout);
    sampleKind_ = result.sample;
    inspectionTargets_ = CityInspectionTargets(layout_);
    inspectionIndex_ = 0; inspectionSelected_ = false;
    inspectionScene_.Clear();
    std::map<std::uint64_t, ActorColor> districtColors;
    for (const auto& district : layout_.districts)
        districtColors.emplace(district.id, DistrictColor(district));
    for (const auto& cell : layout_.cells)
        groundScene_.AddRootActor(std::make_unique<GroundCellActor>(cell, layout_.cellMeters,
            districtColors.at(cell.district)));
    for (const auto& block : layout_.blocks)
    {
        auto color = districtColors.at(block.district);
        color.red += 0.04f; color.green += 0.04f; color.blue += 0.04f;
        for (const auto& area : block.buildableAreas)
            parcelScene_.AddRootActor(std::make_unique<ParcelAreaActor>(area, color, false));
    }
    for (const auto& lot : layout_.lots)
    {
        if (lot.publicSpace != 0) continue;
        auto color = districtColors.at(lot.district);
        const float tint = 0.09f + static_cast<float>(Mix64(lot.id) % 4) * 0.025f;
        color.red += tint; color.green += tint; color.blue += tint;
        parcelScene_.AddRootActor(std::make_unique<ParcelAreaActor>(lot.bounds, color, true));
    }
    std::map<std::uint64_t, float> spaceWealth;
    for (const auto& district : layout_.districts) spaceWealth.emplace(district.id, district.wealth);
    for (const auto& space : layout_.publicSpaces)
        publicSpaceScene_.AddRootActor(std::make_unique<CityPublicSpaceActor>(space, spaceWealth.at(space.district)));
    for (const auto& ring : layout_.boundary)
        for (std::size_t i = 0; i < ring.size(); ++i)
            streetScene_.AddRootActor(std::make_unique<CityLineActor>(ring[i], ring[(i + 1) % ring.size()],
                5.0f, ActorColor{ 0.15f, 0.85f, 0.9f, 1.0f }));
    std::map<std::uint64_t, WorldPosition> nodes;
    for (const auto& node : layout_.roadNodes) nodes.emplace(node.id, node.position);
    for (const auto& edge : layout_.roads)
    {
        const bool arterial = edge.roadClass == UrbanRoadClass::Arterial;
        const bool collector = edge.roadClass == UrbanRoadClass::Collector;
        streetScene_.AddRootActor(std::make_unique<CityLineActor>(nodes.at(edge.a), nodes.at(edge.b),
            static_cast<float>(UrbanRoadWidthMeters(edge.roadClass)),
            arterial ? ActorColor{ 0.65f, 0.7f, 0.8f, 1.0f } :
                (collector ? ActorColor{ 0.85f, 0.68f, 0.4f, 1.0f } :
                    ActorColor{ 0.42f, 0.47f, 0.52f, 1.0f })));
    }
    std::map<std::uint64_t, float> wealth;
    for (const auto& district : layout_.districts) wealth.emplace(district.id, district.wealth);
    std::vector<const CityBuilding*> buildings;
    for (const auto& building : layout_.buildings) buildings.push_back(&building);
    const auto depth = [&](const CityBuilding& b)
    { return TransportCoordinateDelta(layout_.anchor.position.x, b.footprint.maximum.x)
        + TransportCoordinateDelta(layout_.anchor.position.z, b.footprint.maximum.z); };
    std::sort(buildings.begin(), buildings.end(), [&](const CityBuilding* a, const CityBuilding* b)
    { const double da = depth(*a), db = depth(*b); return da != db ? da > db : a->id < b->id; });
    for (const auto* building : buildings)
        buildingScene_.AddRootActor(std::make_unique<CityBuildingActor>(*building,
            layout_.anchor.profile.primaryIndustry, wealth.at(building->district)));
    for (const auto& block : layout_.blocks)
        markerScene_.AddRootActor(std::make_unique<Actor>(block.labelPosition, 3.0f,
            ActorColor{ 0.8f, 0.85f, 0.9f, 1.0f }));
    for (const auto& center : layout_.centers)
        markerScene_.AddRootActor(std::make_unique<Actor>(center.position, 10.0f, CenterColor(center.type)));
    ready_ = true;
    arrival = layout_.anchor.position;
    int contracts = 0, clinics = 0, retail = 0, headquarters = 0;
    for (const auto& building : layout_.buildings)
    {
        contracts += building.use == BuildingUse::ContractOffice;
        clinics += building.use == BuildingUse::Clinic;
        retail += building.use == BuildingUse::Retail;
        headquarters += building.headquarters;
    }
    std::cout << "City sample city " << layout_.anchor.id << " | cells " << layout_.cells.size()
        << " | rings " << layout_.boundary.size() << " | centers " << layout_.centers.size()
        << " | districts " << layout_.districts.size()
        << " | blocks " << layout_.blocks.size()
        << " | lots " << layout_.lots.size()
        << " | buildings " << layout_.buildings.size()
        << " | public spaces " << layout_.publicSpaces.size()
        << " | HQ " << headquarters << " | contracts " << contracts
        << " | clinics " << clinics << " | retail " << retail
        << " | roads " << layout_.roads.size() << " | gateways " << layout_.gateways.size()
        << " | growth limited " << layout_.growthLimited << '\n';
    if (layout_.anchor.type >= SettlementType::City && (contracts < 3 || headquarters == 0))
        std::cerr << "City sample: additional suitable parcels are needed for city landmarks/services.\n";
    return true;
}

bool CityPrototypeView::FocusFacility(WorldPosition& arrival, bool reverse)
{
    if (!ready_ || inspectionTargets_.empty()) return false;
    inspectionIndex_ = NextCityInspectionIndex(inspectionTargets_.size(),
        inspectionSelected_ ? inspectionIndex_ : inspectionTargets_.size(), reverse);
    inspectionSelected_ = true;
    const auto& target = inspectionTargets_[inspectionIndex_];
    arrival = target.position;
    inspectionScene_.Clear();
    const ActorColor highlight = { 1.0f, 0.9f, 0.15f, 1.0f };
    inspectionScene_.AddRootActor(std::make_unique<CityLineActor>(target.position,
        target.entrance, 2.0f, highlight));
    inspectionScene_.AddRootActor(std::make_unique<Actor>(target.entrance, 10.0f, highlight));
    return true;
}

void CityPrototypeView::WriteDiagnostics() const
{
    if (lastReport_.empty()) { std::cout << "City report unavailable. Press C to generate a city first.\n"; return; }
    try
    {
        namespace fs = std::filesystem;
        const auto working = fs::current_path();
        auto root = working;
        while (!fs::is_regular_file(root / "SimpleGame.sln"))
        {
            const auto parent = root.parent_path();
            if (parent == root || parent.empty()) { root = working; break; }
            root = parent;
        }
        const auto path = root / ".build" / "phase6" / "city_report.txt";
        fs::create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (file) file << "\xEF\xBB\xBF" << lastReport_;
        file.close();
        if (!file) { std::cerr << "City report could not be written: " << path.u8string() << '\n'; return; }
        std::cout << "City diagnostics: " << path.u8string() << '\n';
        if (!comparisonSummaries_.empty())
        {
            const auto comparisonPath = path.parent_path() / "city_comparison.txt";
            std::ofstream comparison(comparisonPath, std::ios::binary | std::ios::trunc);
            if (comparison) comparison << "\xEF\xBB\xBF" << FormatCityComparison(comparisonSummaries_);
            comparison.close();
            if (!comparison) std::cerr << "City comparison could not be written: " << comparisonPath.u8string() << '\n';
            else std::cout << "City comparison: " << comparisonPath.u8string() << '\n';
        }
    }
    catch (const std::exception& error)
    { std::cerr << "City report write failed: " << error.what() << '\n'; }
}

void CityPrototypeView::Render(Renderer& renderer, const FloatingOrigin& origin,
    WorldPosition camera, float pixelsPerMeter, int viewportSize) const
{
    if (!ready_ || pixelsPerMeter < 0.015625f) return;
    const auto layers = LayersForCityView(viewMode_);
    groundScene_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
    if (layers.parcels)
        parcelScene_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
    if (layers.publicSpaces)
        publicSpaceScene_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
    streetScene_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
    if (layers.buildings)
        buildingScene_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
    markerScene_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
    inspectionScene_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
}
}
