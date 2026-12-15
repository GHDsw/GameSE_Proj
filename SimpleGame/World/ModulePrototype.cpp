#include "stdafx.h"
#include "ModulePrototype.h"
#include "NationalAtlas.h"
#include "TerrainOcclusion.h"
#include "TerrainPresentation.h"
#include "WuyiMap.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace wuxia
{
namespace
{
constexpr float depthRange = 16384;
constexpr int previewModules = 5, renderBlockModules = 8;
constexpr int continuousBlock = villageRegionSize;
constexpr int continuousRadius = 2;
constexpr double walkSpeed = 5.0, runSpeed = 9.0;
constexpr ActorColor schoolColor{0.57f,0.86f,0.39f,1};
constexpr double pi = 3.14159265358979323846;
constexpr double halfModule = moduleSize * 0.5, rampStart = halfModule - rampDepth;
constexpr std::array tileCuts{-halfModule, -rampStart, -portalHalfWidth, portalHalfWidth, rampStart, halfModule};

template<class Blocks, class Visit>
void VisitResidentBlocks(Blocks& blocks, ContinuousWorld::Cell center, int radius, Visit visit)
{
    for (int dy = -radius; dy <= radius; ++dy) for (int dx = -radius; dx <= radius; ++dx)
    {
        const auto block = blocks.find({center.first + dx, center.second + dy});
        if (block != blocks.end()) for (auto& resident : block->second) visit(resident);
    }
}

struct Vertex { Point point; double height; };
using Face = std::array<Vertex, 4>;
using RenderTint = ActorColor;
using GroundMaterial = Renderer::GroundMaterial;
RenderTint Shade(RenderTint color, float light)
{ return {color.red * light, color.green * light, color.blue * light, color.alpha}; }
RenderTint TerrainTint(TerrainKind kind)
{
    constexpr std::array<RenderTint, 5> palette{{{0.35f, 0.52f, 0.34f, 1}, {0.48f, 0.52f, 0.29f, 1},
        {0.54f, 0.45f, 0.32f, 1}, {0.27f, 0.43f, 0.44f, 1}, {0.55f, 0.49f, 0.45f, 1}}};
    return palette[static_cast<unsigned>(kind)];
}

Face FlatFace(Rect rect, double height)
{
    return {{{{rect.left, rect.bottom}, height}, {{rect.right, rect.bottom}, height},
        {{rect.right, rect.top}, height}, {{rect.left, rect.top}, height}}};
}

template<class Draw>
void Plate(Rect rect, double height, RenderTint color, Draw draw)
{
    draw(FlatFace(rect, height), color);
}

Point PortalPoint(const ModuleMap& map, std::size_t cell, int direction, double inward, double along)
{
    auto point = map.Edge(cell, direction, inward);
    point.x += directionY[direction] * along;
    point.y -= directionX[direction] * along;
    return point;
}

template<class Draw>
void ForEachFlatTileRect(const ModuleMap& map, std::size_t cell, Draw draw)
{
    std::array<bool, 4> ramps{};
    for (int d = North; d <= West; ++d) ramps[d] = map.Seam(cell, d) == SeamKind::Ramp;
    const auto center = map.Center(cell);
    for (std::size_t x = 1; x < tileCuts.size(); ++x)
        for (std::size_t y = 1; y < tileCuts.size(); ++y)
        {
            if ((x == 3 && ((y == 1 && ramps[South]) || (y == 5 && ramps[North])))
                || (y == 3 && ((x == 1 && ramps[West]) || (x == 5 && ramps[East])))) continue;
            draw(Rect{center.x + tileCuts[x - 1], center.y + tileCuts[y - 1],
                center.x + tileCuts[x], center.y + tileCuts[y]});
        }
}

Face TileRamp(const ModuleMap& map, std::size_t cell, int d)
{
    const double level = map.Level(cell), seam = (level + map.Level(*map.Neighbor(cell, d))) * 0.5;
    return {{{PortalPoint(map,cell,d,rampDepth,-portalHalfWidth), level},
        {PortalPoint(map,cell,d,rampDepth,portalHalfWidth), level},
        {PortalPoint(map,cell,d,0,portalHalfWidth), seam},
        {PortalPoint(map,cell,d,0,-portalHalfWidth), seam}}};
}

template<class Draw>
void Wall(Point a, Point b, double lowA, double lowB, double highA, double highB, RenderTint color, Draw draw)
{ draw({{{a, lowA}, {b, lowB}, {b, highB}, {a, highA}}}, color); }

template<class Draw>
void Box(Rect rect, double low, double high, RenderTint color, Draw draw)
{
    const Point a{rect.left, rect.bottom}, b{rect.right, rect.bottom}, c{rect.right, rect.top}, d{rect.left, rect.top};
    Wall(a, b, low, low, high, high, Shade(color, 0.74f), draw);
    Wall(b, c, low, low, high, high, Shade(color, 0.64f), draw);
    Wall(c, d, low, low, high, high, Shade(color, 0.74f), draw);
    Wall(d, a, low, low, high, high, Shade(color, 0.64f), draw);
    Plate(rect, high, color, draw);
}

struct CompoundPalette { RenderTint stone, wall, roof; };
CompoundBuilding CampBuilding(BanditKind kind)
{ return {{}, kind == BanditKind::River ? 2.3 : 3.4, 1.2}; }
constexpr std::array<CompoundPalette, 6> compoundPalettes{{
    {{0.61f,0.67f,0.65f,1}, {0.63f,0.28f,0.19f,1}, {0.20f,0.34f,0.34f,1}},
    {{0.70f,0.61f,0.48f,1}, {0.68f,0.34f,0.19f,1}, {0.50f,0.30f,0.16f,1}},
    {{0.56f,0.58f,0.60f,1}, {0.84f,0.82f,0.73f,1}, {0.20f,0.23f,0.27f,1}},
    {{0.59f,0.51f,0.41f,1}, {0.64f,0.47f,0.36f,1}, {0.42f,0.23f,0.17f,1}},
    {{0.55f,0.47f,0.34f,1}, {0.56f,0.43f,0.32f,1}, {0.34f,0.39f,0.23f,1}},
    {{0.52f,0.59f,0.61f,1}, {0.60f,0.54f,0.40f,1}, {0.23f,0.31f,0.43f,1}}
}};

template<class Draw>
void DrawCompoundBuilding(Rect rect, double ground, const CompoundBuilding& building,
    const CompoundPalette& palette, Draw draw)
{
    const double eave = ground + building.wallHeight;
    Box(rect, ground, ground + 0.32, palette.stone, draw);
    Box(rect, ground + 0.32, eave, palette.wall, draw);
    Box(rect, eave, eave + 0.22, Shade(palette.roof, 0.78f), draw);
    const bool wide = rect.right - rect.left > rect.top - rect.bottom;
    const double mx = (rect.left + rect.right) * 0.5, my = (rect.bottom + rect.top) * 0.5;
    const double base = eave + 0.22, ridge = base + building.roofHeight;
    const std::array<Point, 4> corners{{{rect.left,rect.bottom}, {rect.right,rect.bottom},
        {rect.right,rect.top}, {rect.left,rect.top}}};
    const std::array<Point, 4> peaks = wide
        ? std::array<Point, 4>{{{rect.left,my},{rect.right,my},{rect.right,my},{rect.left,my}}}
        : std::array<Point, 4>{{{mx,rect.bottom},{mx,rect.bottom},{mx,rect.top},{mx,rect.top}}};
    for (std::size_t i = 0; i < corners.size(); ++i)
    {
        const auto next = (i + 1) % corners.size();
        draw({{{corners[i],base}, {corners[next],base}, {peaks[next],ridge}, {peaks[i],ridge}}},
            Shade(palette.roof, i < 2 ? 1.12f : 0.84f));
    }
}

Renderer::SurfaceVertex ToWorldVertex(Vertex v, RenderTint color)
{
    const auto x = static_cast<float>(v.point.x), y = static_cast<float>(v.point.y), h = static_cast<float>(v.height);
    return {world::ProjectElevated(x, y, h, 1), world::TerrainViewDepth(x, y, h),
        color.red, color.green, color.blue, color.alpha};
}

auto TileFooting(const ModuleMap& map, std::size_t cell, world::WorldPosition anchor)
{
    constexpr auto divisions = tileCuts.size() - 1;
    std::array<world::OcclusionTriangle, 2 * divisions * divisions> triangles;
    std::size_t nextTriangle = 0;
    const auto project = [&](Vertex vertex)
    {
        vertex.point.x -= anchor.x;
        vertex.point.y -= anchor.z;
        const auto projected = ToWorldVertex(vertex, {});
        return world::OcclusionVertex{projected.point, projected.depth};
    };
    const auto append = [&](const Face& face)
    {
        const auto a = project(face[0]), b = project(face[1]), c = project(face[2]), d = project(face[3]);
        triangles[nextTriangle++] = {a, b, c};
        triangles[nextTriangle++] = {a, c, d};
    };
    const auto level = map.Level(cell);
    ForEachFlatTileRect(map, cell, [&](Rect rect) { append(FlatFace(rect, level)); });
    for (int d = North; d <= West; ++d)
        if (map.Seam(cell, d) == SeamKind::Ramp) append(TileRamp(map, cell, d));
    return triangles;
}

struct VisibilityProbe { world::ScreenPoint point; float depth; };

std::optional<float> TriangleDepthAt(const Renderer::SurfaceVertex& a, const Renderer::SurfaceVertex& b,
    const Renderer::SurfaceVertex& c, world::ScreenPoint point)
{
    const float bx = b.point.x - a.point.x, by = b.point.y - a.point.y;
    const float cx = c.point.x - a.point.x, cy = c.point.y - a.point.y;
    const float px = point.x - a.point.x, py = point.y - a.point.y;
    const float area = bx * cy - by * cx;
    if (std::abs(area) < 1e-5f) return {};
    const float u = (px * cy - py * cx) / area;
    const float v = (bx * py - by * px) / area;
    if (u < 0 || v < 0 || u + v > 1) return {};
    return a.depth + u * (b.depth - a.depth) + v * (c.depth - a.depth);
}

bool TriangleCovers(const Renderer::SurfaceVertex& a, const Renderer::SurfaceVertex& b,
    const Renderer::SurfaceVertex& c, const VisibilityProbe& probe)
{
    const auto depth = TriangleDepthAt(a, b, c, probe.point);
    return depth && *depth < probe.depth - 0.12f;
}

std::array<VisibilityProbe, 12> PlayerProbes(Point player, double height, world::WorldPosition anchor)
{
    std::array<VisibilityProbe, 12> probes{};
    std::size_t index = 0;
    for (const float elevation : {0.08f, 0.55f, 1.1f, 1.68f})
    {
        const float width = elevation < 0.1f ? 0.72f : elevation > 1.4f ? 0.22f : 0.35f;
        for (const float lateral : {-width, 0.0f, width})
        {
            const auto vertex = ToWorldVertex({{player.x - anchor.x + lateral, player.y - anchor.z - lateral},
                height + elevation}, {});
            probes[index++] = {vertex.point, vertex.depth};
        }
    }
    return probes;
}

bool MeshCoversPlayer(const std::vector<Renderer::SurfaceVertex>& mesh,
    const std::array<VisibilityProbe, 12>& probes)
{
    for (const auto& probe : probes)
        for (std::size_t i = 0; i < mesh.size(); i += 3)
            if (TriangleCovers(mesh[i], mesh[i + 1], mesh[i + 2], probe)) return true;
    return false;
}

void DrawFace(Renderer& renderer, const Face& face, RenderTint color, const world::CameraView& camera, double height)
{
    const double x0 = camera.position.x + static_cast<double>(camera.offset.x);
    const double y0 = camera.position.z + static_cast<double>(camera.offset.z);
    std::array<Renderer::SurfaceVertex, 4> vertices{};
    for (std::size_t i = 0; i < face.size(); ++i)
    {
        const float x = static_cast<float>(face[i].point.x - x0), y = static_cast<float>(face[i].point.y - y0);
        const float h = static_cast<float>(face[i].height - height);
        vertices[i] = {world::ProjectElevated(x, y, h, camera.pixelsPerMeter),
            0.5f + world::TerrainViewDepth(x, y, h) / depthRange, color.red, color.green, color.blue, color.alpha};
    }
    renderer.DrawSurfaceQuad(vertices);
}

template<class Emit>
void DrawFigureMesh(Renderer& renderer, const world::CameraView& camera, Point player, double height,
    Point position, double ground, bool canOcclude, Emit emit)
{
    const auto draw = [&](const Face& face, RenderTint color) { DrawFace(renderer, face, color, camera, height); };
    const auto screen = world::ProjectElevated(static_cast<float>(position.x - player.x),
        static_cast<float>(position.y - player.y), static_cast<float>(ground - height), 1);
    if (!canOcclude || std::abs(screen.x) > 3 || std::abs(screen.y) > 4)
    {
        emit(draw);
        return;
    }

    std::vector<Renderer::SurfaceVertex> mesh;
    const auto append = [&](const Face& face, RenderTint color)
    {
        for (int index : {0, 1, 2, 0, 2, 3})
        {
            auto vertex = face[index];
            vertex.point.x -= camera.position.x;
            vertex.point.y -= camera.position.z;
            mesh.push_back(ToWorldVertex(vertex, color));
        }
    };
    emit(append);
    if (MeshCoversPlayer(mesh, PlayerProbes(player, height, camera.position)))
    {
        const auto view = world::MakeTerrainViewTransform(camera.position, camera, static_cast<float>(height), depthRange);
        renderer.DeferActorOccluder(mesh, view);
    }
    else emit(draw);
}

NpcPose FighterPose(const combat::Fighter* fighter, Point facing, NpcMotion locomotion,
    float seconds, ActorColor coat)
{
    NpcPose pose{NpcBody::MartialArtist, locomotion, facing, seconds, 1.88f, coat};
    if (!fighter) return pose;
    if (fighter->action.slot >= 0)
    {
        const auto& move = combat::Techniques[fighter->action.slot];
        constexpr NpcMotion attacks[]{NpcMotion::Slash, NpcMotion::Pierce, NpcMotion::Strike};
        pose.motion = attacks[static_cast<std::size_t>(move.form)];
        pose.facing = {fighter->action.direction.x, fighter->action.direction.z};
        pose.time = fighter->action.elapsed / (move.startup + move.active + move.recovery);
    }
    else if (fighter->guarding)
    {
        pose.motion = NpcMotion::Guard;
        pose.time = 0.4f;
    }
    return pose;
}
}

ModulePrototype::ModulePrototype(std::uint64_t seed, std::optional<MacroTerrain> macro,
    std::vector<MacroTerrain> expansionTemplates, ModuleWorld world, std::filesystem::path assetDirectory)
    : Actor({}, 0, {}), macro_(std::move(macro)), expansionTemplates_(std::move(expansionTemplates)),
      assetDirectory_(std::move(assetDirectory)), environmentModels_(assetDirectory_), npcModels_(assetDirectory_), world_(world)
{
    if (macro_)
    {
        // Start where the Wuyi valley meets the surrounding foothills.
        regionX_ = std::clamp(macro_->settings.width / 2 + 6, 0, macro_->settings.width - PreviewWidth());
        regionY_ = std::clamp(macro_->settings.depth / 2 + 2, 0, macro_->settings.depth - PreviewDepth());
    }
    Regenerate(seed);
}

void ModulePrototype::Regenerate(std::uint64_t seed)
{
    CloseInventory();
    characterAnimationTime_ = 0;
    modelPreview_.reset();
    inventoryMedicine_ = {2, 2};
    speakingNpc_.reset();
    speechSeconds_ = 0;
    ResetFieldActions();
    fieldBandits_.clear();
    fieldPlayer_.health = combat::MaxHealth;
    fieldPlayer_.innerPower = fieldPlayer_.innerPowerCapacity;
    if (world_ == ModuleWorld::Continuous) { GenerateContinuous(seed); return; }
    siteCells_.clear();
    activeSites_.clear();
    remoteSites_.clear();
    availableCities_.clear();
    availableRoads_.clear();
    compounds_ = {};
    city_ = {};
    approach_.clear();
    destination_ = 0;
    destinationsOpen_ = false;
    destinationError_.clear();
    if (macro_)
    {
        MapSettings settings;
        settings.width = fullMap_ ? macro_->settings.width : PreviewWidth();
        settings.depth = fullMap_ ? macro_->settings.depth : PreviewDepth();
        auto waypoints = std::vector<std::size_t>{};
        if (fullMap_ && InLocalRegion())
        {
            if (localCity_)
            {
                activeSites_ = CityFactions(*localCity_);
                waypoints = CityWaypoints(*localCity_, settings.width, settings.depth);
                siteCells_.assign(waypoints.end() - activeSites_.size(), waypoints.end());
            }
            else if (localRoad_)
                waypoints = RoadWaypoints(settings.width, settings.depth);
            else
            {
                activeSites_ = {*localFaction_};
                waypoints = LocalFactionWaypoints(settings.width, settings.depth);
                siteCells_ = {waypoints.back()};
            }
        }
        else if (fullMap_ && world_ == ModuleWorld::Wudang)
        {
            activeSites_ = wudangSites;
            siteCells_ = WudangSiteCells(settings.width, settings.depth);
            waypoints = siteCells_;
        }
        else if (fullMap_ && world_ == ModuleWorld::Jianghu)
        {
            activeSites_ = jianghuSites;
            siteCells_ = JianghuSiteCells(settings.width, settings.depth);
            waypoints = JianghuRoadWaypoints(settings.width, settings.depth);
        }
        auto preview = GenerateTerrainPreview(*macro_, fullMap_ ? 0 : regionX_, fullMap_ ? 0 : regionY_, settings, seed, waypoints);
        map_ = std::move(preview.map);
        routes_ = std::move(preview.routes);
    }
    else map_ = ModuleMap::Generate({}, seed);
    if (macro_ && fullMap_ && world_ == ModuleWorld::Expanded)
    {
        if (expansionTemplates_.empty())
            map_.EnableExpansion(seed, MakeDemExpansionSource(*macro_,seed), DemExpansionBlend(*macro_));
        else map_.EnableExpansion(seed, MakeDemExpansionSource(expansionTemplates_,seed), DemExpansionBlend(expansionTemplates_));
    }
    seed_ = seed;
    std::vector<std::size_t> reservedPlots;
    if (!siteCells_.empty())
    {
        compounds_ = PlaceCompounds(map_, routes_.front(), siteCells_, CompoundProfiles(activeSites_));
        for (const auto& entry : compounds_.plots) reservedPlots.push_back(entry.first);
    }
    if (localCity_) city_ = PlaceCity(*localCity_, map_, compounds_);
    const bool regionalRoad = macro_ && world_ == ModuleWorld::Jianghu && fullMap_ && !InLocalRegion();
    if (localRoad_)
    {
        const auto& settings = map_.Settings();
        villageMap_ = GenerateVillages(map_, RoadVillageSeed(cityRoads[*localRoad_], seed), {}, {},
            routes_.front(), RoadWaypoints(settings.width, settings.depth));
    }
    else if (regionalRoad)
    {
        const auto& settings = map_.Settings();
        for (const auto& site : citySites)
            if (HasJianghuEntrance(site)) reservedPlots.push_back(JianghuCityCell(site, settings.width, settings.depth));
        villageMap_ = GenerateVillages(map_, seed, {}, reservedPlots, routes_.front(),
            JianghuRoadWaypoints(settings.width, settings.depth));
    }
    else
        villageMap_ = macro_ && fullMap_ && !InLocalRegion() ? GenerateVillages(map_, seed, {}, reservedPlots) : VillageMap{};
    if (!siteCells_.empty() || localCity_ || localRoad_) approach_ = BuildSettlementRoads(map_, routes_.front(), villageMap_);
    for (const auto& [cell, plot] : city_.plots) approach_[cell] |= plot.streets;
    if (fullMap_ && world_ == ModuleWorld::Jianghu && !assetDirectory_.empty())
    {
        for (const auto& faction : factionSites)
            if (std::none_of(activeSites_.begin(), activeSites_.end(), [&](const auto& active)
                { return std::string_view(active.id) == faction.id; }))
                remoteSites_.push_back(&faction);
        if (localRoad_)
        {
            const auto& road = cityRoads[*localRoad_];
            availableCities_ = {&GetCity(road.first), &GetCity(road.second)};
            remoteSites_.clear();
        }
        else
        {
            for (const auto& city : citySites)
                if (city.id != CityId::kaifeng && &city != localCity_) availableCities_.push_back(&city);
        }
        if (localCity_) availableRoads_ = CityConnections(localCity_->id);
    }
    nextVillage_ = 0;
    villageVisitLimit_ = 0;
    residentFeedback_.clear();
    const auto center = map_.Center(map_.Start());
    player_ = {center.x - 6, center.y};
    enemy_ = {center.x + 6, center.y};
    facing_ = {1, 0};
    fieldDummy_ = {};
    fieldDummy_.fighter.health = 3 * FieldHealthUnit;
    expansionGeometry_.clear();
    lastDrawBlock_.reset();
    geometry_ = BuildGeometry(0, 0, map_.Settings().width, map_.Settings().depth, true);
    PrepareNearby();
    if (atlasMode_ == 6 && world_ == ModuleWorld::Expanded) RefreshWorldAtlas();
    const auto highest = std::max_element(map_.Modules().begin(), map_.Modules().end(),
        [](const auto& a, const auto& b) { return a.heightLevel < b.heightLevel; });
    std::cout << "모듈 맵 생성 | 시드 " << seed_ << " | 기본 모듈 " << map_.InitialCount()
        << "개 | 최고 고도 " << map_.Level(static_cast<std::size_t>(highest - map_.Modules().begin())) << "m\n";
}

unsigned ModulePrototype::ContinuousRoads(std::size_t index) const
{
    const auto& module = map_.Modules()[index];
    return continuous_->RoadsAt({module.x, module.y});
}

void ModulePrototype::GenerateContinuous(std::uint64_t seed)
{
    if (!continuous_) continuous_ = std::make_unique<ContinuousWorld>(assetDirectory_ / "ContinuousWorld.bin");
    if (!bandits_) bandits_ = std::make_unique<BanditEncounters>(assetDirectory_ / "WaterwayCells.bin");
    bandits_->Reset();
    ferryCleared_ = false;
    ferryTrips_ = 0;
    map_ = ModuleMap::Stream(seed, [this](auto x, auto y) -> std::optional<TerrainPlacement>
    {
        const auto& deck = BanditEncounters::ferryDeck;
        if (ContinuousWorld::Cell{x, y} == deck) return TerrainPlacement{};
        if (std::abs(x - deck.first) <= 1 && std::abs(y - deck.second) <= 1) return {};
        return continuous_->TerrainAt(x, y);
    });
    seed_ = seed;
    villageMap_ = {};
    city_ = {};
    continuousCityPlots_.clear();
    siteCells_.clear();
    activeSites_.assign(std::begin(factionSites), std::end(factionSites));
    availableCities_.clear();
    for (const auto& site : activeSites_)
    {
        const auto [x, y] = ContinuousWorld::At(site.latitude, site.longitude);
        map_.PrepareExpansionBlock(x - 6, y - 6, 13);
        siteCells_.push_back(map_.IndexAt(x, y).value());
    }
    for (const auto& city : citySites)
    {
        const auto [x, y] = ContinuousWorld::At(city.latitude, city.longitude);
        const int radius = (std::max)(city.halfWidth, city.halfDepth) + 1;
        map_.PrepareExpansionBlock(x - radius, y - radius, radius * 2 + 1);
        availableCities_.push_back(&city);
        const auto branches = CityFactions(city);
        constexpr int layoutSize = 64;
        const auto cityWaypoints = CityWaypoints(city, layoutSize, layoutSize);
        for (std::size_t i = 0; i < branches.size(); ++i)
        {
            if (std::string_view(branches[i].id) == "beggars") continue;
            const auto waypoint = static_cast<int>(cityWaypoints[cityWaypoints.size() - branches.size() + i]);
            const auto index = map_.IndexAt(x + waypoint % layoutSize - layoutSize / 2,
                y + waypoint / layoutSize - layoutSize / 2);
            if (!index || std::find(siteCells_.begin(), siteCells_.end(), *index) != siteCells_.end()) continue;
            siteCells_.push_back(*index);
            activeSites_.push_back(branches[i]);
        }
    }
    compounds_ = PlaceCompounds(map_, {}, siteCells_, CompoundProfiles(activeSites_),
        [this](auto index) { return ContinuousRoads(index); });
    for (const auto& city : citySites)
    {
        const auto [x, y] = ContinuousWorld::At(city.latitude, city.longitude);
        auto district = PlaceCity(city, map_, compounds_, x, y);
        for (const auto& [index, plot] : district.plots)
        {
            continuousCityPlots_[index] = &city;
            city_.plots.insert_or_assign(index, plot);
        }
    }
    settlementResidents_ = PopulateSettlements(map_, city_, continuousCityPlots_, compounds_, activeSites_, villageMap_.affinity);
    minorSchools_ = PlaceCitySchools(map_, city_, continuousCityPlots_, seed_);
    learnedSchools_.clear();
    equippedSchool_.reset();
    CloseSchoolPanel();
    schoolTrial_.reset();
    schoolOrder_.reset();
    manualCooldown_ = 0;

    geometry_ = {};
    expansionGeometry_.clear();
    lastDrawBlock_.reset();
    nextVillage_ = villageVisitLimit_ = destination_ = 0;
    destinationsOpen_ = false;
    atlasMode_ = 0;
    nationalCity_ = CityId::kaifeng;
    facing_ = {1, 0};
    const auto& start = GetCity(nationalCity_);
    MoveToContinuousCell(ContinuousWorld::At(start.latitude, start.longitude));
    enemy_ = {player_.x + 6, player_.y};
    fieldDummy_ = {};
    fieldDummy_.fighter.health = map_.Sample(enemy_) ? 3 * FieldHealthUnit : 0.0f;
}

void ModulePrototype::MoveToContinuousCell(ContinuousWorld::Cell cell)
{
    map_.PrepareExpansionBlock(cell.first, cell.second, 1);
    const auto index = map_.IndexAt(cell.first, cell.second);
    if (!index) return;
    player_ = map_.Center(*index);
    ferryDestination_.reset();
    schoolTrial_.reset();
    destinationsOpen_ = false;
    atlasMode_ = 0;
    ResetFieldActions();
    residentFeedback_.clear();
    PrepareNearby();
}

ModulePrototype::Geometry ModulePrototype::BuildGeometry(std::int64_t originX, std::int64_t originY,
    int width, int depth, bool showRoutes) const
{
    constexpr auto meters = static_cast<std::int64_t>(moduleSize);
    Geometry geometry;
    geometry.anchor = {originX * meters, originY * meters};
    geometry.surface = std::make_unique<Renderer::RetainedSurface>();
    auto& surface = *geometry.surface;
    const auto count = [&]() { return static_cast<GLsizei>(surface.vertices.size()); };
    const auto recordOccluder = [&](GLint first, std::size_t cell, bool terrain)
    {
        const auto end = count();
        if (first == end) return;
        const auto& point = surface.vertices[first].point;
        Occluder object{{first, end - first}, cell, terrain, point.x, point.x, point.y, point.y};
        for (auto i = first + 1; i < end; ++i)
        {
            const auto p = surface.vertices[i].point;
            object.left = (std::min)(object.left, p.x);
            object.right = (std::max)(object.right, p.x);
            object.bottom = (std::min)(object.bottom, p.y);
            object.top = (std::max)(object.top, p.y);
        }
        geometry.occluders.push_back(object);
    };
    const auto draw = [&](const Face& face, RenderTint color, GroundMaterial ground = GroundMaterial::Solid)
    {
        for (const int i : {0, 1, 2, 0, 2, 3})
        {
            auto vertex = face[i];
            vertex.point.x -= geometry.anchor.x;
            vertex.point.y -= geometry.anchor.z;
            auto surfaceVertex = ToWorldVertex(vertex, color);
            surfaceVertex.ground = ground;
            surface.vertices.push_back(surfaceVertex);
        }
    };
    const auto material = [&](GroundMaterial ground)
    { return [&, ground](const Face& face, RenderTint color) { draw(face, color, ground); }; };
    const auto portalPoint = [&](std::size_t cell, int d, double inward, double along)
    { return PortalPoint(map_, cell, d, inward, along); };
    const auto drawTerrain = [&](std::size_t cell)
    {
        const auto groundStart = count();
        const auto& instance = map_.Modules()[cell];
        const auto& model = ModuleMap::Template(instance.templateId);
        const auto center = map_.Center(cell);
        const auto level = map_.Level(cell);
        const auto* encounter = bandits_ ? bandits_->At(map_, cell) : nullptr;
        if (encounter && ContinuousWorld::Cell{instance.x, instance.y} == BanditEncounters::ferryDeck)
        {
            Plate({center.x - 48, center.y - 48, center.x + 48, center.y + 48}, level - 0.8,
                {0.18f,0.39f,0.47f,1}, draw);
            Box({center.x - 16, center.y - 16, center.x + 16, center.y + 16}, level - 0.6, level,
                {0.43f,0.29f,0.19f,1}, draw);
            for (int x = -14; x <= 14; x += 4)
                Plate({center.x + x, center.y - 16, center.x + x + 0.12, center.y + 16}, level + 0.02,
                    {0.59f,0.43f,0.28f,1}, draw);
            recordOccluder(groundStart, cell, true);
            return;
        }
        const bool villagePlot = cell < villageMap_.occupiedPlots.size() && villageMap_.occupiedPlots[cell];
        const auto colorHeight = (std::max)(0.0, level);
        const auto warmth = static_cast<float>(colorHeight / (colorHeight + 6));
        RenderTint ground{0.38f + 0.35f * warmth, 0.49f + 0.04f * warmth, 0.35f - 0.09f * warmth, 1};
        if (map_.TerrainDriven()) ground = Shade(TerrainTint(instance.terrain), 0.86f + 0.24f * warmth);
        if (model.visualStyle) ground = Shade(ground, 0.97f);
        const auto arena = map_.Placed(cell, model.arena);
        const auto plot = compounds_.plots.find(cell);
        const auto cityPlot = city_.plots.find(cell);
        const bool inCompound = plot != compounds_.plots.end();
        const bool inCity = cityPlot != city_.plots.end();
        const auto style = inCompound ? activeSites_[plot->second.site].profile.style : CompoundStyle::Wudang;
        const auto& palette = compoundPalettes[static_cast<std::size_t>(style)];
        CompoundPalette cityPalette{{0.57f,0.51f,0.42f,1}, {0.65f,0.39f,0.29f,1}, {0.29f,0.28f,0.27f,1}};
        if (inCity)
        {
            const auto* city = localCity_;
            if (const auto owner = continuousCityPlots_.find(cell); owner != continuousCityPlots_.end()) city = owner->second;
            const float south = city ? std::clamp(static_cast<float>((37.0 - city->latitude) / 12.0), 0.0f, 1.0f) : 0.5f;
            cityPalette.stone = {std::lerp(0.61f, 0.47f, south), std::lerp(0.53f, 0.48f, south), std::lerp(0.42f, 0.44f, south), 1};
            ground = cityPlot->second.use == CityUse::Market || cityPlot->second.use == CityUse::Street
                ? cityPalette.stone : Shade(cityPalette.stone, 0.87f);
        }
        const auto villageRoad = villageMap_.approach.find(cell);
        const unsigned approach = continuous_ ? ContinuousRoads(cell)
            | (inCity ? cityPlot->second.streets : 0)
            | (villageRoad == villageMap_.approach.end() ? 0 : villageRoad->second)
            : cell < approach_.size() ? approach_[cell] : 0;
        const unsigned internal = inCompound ? plot->second.links : 0;
        const unsigned roads = approach | internal;
        constexpr RenderTint trail{0.70f, 0.54f, 0.35f, 1};
        const auto compoundRoad = Shade(palette.stone, 1.07f);
        const auto groundMaterial = inCity ? GroundMaterial::Earth : instance.terrain == TerrainKind::Plain
            ? GroundMaterial::Meadow : GroundMaterial::Scrub;
        ForEachFlatTileRect(map_, cell, [&](Rect rect)
        {
            const Point mid{(rect.left + rect.right) / 2, (rect.bottom + rect.top) / 2};
            const bool inArena = mid.x > arena.left && mid.x < arena.right && mid.y > arena.bottom && mid.y < arena.top;
            const auto color = villagePlot && inArena ? RenderTint{0.54f,0.48f,0.38f,1}
                : Shade(ground, inArena && !inCompound && !inCity ? 1.025f : 1.0f);
            Plate(rect, level, color, material(villagePlot && inArena ? GroundMaterial::Earth : groundMaterial));
        });
        if (roads)
            Plate({center.x - 2, center.y - 2, center.x + 2, center.y + 2}, level + 0.024,
                internal ? compoundRoad : trail, material(internal ? GroundMaterial::Paving : GroundMaterial::Trail));
        if (minorSchools_.count(cell))
        {
            Plate({center.x-8, center.y-9, center.x+8, center.y-6}, level+0.07, Shade(schoolColor, 0.65f), draw);
            Plate({center.x-2, center.y-7, center.x+2, center.y-5}, level+0.08, schoolColor, draw);
        }
        constexpr RenderTint border{0.47f, 0.43f, 0.33f, 1}, rampColor{0.72f, 0.65f, 0.46f, 1};
        for (int d = 0; d < 4; ++d)
        {
            const auto seamKind = map_.Seam(cell, d);
            const bool internalRoad = (internal & Port(d)) != 0;
            const auto roadColor = internalRoad ? compoundRoad : trail;
            const auto roadMaterial = internalRoad ? GroundMaterial::Paving : directionX[d]
                ? GroundMaterial::TrailAlongX : GroundMaterial::TrailAlongZ;
            const auto cliffMaterial = directionY[d] ? GroundMaterial::RockAlongX : GroundMaterial::RockAlongZ;
            if (internalRoad && seamKind == SeamKind::Flat && IsCompoundCourt(plot->second.use)
                && IsCompoundCourt(compounds_.plots.at(*map_.Neighbor(cell, d)).use))
            {
                // The two halves meet at the shared edge to form one continuous courtyard.
                const auto end = map_.Edge(cell, d);
                const double x = std::abs(directionY[d]) * 9, y = std::abs(directionX[d]) * 9;
                Plate({(std::min)(center.x, end.x) - x, (std::min)(center.y, end.y) - y,
                    (std::max)(center.x, end.x) + x, (std::max)(center.y, end.y) + y}, level + 0.014, palette.stone,
                    material(GroundMaterial::Paving));
            }
            if (roads & Port(d))
            {
                const auto end = map_.Edge(cell, d, seamKind == SeamKind::Ramp ? rampDepth : 0);
                const double x = std::abs(directionY[d]) * 2, y = std::abs(directionX[d]) * 2;
                Plate({(std::min)(center.x, end.x) - x, (std::min)(center.y, end.y) - y,
                    (std::max)(center.x, end.x) + x, (std::max)(center.y, end.y) + y}, level + 0.02, roadColor,
                    material(roadMaterial));
            }
            const auto barrier = [&](double left, double right)
            {
                const auto a = portalPoint(cell, d, 0, left), b = portalPoint(cell, d, 0, right);
                const auto c = portalPoint(cell, d, boundaryWallThickness, left);
                const auto e = portalPoint(cell, d, boundaryWallThickness, right);
                const Rect top{(std::min)({a.x,b.x,c.x,e.x}), (std::min)({a.y,b.y,c.y,e.y}),
                    (std::max)({a.x,b.x,c.x,e.x}), (std::max)({a.y,b.y,c.y,e.y})};
                Box(top, (std::min)(-1.2, level - 1.2), level + 0.5, border, material(cliffMaterial));
            };
            if (seamKind == SeamKind::Flat) continue;
            if (seamKind == SeamKind::Closed)
            {
                const auto neighbor = map_.Neighbor(cell, d);
                if (!map_.TerrainDriven() || !neighbor) barrier(-16, 16);
                else if (const auto lower = map_.Level(*neighbor); lower < level)
                    Wall(portalPoint(cell, d, 0, -16), portalPoint(cell, d, 0, 16),
                        lower, lower, level, level, Shade(ground, 0.62f), material(cliffMaterial));
                continue;
            }
            barrier(-16, -portalHalfWidth); barrier(portalHalfWidth, 16);
            const auto ramp = TileRamp(map_, cell, d);
            const auto [a, b, c, e] = ramp;
            const double seam = c.height;
            draw(ramp, rampColor, GroundMaterial::Earth);
            bool stairs = false;
            if (internalRoad || (villagePlot && (roads & Port(d))))
            {
                const double x = std::abs(directionY[d]) * 1.4, y = std::abs(directionX[d]) * 1.4;
                const Point start = map_.Edge(cell, d, rampDepth), end = map_.Edge(cell, d);
                const Rect stepBounds{(std::min)(start.x, end.x) - x, (std::min)(start.y, end.y) - y,
                    (std::max)(start.x, end.x) + x, (std::max)(start.y, end.y) + y};
                const auto name = villagePlot ? "Village/Stone_Stair" : style == CompoundStyle::Wudang
                    ? "Wudang/Mountain_Stair" : "Common/Stair_Long";
                stairs = environmentModels_.AppendBuilding(surface, geometry.anchor, name, stepBounds,
                    (std::min)(level, seam) + 0.02, std::abs(seam - level), seam > level ? d : Opposite(d));
            }
            if (!stairs && (roads & Port(d)))
                draw({{{portalPoint(cell, d, rampDepth, -2), level + 0.02},
                    {portalPoint(cell, d, rampDepth, 2), level + 0.02},
                    {portalPoint(cell, d, 0, 2), seam + 0.02},
                    {portalPoint(cell, d, 0, -2), seam + 0.02}}}, roadColor, roadMaterial);
            const auto side = Shade(rampColor, 0.68f);
            Wall(a.point, e.point, level, (std::min)(seam, level), level + 0.13, (std::max)(seam, level) + 0.13, side, draw);
            Wall(b.point, c.point, level, (std::min)(seam, level), level + 0.13, (std::max)(seam, level) + 0.13, side, draw);
            for (int stripe = 1; !stairs && stripe < 5; ++stripe)
            {
                const double near = rampDepth * stripe / 5;
                const double far = near + rampDepth * 0.02;
                const auto h = [&](double inward) { return seam + (level - seam) * inward / rampDepth + 0.025; };
                draw({{{portalPoint(cell,d,near,-2.8),h(near)}, {portalPoint(cell,d,near,2.8),h(near)},
                    {portalPoint(cell,d,far,2.8),h(far)}, {portalPoint(cell,d,far,-2.8),h(far)}}},
                    Shade(rampColor, 0.76f));
            }
        }
        const auto scenery = [&](std::string_view asset, Point position, double height, double size, unsigned turns)
        {
            const auto first = count();
            if (environmentModels_.AppendScenery(surface, geometry.anchor, asset, position, height, size, turns))
                recordOccluder(first, cell, false);
        };
        const auto plotProp = [&](std::string_view asset, double size, unsigned turns)
        {
            // Use the first free plot corner, outside the central road and ramp portals.
            constexpr Point corners[]{{-9,-9}, {9,-9}, {-9,9}, {9,9}};
            for (unsigned corner = 0; corner < std::size(corners); ++corner)
            {
                const auto& offset = corners[(corner + turns) % std::size(corners)];
                const Point position{center.x + offset.x, center.y + offset.y};
                if (const auto ground = map_.Sample(position, size * 0.5); ground && ground->module == cell)
                {
                    scenery(asset, position, ground->elevation + 0.035, size, turns);
                    return;
                }
            }
        };
        const auto drawGate = [&](std::string_view name, double modelOpening, const CompoundPlotPlan& plan,
            const std::vector<Rect>& footprints, unsigned turns)
        {
            if (footprints.size() != 2) return false;
            const auto [left, right] = std::pair{footprints[0], footprints[1]};
            const Rect bounds{(std::min)(left.left, right.left), (std::min)(left.bottom, right.bottom),
                (std::max)(left.right, right.right), (std::max)(left.top, right.top)};
            const auto& building = plan.buildings.front();
            const double opening = plan.buildings[1].footprint.left - building.footprint.right;
            const auto first = count();
            if (!environmentModels_.AppendBuilding(surface, geometry.anchor, name, bounds, level,
                building.wallHeight + building.roofHeight + 0.22, turns, opening, modelOpening)) return false;
            recordOccluder(first, cell, false);
            return true;
        };
        if (inCompound)
        {
            const auto& plan = GetCompoundPlotPlan(style, plot->second.use);
            const auto turns = (plot->second.entrance - South + 4) % 4;
            for (const auto rect : plan.paving)
            {
                const auto r = ModuleMap::Rotate(rect, turns);
                // The paving lies on the flat terrace and must stop before any portal ramp.
                Plate({center.x + (std::max)(r.left, -rampStart), center.y + (std::max)(r.bottom, -rampStart),
                    center.x + (std::min)(r.right, rampStart), center.y + (std::min)(r.top, rampStart)},
                    level + 0.014, palette.stone, material(GroundMaterial::Paving));
            }
            recordOccluder(groundStart, cell, true);
            const auto& footprints = *map_.CompoundFootprints(cell);
            plotProp(CompoundProp(style, plot->second.use, instance.decorationSeed), 3.4, turns);
            if (plot->second.use == CompoundUse::Gate)
            {
                if (style == CompoundStyle::Wudang && drawGate("Wudang/Mountain_Gate", 3.25, plan, footprints, turns)) return;
                if (style == CompoundStyle::Shaolin && drawGate("Shaolin/Temple_Gate", 3.45, plan, footprints, turns)) return;
                if (style == CompoundStyle::Huizhou && drawGate("HuiXu/Clan_Gate_Open", 2.55, plan, footprints, turns)) return;
            }
            for (std::size_t i = 0; i < footprints.size(); ++i)
            {
                const auto objectStart = count();
                const auto& building = plan.buildings[i];
                if (!environmentModels_.AppendBuilding(surface, geometry.anchor, CompoundModel(style, plot->second.use, i),
                    footprints[i], level, building.wallHeight + building.roofHeight + 0.22, turns))
                    DrawCompoundBuilding(footprints[i], level, building, palette, draw);
                recordOccluder(objectStart, cell, false);
            }
            return;
        }
        if (inCity)
        {
            const auto& plan = GetCityPlotPlan(cityPlot->second.use);
            const bool paved = cityPlot->second.use == CityUse::Market || cityPlot->second.use == CityUse::Administration
                || cityPlot->second.use == CityUse::SouthGate;
            for (const auto r : plan.paving)
                Plate({center.x + (std::max)(r.left, -rampStart), center.y + (std::max)(r.bottom, -rampStart),
                    center.x + (std::min)(r.right, rampStart), center.y + (std::min)(r.top, rampStart)},
                    level + 0.014, Shade(ground, 1.12f), material(paved ? GroundMaterial::Paving : GroundMaterial::Earth));
            recordOccluder(groundStart, cell, true);
            const auto& footprints = *map_.CompoundFootprints(cell);
            if (cityPlot->second.use != CityUse::Street || instance.decorationSeed % 3 == 0)
                plotProp(SettlementProp(cityPlot->second.use, instance.decorationSeed), 2.8, instance.rotation);
            if (cityPlot->second.use == CityUse::SouthGate && drawGate("Common/Gate_Tower", 3.35, plan, footprints, 0)) return;
            for (std::size_t i = 0; i < footprints.size(); ++i)
            {
                const auto objectStart = count();
                auto colors = cityPalette;
                if (cityPlot->second.use == CityUse::SouthGate) colors.wall = {0.64f,0.62f,0.53f,1};
                if (cityPlot->second.use == CityUse::Administration) colors.wall = {0.70f,0.31f,0.22f,1};
                if (cityPlot->second.use == CityUse::Shops) colors.roof = {0.34f,0.39f,0.32f,1};
                const auto& building = plan.buildings[i];
                if (!environmentModels_.AppendBuilding(surface, geometry.anchor, CityModel(cityPlot->second.use, i),
                    footprints[i], level, building.wallHeight + building.roofHeight + 0.22, 0))
                    DrawCompoundBuilding(footprints[i], level, building, colors, draw);
                recordOccluder(objectStart, cell, false);
            }
            return;
        }
        if (encounter && encounter->camp)
        {
            const bool river = encounter->kind == BanditKind::River;
            const auto walls = river ? RenderTint{0.38f,0.37f,0.27f,1} : RenderTint{0.46f,0.29f,0.20f,1};
            const auto roof = river ? RenderTint{0.18f,0.35f,0.40f,1} : RenderTint{0.37f,0.21f,0.16f,1};
            Plate({center.x - 11, center.y - 10, center.x + 11, center.y + 10}, level + 0.01,
                Shade(walls, 1.32f), material(GroundMaterial::Earth));
            recordOccluder(groundStart, cell, true);
            plotProp(river ? "HuiXu/Mooring_Post" : "Props/Brazier", 1.7, instance.rotation);
            for (const auto footprint : *map_.CompoundFootprints(cell))
            {
                const auto objectStart = count();
                const auto building = CampBuilding(encounter->kind);
                if (!environmentModels_.AppendBuilding(surface, geometry.anchor,
                    river ? "Camp/River_Storehouse" : "Camp/Mountain_Hut", footprint, level,
                    building.wallHeight + building.roofHeight + 0.22, instance.rotation))
                    DrawCompoundBuilding(footprint, level, building, {Shade(walls, 0.68f), walls, roof}, draw);
                recordOccluder(objectStart, cell, false);
            }
            return;
        }
        recordOccluder(groundStart, cell, true);
        if (villagePlot) plotProp(SettlementProp(roads ? CityUse::Market : CityUse::Housing, instance.decorationSeed), 2.8, instance.rotation);
        else if (continuous_ && (ContinuousWorld::Cell{instance.x, instance.y} == ContinuousWorld::ferryShore[0]
            || ContinuousWorld::Cell{instance.x, instance.y} == ContinuousWorld::ferryShore[1]))
            plotProp("Road/Dock", 8, instance.rotation);
        else if (instance.decorationSeed % 11 == 0)
        {
            constexpr std::string_view meadow[]{"Nature/Grass", "Nature/Leaf_Litter", "Nature/Shrub", "Nature/Crop_Cluster", "Nature/Field_Furrows"};
            const auto variant = instance.decorationSeed / 11;
            const bool water = bandits_ && bandits_->RiverAt({instance.x, instance.y});
            const bool rocky = instance.terrain == TerrainKind::Cliff || instance.terrain == TerrainKind::Mountain;
            const auto asset = water ? "Nature/Reed_Cluster" : rocky ? "Nature/Cliff_Foot_Rubble" : meadow[variant % std::size(meadow)];
            plotProp(asset, 2.4, instance.rotation);
        }
        auto decoration = instance.decorationSeed;
        for (const auto obstacle : model.obstacles)
        {
            const auto objectStart = count();
            const auto shape = map_.Placed(cell, obstacle);
            if (villagePlot)
            {
                // The existing collision footprint also bounds the building.
                constexpr std::string_view houses[]{"Village/House", "Village/House_Variant", "Village/Inn", "Village/Storehouse"};
                const auto house = houses[decoration++ % std::size(houses)];
                if (environmentModels_.AppendBuilding(surface, geometry.anchor, house, shape, level, 4.3, instance.rotation))
                {
                    recordOccluder(objectStart, cell, false);
                    continue;
                }
                const double eave = level + 3.0;
                constexpr RenderTint wall{0.63f,0.45f,0.29f,1}, roof{0.28f,0.33f,0.34f,1};
                Box(shape, level, eave, wall, draw);
                Box(shape, eave, eave + 0.25, Shade(roof, 0.8f), draw);
                const double mx = (shape.left + shape.right) * 0.5;
                const Point a{shape.left, shape.bottom}, b{shape.right, shape.bottom};
                const Point c{shape.right, shape.top}, d{shape.left, shape.top};
                const Point ridgeA{mx, shape.bottom}, ridgeB{mx, shape.top};
                draw({{{a,eave+0.25}, {d,eave+0.25}, {ridgeB,eave+1.3}, {ridgeA,eave+1.3}}}, roof);
                draw({{{b,eave+0.25}, {ridgeA,eave+1.3}, {ridgeB,eave+1.3}, {c,eave+0.25}}}, Shade(roof, 1.17f));
                draw({{{a,eave+0.25}, {b,eave+0.25}, {ridgeA,eave+1.3}, {ridgeA,eave+1.3}}}, {0.44f,0.30f,0.20f,1});
                draw({{{c,eave+0.25}, {d,eave+0.25}, {ridgeB,eave+1.3}, {ridgeB,eave+1.3}}}, {0.44f,0.30f,0.20f,1});
                recordOccluder(objectStart, cell, false);
                continue;
            }
            const auto outdoorModel = model.visualStyle
                ? (decoration++ % 3 == 0 ? "Nature/Bamboo_Grove" : "Nature/Pine") : "Nature/Rock_Cluster";
            const double height = (model.visualStyle ? 3.1 : 1.6) + (instance.decorationSeed % 5) * 0.20;
            constexpr RenderTint rock{0.56f, 0.57f, 0.55f, 1}, wood{0.53f, 0.34f, 0.21f, 1};
            if (!environmentModels_.AppendBuilding(surface, geometry.anchor, outdoorModel,
                shape, level, height, instance.rotation))
                Box(shape, level, level + (model.visualStyle ? height - 1.5 : height), model.visualStyle ? wood : rock, draw);
            recordOccluder(objectStart, cell, false);
        }
    };
    const auto drawDebug = [&](std::size_t cell)
    {
        const auto& instance = map_.Modules()[cell];
        const auto& model = ModuleMap::Template(instance.templateId);
        const auto level = map_.Level(cell);
        const auto floor = map_.Placed(cell, model.floor);
        constexpr RenderTint line{0.34f, 0.88f, 1, 0.82f};
        Plate({floor.left, floor.bottom, floor.right, floor.bottom + 0.15}, level + 0.03, line, draw);
        Plate({floor.left, floor.top - 0.15, floor.right, floor.top}, level + 0.03, line, draw);
        Plate({floor.left, floor.bottom, floor.left + 0.15, floor.top}, level + 0.03, line, draw);
        Plate({floor.right - 0.15, floor.bottom, floor.right, floor.top}, level + 0.03, line, draw);
        if (const auto* footprints = map_.CompoundFootprints(cell))
        {
            const CompoundPlotPlan* plan = nullptr;
            if (const auto plot = compounds_.plots.find(cell); plot != compounds_.plots.end())
                plan = &GetCompoundPlotPlan(activeSites_[plot->second.site].profile.style, plot->second.use);
            else if (const auto city = city_.plots.find(cell); city != city_.plots.end())
                plan = &GetCityPlotPlan(city->second.use);
            const auto* camp = bandits_ ? bandits_->At(map_, cell) : nullptr;
            if (plan || (camp && camp->camp))
                for (std::size_t i = 0; i < footprints->size(); ++i)
                {
                    const auto building = plan ? plan->buildings[i] : CampBuilding(camp->kind);
                    Plate((*footprints)[i], level + building.wallHeight + building.roofHeight + 0.25,
                        {1, 0.42f, 0.31f, 0.40f}, draw);
                }
        }
        else
        {
            Plate(map_.Placed(cell, model.arena), level + 0.04, {0.29f, 0.91f, 0.74f, 0.30f}, draw);
            for (const auto obstacle : model.obstacles)
                Plate(map_.Placed(cell, obstacle), level + 3.0, {1, 0.42f, 0.31f, 0.40f}, draw);
        }
        for (int d = 0; d < 4; ++d)
        {
            if (map_.Seam(cell, d) != SeamKind::Ramp) continue;
            const auto p = map_.Edge(cell, d, 1);
            const auto ground = map_.Sample(p);
            if (!ground) continue;
            Plate({p.x - 0.65, p.y - 0.65, p.x + 0.65, p.y + 0.65}, ground->elevation + 0.16,
                {0.99f, 0.87f, 0.45f, 0.95f}, draw);
        }
    };
    for (int y0 = 0; y0 < depth; y0 += renderBlockModules)
        for (int x0 = 0; x0 < width; x0 += renderBlockModules)
        {
            const int x1 = (std::min)(x0 + renderBlockModules, width);
            const int y1 = (std::min)(y0 + renderBlockModules, depth);
            const auto build = [&](auto emit)
            {
                const auto first = count();
                for (int y = y0; y < y1; ++y)
                    for (int x = x0; x < x1; ++x)
                    {
                        const auto cellX = originX + x, cellY = originY + y;
                        const auto index = map_.IndexAt(cellX, cellY);
                        if (index && (showRoutes || *index >= map_.InitialCount())) emit(*index);
                    }
                return DrawRange{first, count() - first};
            };
            const auto firstOccluder = geometry.occluders.size();
            const auto terrain = build(drawTerrain), debug = build(drawDebug);
            if (terrain.count == 0) continue;
            const auto first = surface.vertices[terrain.first].point;
            RenderBlock block{first.x, first.x, first.y, first.y, terrain, debug,
                firstOccluder, geometry.occluders.size()};
            for (GLint i = terrain.first + 1; i < count(); ++i)
            {
                const auto p = surface.vertices[i].point;
                block.left = (std::min)(block.left, p.x); block.right = (std::max)(block.right, p.x);
                block.bottom = (std::min)(block.bottom, p.y); block.top = (std::max)(block.top, p.y);
            }
            geometry.blocks.push_back(block);
        }
    const auto routeStart = count();
    if (showRoutes) for (const auto& route : routes_)
        for (std::size_t i = 1; i < route.size(); ++i)
        {
            const auto a = route[i - 1], b = route[i];
            for (int d = 0; d < 4; ++d)
            {
                if (map_.Neighbor(a, d) != b || map_.Seam(a, d) != SeamKind::Flat) continue;
                const auto from = map_.Center(a), to = map_.Center(b);
                const double nx = std::abs(directionY[d]) * 0.42, ny = std::abs(directionX[d]) * 0.42;
                Plate({(std::min)(from.x, to.x) - nx, (std::min)(from.y, to.y) - ny,
                    (std::max)(from.x, to.x) + nx, (std::max)(from.y, to.y) + ny},
                    map_.Level(a) + 0.06, {0.97f, 0.77f, 0.30f, 0.55f}, draw);
                break;
            }
        }
    geometry.debugRoutes = {routeStart, count() - routeStart};
    return geometry;
}

void ModulePrototype::PrepareNearby()
{
    if (continuous_) { PrepareContinuous(); return; }
    if (!macro_ || !fullMap_ || world_ != ModuleWorld::Expanded) return;
    constexpr double blockMeters = renderBlockModules * moduleSize;
    const BlockKey current{static_cast<std::int64_t>(std::floor(player_.x / blockMeters)),
        static_cast<std::int64_t>(std::floor(player_.y / blockMeters))};
    if (lastDrawBlock_ == current) return;
    // Settle all regions intersecting the mesh window before caching any new block.
    const auto firstX = VillageRegionAt((current.first - 1) * renderBlockModules);
    const auto firstY = VillageRegionAt((current.second - 1) * renderBlockModules);
    const auto lastX = VillageRegionAt((current.first + 2) * renderBlockModules - 1);
    const auto lastY = VillageRegionAt((current.second + 2) * renderBlockModules - 1);
    for (auto y = firstY; y <= lastY; ++y)
        for (auto x = firstX; x <= lastX; ++x)
            PrepareExpandedVillage(villageMap_, map_, seed_, x, y);

    for (auto it = expansionGeometry_.begin(); it != expansionGeometry_.end();)
    {
        if (std::abs(it->first.first - current.first) > 1 || std::abs(it->first.second - current.second) > 1)
            it = expansionGeometry_.erase(it);
        else ++it;
    }
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
        {
            const BlockKey key{current.first + dx, current.second + dy};
            const auto x = key.first * renderBlockModules, y = key.second * renderBlockModules;
            const auto& settings = map_.Settings();
            if (x >= 0 && y >= 0 && x + renderBlockModules <= settings.width && y + renderBlockModules <= settings.depth)
                continue;
            if (expansionGeometry_.count(key)) continue;
            map_.PrepareExpansionBlock(x, y, renderBlockModules);
            expansionGeometry_.emplace(key, BuildGeometry(x, y, renderBlockModules, renderBlockModules, false));
        }
    lastDrawBlock_ = current;
}

void ModulePrototype::PrepareContinuous()
{
    constexpr double blockMeters = continuousBlock * moduleSize;
    const BlockKey current{static_cast<std::int64_t>(std::floor(player_.x / blockMeters)),
        static_cast<std::int64_t>(std::floor(player_.y / blockMeters))};
    if (lastDrawBlock_ == current) return;
    for (auto it = expansionGeometry_.begin(); it != expansionGeometry_.end();)
    {
        if (std::abs(it->first.first - current.first) > continuousRadius || std::abs(it->first.second - current.second) > continuousRadius)
            it = expansionGeometry_.erase(it);
        else ++it;
    }
    for (int dy = -continuousRadius; dy <= continuousRadius; ++dy)
        for (int dx = -continuousRadius; dx <= continuousRadius; ++dx)
        {
            const BlockKey key{current.first + dx, current.second + dy};
            if (expansionGeometry_.count(key)) continue;
            const auto x = key.first * continuousBlock, y = key.second * continuousBlock;
            map_.PrepareExpansionBlock(x, y, continuousBlock);
            const auto previousVillageCount = villageMap_.villages.size();
            if (continuous_->HasRoadsInRegion(key))
                PrepareExpandedVillage(villageMap_, map_, seed_, key.first, key.second,
                    [this](auto x, auto y) { return continuous_->RoadsAt({x, y}); });
            for (auto i = previousVillageCount; i < villageMap_.villages.size(); ++i)
                AddVillageSchool(minorSchools_, map_, villageMap_.villages[i], seed_);
            bandits_->Prepare(*continuous_, map_, villageMap_, seed_, key);
            expansionGeometry_.emplace(key, BuildGeometry(x, y, continuousBlock, continuousBlock, false));
        }
    lastDrawBlock_ = current;
}

double ModulePrototype::PlayerHeight() const { return map_.Sample(player_)->elevation; }

void ModulePrototype::Tick(double seconds, world::MovementInput input, bool guard, bool clearAim)
{
    seconds = std::clamp(seconds, 0.0, 0.05);
    if (clearAim) attackLockX_ = attackLockY_ = 0;
    if (!MovementDebugAvailable()) return;
    characterAnimationTime_ += seconds;
    playerLocomotion_ = NpcMotion::Idle;
    speechSeconds_ = (std::max)(0.0, speechSeconds_ - seconds);
    const float x = static_cast<float>(input.right) - input.left, y = static_cast<float>(input.forward) - input.backward;
    const auto length = std::hypot(x, y);
    if (length > 0)
    {
        const auto step = world::UnprojectGround({x / length, y / length}, 1);
        const double magnitude = std::hypot(step.x, step.z);
        facing_ = {step.x / magnitude, step.z / magnitude};
        const double distance = seconds * (input.running ? runSpeed : walkSpeed) * MovementSpeedMultiplier();
        const auto moved = map_.Move(player_, {facing_.x * distance, facing_.y * distance});
        if (std::hypot(moved.x - player_.x, moved.y - player_.y) > 0.001)
            playerLocomotion_ = input.running ? NpcMotion::Run : NpcMotion::Walk;
        player_ = moved;
        PrepareNearby();
    }
    manualCooldown_ = (std::max)(0.0, manualCooldown_ - seconds);
    if (schoolTrial_) UpdateSchoolTrial(seconds);
    MoveEnemy(seconds);
    UpdateFieldCombat(seconds, guard);
    if (continuous_ && lastDrawBlock_)
        VisitResidentBlocks(settlementResidents_, *lastDrawBlock_, continuousRadius + residentRouteBlockReach,
            [&](Resident& resident)
            {
                if (!fieldResidents_.contains(resident.npc.id)) AdvanceResident(map_, resident, seconds);
            });
}

void ModulePrototype::MoveEnemy(double seconds)
{
    fieldDummy_.moving = false;
    if (fieldDummy_.fighter.health <= 0 || combat::CurrentPhase(fieldDummy_.fighter) != combat::Phase::Ready) return;
    const auto playerGround = map_.Sample(player_);
    const auto enemyGround = map_.Sample(enemy_);
    if (!playerGround || !enemyGround || playerGround->module != enemyGround->module || playerGround->ramp >= 0) return;
    const auto& module = map_.Modules()[enemyGround->module];
    const auto arena = map_.Placed(enemyGround->module, ModuleMap::Template(module.templateId).arena);
    if (player_.x < arena.left || player_.x > arena.right || player_.y < arena.bottom || player_.y > arena.top) return;
    const Point delta{player_.x - enemy_.x, player_.y - enemy_.y};
    const auto length = std::hypot(delta.x, delta.y);
    if (length <= 2.2) return;
    const double step = (std::min)(seconds * 2.1, length - 2.2) / length;
    const auto moved = map_.Move(enemy_, {delta.x * step, delta.y * step});
    fieldDummy_.moving = std::hypot(moved.x - enemy_.x, moved.y - enemy_.y) > 0.001;
    enemy_ = moved;
}

void ModulePrototype::VisitNextVillage()
{
    if (editingSeed_ || atlasMode_ || villageMap_.villages.empty()) return;
    // New villages may be discovered while jumping. Finish this cycle before adding them.
    if (nextVillage_ == 0) villageVisitLimit_ = villageMap_.villages.size();
    player_ = map_.Center(villageMap_.villages[nextVillage_].center);
    residentFeedback_ = {L"마을 " + std::to_wstring(nextVillage_ + 1) + L"  ·  E 대화  ·  G 도움"};
    nextVillage_ = (nextVillage_ + 1) % villageVisitLimit_;
    ResetFieldActions();
    PrepareNearby();
}

void ModulePrototype::ToggleDestinations()
{
    if (editingSeed_ || !DestinationCount()) return;
    destinationsOpen_ = !destinationsOpen_;
}

std::size_t ModulePrototype::DestinationCount() const
{
    return siteCells_.size() + availableRoads_.size() + availableCities_.size() + villageMap_.villages.size()
        + remoteSites_.size() + regionalState_.has_value() + minorSchools_.size();
}

void ModulePrototype::SelectDestination(int step)
{
    if (!destinationsOpen_) return;
    const auto count = static_cast<int>(DestinationCount());
    destination_ = (static_cast<int>(destination_) + step % count + count) % count;
}

bool ModulePrototype::OpenFactionRegion(const GeographicSite& site)
{
    if (std::string_view(site.id) == "beggars") return OpenRegion(citySites[0].asset, nullptr, &citySites[0]);
    return OpenRegion(site.id, &site, nullptr);
}

bool ModulePrototype::OpenRegion(const char* asset, const GeographicSite* faction, const CitySite* city)
{
    MacroTerrain terrain;
    try
    {
        const world::WuyiMap dem(assetDirectory_ / "FactionTerrain" / (std::string(asset) + ".bin"));
        terrain = GenerateMacroTerrain({}, [&](double x, double y)
        { return dem.Height(static_cast<float>(x), static_cast<float>(world::WuyiMap::extent - y)); });
    }
    catch (const std::exception& error)
    {
        destinationError_ = L"선택한 거점의 지형 파일을 읽지 못했습니다.";
        std::cerr << asset << " | " << error.what() << '\n';
        return false;
    }
    SwitchRegion(std::move(terrain), faction, city);
    if (!city_.plots.empty()) player_ = map_.Edge(city_.gate, South, 5.5);
    else
    {
        const auto& gate = compounds_.sites.front();
        player_ = map_.Edge(gate.gate, gate.entrance, 5.5);
    }
    return true;
}

void ModulePrototype::SwitchRegion(MacroTerrain terrain, const GeographicSite* faction, const CitySite* city,
    std::optional<std::size_t> road)
{
    SaveRoadVillages();
    if (!regionalState_) regionalState_ = RegionalState{
        std::move(*macro_), std::move(villageMap_), player_, seed_, fullMap_, regionX_, regionY_};
    macro_ = std::move(terrain);
    localFaction_ = faction;
    localCity_ = city;
    localRoad_ = road;
    fullMap_ = true;
    if (city) nationalCity_ = city->id;
    atlasMode_ = 0;
    Regenerate(seed_);
}

void ModulePrototype::SaveRoadVillages()
{
    if (localRoad_) visitedRoadVillages_.insert_or_assign(std::make_pair(*localRoad_, seed_), std::move(villageMap_));
}

bool ModulePrototype::OpenRoad(std::size_t road)
{
    const auto departure = localCity_->id;
    MacroTerrain terrain;
    try { terrain = LoadRoadTerrain(assetDirectory_ / "NationalRoadElevation.bin", road); }
    catch (const std::exception& error)
    {
        destinationError_ = L"선택한 도로의 지형 파일을 읽지 못했습니다.";
        std::cerr << error.what() << '\n';
        return false;
    }
    SwitchRegion(std::move(terrain), nullptr, nullptr, road);
    if (auto saved = visitedRoadVillages_.extract(std::make_pair(road, seed_)); !saved.empty())
        villageMap_ = std::move(saved.mapped());
    player_ = map_.Center(departure == cityRoads[road].first ? routes_.front().front() : routes_.front().back());
    return true;
}

void ModulePrototype::ReturnToRegion()
{
    const auto* fromCity = localCity_;
    SaveRoadVillages();
    auto regional = std::move(*regionalState_);
    regionalState_.reset();
    localFaction_ = nullptr;
    localCity_ = nullptr;
    localRoad_.reset();
    macro_ = std::move(regional.terrain);
    fullMap_ = regional.fullMap;
    regionX_ = regional.regionX;
    regionY_ = regional.regionY;
    atlasMode_ = 0;
    Regenerate(regional.seed);
    villageMap_ = std::move(regional.villages);
    player_ = regional.player;
    if (fullMap_ && fromCity && HasJianghuEntrance(*fromCity))
        player_ = map_.Center(JianghuCityCell(*fromCity, map_.Settings().width, map_.Settings().depth));
}

bool ModulePrototype::UseFerry(ContinuousWorld::Cell cell)
{
    const auto& shores = ContinuousWorld::ferryShore;
    if (cell == BanditEncounters::ferryDeck)
    {
        if (!ferryCleared_)
        {
            residentFeedback_ = {L"수적을 격퇴하면 항해를 계속할 수 있습니다."};
            return true;
        }
        MoveToContinuousCell(ferryDestination_.value_or(shores[0]));
        return true;
    }
    if (cell != shores[0] && cell != shores[1]) return false;
    const auto destination = cell == shores[0] ? shores[1] : shores[0];
    if (ferryCleared_ || (seed_ + ++ferryTrips_) % 3 != 2) MoveToContinuousCell(destination);
    else
    {
        MoveToContinuousCell(BanditEncounters::ferryDeck);
        ferryDestination_ = destination;
        residentFeedback_ = {L"수적이 배에 올라탔습니다."};
    }
    return true;
}

bool ModulePrototype::UseCityEntrance()
{
    const auto ground = map_.Sample(player_);
    if (!ground) return false;
    if (continuous_)
    {
        const auto& module = map_.Modules()[ground->module];
        return UseFerry({module.x, module.y});
    }
    if (localRoad_)
    {
        const auto& road = cityRoads[*localRoad_];
        const auto& route = routes_.front();
        if (ground->module != route.front() && ground->module != route.back()) return false;
        const auto& city = GetCity(ground->module == route.front() ? road.first : road.second);
        OpenRegion(city.asset, nullptr, &city);
        return true;
    }
    if (!city_.plots.empty() && ground->module == city_.gate && player_.y < map_.Center(city_.gate).y - 4)
    {
        destination_ = siteCells_.size();
        ToggleDestinations();
        return true;
    }
    if (world_ != ModuleWorld::Jianghu || !fullMap_ || InLocalRegion() || assetDirectory_.empty()) return false;
    for (const auto& city : citySites)
        if (HasJianghuEntrance(city) && ground->module == JianghuCityCell(city, map_.Settings().width, map_.Settings().depth))
        {
            OpenRegion(city.asset, nullptr, &city);
            return true;
        }
    for (std::size_t i = 0; i < activeSites_.size(); ++i)
        if (std::string_view(activeSites_[i].id) == "beggars"
            && (siteCells_[i] == ground->module || compounds_.sites[i].gate == ground->module))
        {
            OpenFactionRegion(FindFactionSite("beggars"));
            return true;
        }
    return false;
}

void ModulePrototype::MoveToDestination()
{
    if (continuous_)
    {
        if (destination_ < compounds_.sites.size())
        {
            const auto& gate = map_.Modules()[compounds_.sites[destination_].gate];
            MoveToContinuousCell({gate.x, gate.y});
        }
        else if (const auto index = destination_ - compounds_.sites.size(); index < availableCities_.size())
        {
            const auto& city = *availableCities_[index];
            nationalCity_ = city.id;
            MoveToContinuousCell(ContinuousWorld::At(city.latitude, city.longitude));
        }
        else
        {
            const auto village = destination_ - compounds_.sites.size() - availableCities_.size();
            if (village < villageMap_.villages.size())
            {
                const auto& center = map_.Modules()[villageMap_.villages[village].center];
                MoveToContinuousCell({center.x, center.y});
            }
            else
            {
                const auto school = std::next(minorSchools_.begin(), village - villageMap_.villages.size());
                const auto& cell = map_.Modules()[school->first];
                MoveToContinuousCell({cell.x, cell.y});
            }
        }
        return;
    }
    if (destination_ < compounds_.sites.size())
    {
        if (!InLocalRegion() && !assetDirectory_.empty() && std::string_view(activeSites_[destination_].id) == "beggars")
        {
            if (!OpenFactionRegion(FindFactionSite("beggars"))) return;
        }
        else
        {
            const auto& site = compounds_.sites[destination_];
            player_ = map_.Edge(site.gate, site.entrance, 5.5);
        }
    }
    else if (destination_ < siteCells_.size() + availableRoads_.size())
    {
        if (!OpenRoad(availableRoads_[destination_ - siteCells_.size()])) return;
    }
    else
    {
        const auto choice = destination_ - siteCells_.size() - availableRoads_.size();
        if (choice < availableCities_.size())
        {
            const auto* city = availableCities_[choice];
            if (!OpenRegion(city->asset, nullptr, city)) return;
        }
        else
        {
            const auto index = choice - availableCities_.size();
            if (index < villageMap_.villages.size()) player_ = map_.Center(villageMap_.villages[index].center);
            else
            {
                const auto remote = index - villageMap_.villages.size();
                if (remote < remoteSites_.size())
                {
                    if (!OpenFactionRegion(*remoteSites_[remote])) return;
                }
                else if (regionalState_) ReturnToRegion();
            }
        }
    }
    destinationsOpen_ = false;
    destinationError_.clear();
    atlasMode_ = 0;
    ResetFieldActions();
    residentFeedback_.clear();
    PrepareNearby();
}

std::vector<Resident*> ModulePrototype::NearbyResidents(const Ground& ground, double range)
{
    std::vector<Resident*> nearby;
    const auto consider = [&](Resident& resident)
    {
        if (resident.health <= 0) return;
        const double dx = resident.position.x - player_.x, dy = resident.position.y - player_.y;
        if (dx * dx + dy * dy <= range * range) nearby.push_back(&resident);
    };
    const auto& cell = map_.Modules()[ground.module];
    if (continuous_)
        VisitResidentBlocks(settlementResidents_, {VillageRegionAt(cell.x), VillageRegionAt(cell.y)},
            residentRouteBlockReach, consider);
    for (auto& village : villageMap_.villages) for (auto& resident : village.residents) consider(resident);
    return nearby;
}

Resident* ModulePrototype::FindResident(const Ground& ground, double range, const combat::Fighter* attack)
{
    Resident* nearest = nullptr;
    for (auto* resident : NearbyResidents(ground, range))
    {
        const auto p = resident->position;
        const auto distance = std::hypot(p.x - player_.x, p.y - player_.y);
        if (distance >= range) continue;
        if (attack)
        {
            if (fieldResidents_.contains(resident->npc.id) || !combat::Reaches(*attack,
                {static_cast<float>(p.x - player_.x), static_cast<float>(p.y - player_.y)}) || !FieldReachable(player_, p)) continue;
        }
        else
        {
            const auto sample = map_.Sample(p);
            if (!sample || sample->module != ground.module || std::abs(sample->elevation - ground.elevation) >= 0.25) continue;
        }
        range = distance;
        nearest = resident;
    }
    return nearest;
}

void ModulePrototype::InteractWithResident(bool help)
{
    const auto playerGround = map_.Sample(player_);
    if (!playerGround) return;
    auto* nearby = FindResident(*playerGround, 5);
    if (!nearby)
    {
        residentFeedback_ = {L"대화할 주민 가까이로 이동하세요."};
        return;
    }
    if (ResidentHostile(*nearby))
    {
        residentFeedback_ = {std::wstring(NpcRoleName(nearby->npc.role)) + L" · 지금은 대화할 수 없습니다."};
        return;
    }
    if (help && !nearby->helped)
    {
        villageMap_.affinity.AdjustPersonal(nearby->npc.id, 45);
        nearby->helped = true;
    }
    nearby->route.wait = (std::max)(nearby->route.wait, 2.0);
    const auto affinity = villageMap_.affinity.Evaluate(nearby->npc.id);
    const auto disposition = *affinity.disposition;
    const wchar_t* response = disposition >= 35 ? L"어서 오시오."
        : disposition <= -35 ? L"볼일 없으니 돌아가시오." : L"무슨 일이오?";
    speakingNpc_ = nearby->npc.id;
    npcSpeech_ = response;
    speechSeconds_ = 4;
    std::wostringstream feedback;
    feedback << L"개인 " << affinity.personal << L"  ·  인연 " << affinity.surroundings;
    if (affinity.faction) feedback << L" | 소속 " << *affinity.faction;
    feedback << L" | 태도 " << disposition;
    const auto role = std::wstring(NpcRoleName(nearby->npc.role));
    const auto title = nearby->settlement ? std::wstring(nearby->settlement) + L" " + role
        : role + L" #" + std::to_wstring(nearby->npc.id);
    residentFeedback_ = {title + L"  ·  " + response, feedback.str()};
}

bool ModulePrototype::UseSchool()
{
    const auto ground = map_.Sample(player_);
    if (!ground || !minorSchools_.count(ground->module)) return false;
    if (schoolTrial_)
    {
        schoolTrial_.reset();
        residentFeedback_ = {L"도장 시험을 중단했습니다."};
    }
    schoolPanel_ = ground->module;
    return true;
}

void ModulePrototype::SelectManual(int step)
{
    if (!manualsOpen_ || learnedSchools_.empty()) return;
    selectedManual_ = static_cast<std::size_t>(std::clamp(static_cast<int>(selectedManual_) + step,
        0, static_cast<int>(learnedSchools_.size()) - 1));
}

void ModulePrototype::LearnSchoolArt(std::size_t school)
{
    if (std::find(learnedSchools_.begin(), learnedSchools_.end(), school) == learnedSchools_.end())
        learnedSchools_.push_back(school);
    if (!equippedSchool_) equippedSchool_ = school;
    if (schoolOrder_ && schoolOrder_->school == school) schoolOrder_.reset();
    residentFeedback_ = {minorSchools_.at(school).art.name + L" 습득  ·  K 무공 목록"};
}

void ModulePrototype::SchoolAction(unsigned char key)
{
    const auto school = *schoolPanel_;
    const auto& art = minorSchools_.at(school).art;
    if (key < '1' || key > '3' || std::find(learnedSchools_.begin(), learnedSchools_.end(), school) != learnedSchools_.end()) return;
    CloseSchoolPanel();
    if (key == '3')
    {
        if (schoolOrder_)
        {
            const auto* target = bandits_->At(map_, schoolOrder_->target);
            if (schoolOrder_->school == school && target && target->Remaining() == 0) LearnSchoolArt(school);
            else residentFeedback_ = {L"진행 중인 토벌 의뢰가 있습니다.  ·  F9 목표 확인"};
            return;
        }
        std::set<std::size_t> visited{school};
        std::vector<std::pair<std::size_t, int>> frontier{{school, 0}};
        for (std::size_t i = 0; i < frontier.size(); ++i)
        {
            const auto [tile, distance] = frontier[i];
            const auto* encounter = bandits_->At(map_, tile);
            if (encounter && encounter->Remaining()) { schoolOrder_ = SchoolOrder{school, tile}; break; }
            if (distance == 28) continue;
            for (int d = North; d <= West; ++d)
                if (const auto neighbor = map_.Neighbor(tile, d); neighbor && map_.Seam(tile, d) != SeamKind::Closed
                    && visited.insert(*neighbor).second) frontier.emplace_back(*neighbor, distance + 1);
        }
        residentFeedback_ = {schoolOrder_ ? L"F9의 노란 표식에서 도적을 격퇴한 뒤 도장으로 돌아오세요."
            : L"주변에 맡길 토벌 의뢰가 없습니다."};
        return;
    }

    const bool duel = key == '2';
    const auto center = map_.Center(school);
    const Point target{center.x + 2.65, center.y};
    const auto ground = map_.Sample(target);
    if (!ground || ground->module != school)
    {
        residentFeedback_ = {L"이 도장의 수련 공간을 사용할 수 없습니다."};
        return;
    }
    player_ = center;
    facing_ = {1, 0};
    schoolTrial_ = SchoolTrial{school, target, duel ? 3 + static_cast<int>(art.rarity) : 3, 100, duel};
    residentFeedback_ = {duel ? L"도장깨기 시작  ·  상대를 제압하세요."
        : L"수련 시작  ·  도장이 가르치는 공격 타입으로 목인을 세 번 맞히세요."};
}

void ModulePrototype::UpdateSchoolTrial(double seconds)
{
    auto& trial = *schoolTrial_;
    const auto ground = map_.Sample(player_);
    if (!ground || ground->module != trial.school)
    {
        schoolTrial_.reset();
        residentFeedback_ = {L"도장을 벗어나 시험이 끝났습니다."};
        return;
    }
    if (!trial.duel) return;
    trial.nextAttack = (std::max)(0.0, trial.nextAttack - seconds);
    const Point delta{player_.x - trial.target.x, player_.y - trial.target.y};
    const auto distance = std::hypot(delta.x, delta.y);
    if (distance > 1.65)
    {
        const auto scale = (std::min)(seconds * 3.2, distance - 1.5) / distance;
        trial.target = map_.Move(trial.target, {delta.x * scale, delta.y * scale});
    }
    else if (trial.nextAttack == 0)
    {
        trial.stamina -= 15;
        trial.nextAttack = 1.15;
        if (trial.stamina <= 0)
        {
            schoolTrial_.reset();
            residentFeedback_ = {L"비무에서 패했습니다.  ·  E로 다시 도전할 수 있습니다."};
        }
    }
}

bool ModulePrototype::StrikeSchoolTrial(Strike kind, int damage)
{
    if (!schoolTrial_) return false;
    auto& trial = *schoolTrial_;
    if (!trial.duel && kind != minorSchools_.at(trial.school).art.form)
    {
        residentFeedback_ = {L"도장이 지정한 공격 타입을 사용하세요."};
        return true;
    }
    if (!combat::Reaches(fieldPlayer_, {static_cast<float>(trial.target.x - player_.x),
        static_cast<float>(trial.target.y - player_.y)}) || !FieldReachable(player_, trial.target)) return false;
    trial.hits -= trial.duel ? damage : 1;
    if (trial.hits <= 0)
    {
        LearnSchoolArt(trial.school);
        schoolTrial_.reset();
    }
    return true;
}

void ModulePrototype::ToggleModelPreview()
{
    if (modelPreview_) modelPreview_.reset();
    else if (MovementDebugAvailable() && environmentModels_.Count()) modelPreview_ = 0;
}

void ModulePrototype::BrowseModels(int step)
{
    if (!modelPreview_) return;
    const auto size = static_cast<int>(environmentModels_.Count());
    modelPreview_ = (static_cast<int>(*modelPreview_) + step % size + size) % size;
}

void ModulePrototype::CancelSeedEdit() { editingSeed_ = false; seedInput_.clear(); }
void ModulePrototype::Key(unsigned char key)
{
    if (schoolPanel_) { SchoolAction(key); return; }
    if (manualsOpen_)
    {
        if ((key == '\r' || key == '\n') && !learnedSchools_.empty())
        {
            equippedSchool_ = learnedSchools_[selectedManual_];
            CloseSchoolPanel();
            residentFeedback_ = {minorSchools_.at(*equippedSchool_).art.name + L" 장착  ·  4 사용"};
        }
        else if (key == 'k' || key == 'K') CloseSchoolPanel();
        return;
    }
    if (destinationsOpen_)
    {
        if (key == '\r' || key == '\n') MoveToDestination();
        return;
    }
    if (editingSeed_)
    {
        if (key >= '0' && key <= '9' && seedInput_.size() < 20) seedInput_ += static_cast<char>(key);
        else if (key == '\b' && !seedInput_.empty()) seedInput_.pop_back();
        else if (key == '\r' || key == '\n')
        {
            std::uint64_t seed = 0;
            const auto result = std::from_chars(seedInput_.data(), seedInput_.data() + seedInput_.size(), seed);
            if (result.ec != std::errc{}) { std::cout << "올바른 정수 시드를 입력하세요.\n"; return; }
            CancelSeedEdit();
            Regenerate(seed);
        }
        return;
    }
    if (atlasMode_ && (key == '\r' || key == '\n'))
    {
        if (atlasMode_ == 6 && HasNationalAtlas())
        {
            const auto& city = GetCity(nationalCity_);
            if (continuous_) MoveToContinuousCell(ContinuousWorld::At(city.latitude, city.longitude));
            else OpenRegion(city.asset, nullptr, &city);
            return;
        }
        if (continuous_) { atlasMode_ = 0; return; }
        if (atlasMode_ == 6)
        {
            map_.PrepareExpansionBlock(worldFocus_.first-1,worldFocus_.second-1,3);
            const auto index=map_.IndexAt(worldFocus_.first,worldFocus_.second);
            if (!index) return;
            player_=map_.Center(*index);
            PrepareNearby();
            ResetFieldActions();
            atlasMode_=0;
            return;
        }
        if (fullMap_)
        {
            const auto index = static_cast<std::size_t>(regionY_ + PreviewDepth() / 2) * map_.Settings().width
                + regionX_ + PreviewWidth() / 2;
            player_ = map_.Center(index);
            PrepareNearby();
            ResetFieldActions();
        }
        atlasMode_ = 0;
        return;
    }
    if (!atlasMode_)
    {
        const auto upper = key >= 'a' && key <= 'z' ? key - 'a' + 'A' : key;
        const auto move = std::find_if(combat::Techniques.begin(), combat::Techniques.end(),
            [upper](const combat::Technique& technique) { return technique.key == upper; });
        if (move != combat::Techniques.end())
        {
            const auto skill = FieldLoadout()[move - combat::Techniques.begin()];
            StartFieldAttack(combat::SkillCombatSlot(skill, fieldPlayer_.weapon),
                skill.art ? skill.art->element : combat::MartialArtElement::None);
            return;
        }
    }
    switch (key)
    {
    case 'r': case 'R': Regenerate(seed_); break;
    case 'b': case 'B': Regenerate(seed_ + 1); break;
    case '1': case '2': case '3': if (!atlasMode_) StartFieldAttack(key - '1'); break;
    case '4':
        if (!atlasMode_ && equippedSchool_ && manualCooldown_ == 0 && !fieldPlayer_.guarding && fieldPlayer_.action.slot < 0)
        {
            const auto& art = minorSchools_.at(*equippedSchool_).art;
            const int slot = art.form == Strike::Slash ? 0 : art.form == Strike::Pierce ? 1 : 2;
            const auto element = static_cast<combat::MartialArtElement>(static_cast<int>(art.element) + 1);
            StartFieldAttack(slot, element, SchoolArtDamage(art.rarity));
            manualCooldown_ = 1.30 - 0.15 * static_cast<int>(art.rarity);
        }
        break;
    case 'x': case 'X':
        if (schoolOrder_ && !atlasMode_) { schoolOrder_.reset(); residentFeedback_ = {L"토벌 의뢰를 포기했습니다."}; }
        break;
    case 'e': case 'E': if (!atlasMode_ && !UseCityEntrance() && !UseSchool()) InteractWithResident(false); break;
    case 'g': case 'G': if (!atlasMode_) InteractWithResident(true); break;
    case ' ': if (!atlasMode_) player_ = map_.Move(player_, {facing_.x * 3, facing_.y * 3}); break;
    case 'f': case 'F': if (!atlasMode_) player_ = map_.Move(player_, {facing_.x * 6, facing_.y * 6}); break;
    }
    PrepareNearby();
}

void ModulePrototype::ToggleDebug() { debug_ = !debug_; }

double ModulePrototype::MovementSpeedMultiplier() const { return std::ldexp(1.0, movementSpeedStep_); }

void ModulePrototype::AdjustMovementSpeed(int step)
{
    if (MovementDebugAvailable()) movementSpeedStep_ = std::clamp(movementSpeedStep_ + step, -2, 6);
}

void ModulePrototype::ToggleClickTravel()
{
    if (MovementDebugAvailable()) clickTravel_ = !clickTravel_;
}

std::optional<std::size_t> ModulePrototype::PickTile(const world::CameraView& camera, int x, int y) const
{
    const world::ScreenPoint cursor{2.0f * (x + 0.5f) / camera.width - 1,
        1 - 2.0f * (y + 0.5f) / camera.height};
    const auto height = static_cast<float>(PlayerHeight());
    float nearest = 1;
    std::optional<std::size_t> tile;
    const auto pick = [&](const Geometry& geometry)
    {
        const auto view = world::MakeTerrainViewTransform(geometry.anchor, camera, height, depthRange);
        const world::ScreenPoint point{(cursor.x - view.offsetX) / view.scaleX, (cursor.y - view.offsetY) / view.scaleY};
        const auto contains = [&](const auto& bounds)
        { return point.x >= bounds.left && point.x <= bounds.right && point.y >= bounds.bottom && point.y <= bounds.top; };
        const auto& vertices = geometry.surface->vertices;
        for (const auto& block : geometry.blocks)
        {
            if (!contains(block)) continue;
            for (auto i = block.firstOccluder; i < block.endOccluder; ++i)
            {
                const auto& object = geometry.occluders[i];
                if (!contains(object)) continue;
                for (auto first = object.mesh.first; first < object.mesh.first + object.mesh.count; first += 3)
                {
                    const auto depth = TriangleDepthAt(vertices[first], vertices[first + 1], vertices[first + 2], point);
                    if (!depth) continue;
                    const float screenDepth = *depth * view.depthScale + view.depthOffset;
                    if (screenDepth < 0 || screenDepth >= nearest) continue;
                    nearest = screenDepth;
                    tile = object.cell;
                }
            }
        }
    };
    if (geometry_.surface) pick(geometry_);
    for (const auto& entry : expansionGeometry_) pick(entry.second);
    return tile;
}

bool ModulePrototype::JumpToClickedTile(const world::CameraView& camera, int x, int y)
{
    if (!clickTravel_ || !MovementDebugAvailable()) return false;
    const auto tile = PickTile(camera, x, y);
    if (!tile) return false;
    const auto center = map_.Center(*tile);
    auto landing = center;
    if (!map_.Sample(landing))
    {
        // Search within this tile only when a building or rock covers its center.
        constexpr int reach = static_cast<int>(halfModule) - 2;
        constexpr int noLanding = 2 * reach * reach + 1;
        int best = noLanding;
        for (int dy = -reach; dy <= reach; dy += 2)
            for (int dx = -reach; dx <= reach; dx += 2)
            {
                const int distance = dx * dx + dy * dy;
                const Point candidate{center.x + dx, center.y + dy};
                if (distance >= best || !map_.Sample(candidate)) continue;
                best = distance;
                landing = candidate;
            }
        if (best == noLanding) return false;
    }
    player_ = landing;
    ResetFieldActions();
    residentFeedback_.clear();
    PrepareNearby();
    return true;
}
void ModulePrototype::CycleAtlas()
{
    if (HasNationalAtlas())
    {
        ToggleNationalAtlas();
        return;
    }
    if (!macro_) return;
    const bool extraMode = fullMap_ && world_ == ModuleWorld::Expanded;
    atlasMode_ = (atlasMode_ + 1) % (extraMode ? 7 : 6);
    if (atlasMode_ == 6 && world_ == ModuleWorld::Expanded)
    {
        const auto& cell=map_.Modules()[map_.Sample(player_)->module];
        worldFocus_={cell.x,cell.y};
        RefreshWorldAtlas();
        std::cout << "확장 월드 지도 | 녹색 평야 · 황록색 구릉 · 갈색 산지 · 회색 절벽 | 흰색 현재 위치 · 노란 테두리 선택 위치\n";
    }
}

void ModulePrototype::ToggleNationalAtlas()
{
    if (HasNationalAtlas() && !assetDirectory_.empty() && !editingSeed_ && !destinationsOpen_)
        atlasMode_ = atlasMode_ == 6 ? 0 : 6;
}

void ModulePrototype::ToggleLocalAtlas()
{
    if ((macro_ || continuous_) && !editingSeed_ && !destinationsOpen_) atlasMode_ = atlasMode_ == 5 ? 0 : 5;
}

bool ModulePrototype::CloseAtlas()
{
    if (!atlasMode_) return false;
    atlasMode_ = 0;
    return true;
}

void ModulePrototype::RefreshWorldAtlas()
{
    constexpr int width=64;
    std::vector<std::optional<ModuleInstance>> cells;
    cells.reserve(width*width);
    for (int y=0; y<width; ++y) for (int x=0; x<width; ++x)
        cells.push_back(map_.PreviewCell(worldFocus_.first+(x-width/2)*worldStride_,
            worldFocus_.second+(y-width/2)*worldStride_));
    worldAtlas_=std::move(cells);
}
bool ModulePrototype::ZoomWorldAtlas(int direction)
{
    if (atlasMode_ != 6 || world_ != ModuleWorld::Expanded) return false;
    const int stride=direction>0 ? (std::max)(1,worldStride_/2) : (std::min)(128,worldStride_*2);
    if (stride!=worldStride_) { worldStride_=stride; RefreshWorldAtlas(); }
    return true;
}
float ModulePrototype::MinimumZoom(const world::CameraView& camera) const
{
    return continuous_ ? std::clamp((std::max)(camera.width, camera.height) / 640.0f, 1.0f, 32.0f) : 0.18f;
}
int ModulePrototype::PreviewWidth() const { return (std::min)(previewModules, macro_->settings.width); }
int ModulePrototype::PreviewDepth() const { return (std::min)(previewModules, macro_->settings.depth); }
void ModulePrototype::TogglePreviewSize()
{
    if (InLocalRegion() || (world_ == ModuleWorld::Jianghu && atlasMode_ == 6)) return;
    if (!macro_ || editingSeed_) return;
    fullMap_ = !fullMap_;
    if (!fullMap_ && atlasMode_ == 6) atlasMode_=5;
    try { Regenerate(seed_); }
    catch (...) { fullMap_ = !fullMap_; throw; }
}
void ModulePrototype::SelectRegion(int dx, int dy)
{
    if ((!macro_ && !continuous_) || !atlasMode_ || editingSeed_) return;
    if (atlasMode_ == 6 && HasNationalAtlas())
    {
        const auto& from = GetCity(nationalCity_);
        const CitySite* closest = nullptr;
        double best = 0;
        for (const auto& city : citySites)
        {
            const double x = (city.longitude - from.longitude) * std::cos(from.latitude * pi / 180);
            const double y = city.latitude - from.latitude;
            const double forward = x * dx + y * dy;
            if (forward <= 0) continue;
            const double score = std::hypot(x, y) + 1.6 * std::abs(x * dy - y * dx);
            if (!closest || score < best) { closest = &city; best = score; }
        }
        if (closest) nationalCity_ = closest->id;
        return;
    }
    if (continuous_) return;
    if (atlasMode_ == 6)
    {
        constexpr std::int64_t limit=(std::int64_t{1}<<44)-16384;
        worldFocus_.first=std::clamp(worldFocus_.first+dx*8*worldStride_,-limit,limit);
        worldFocus_.second=std::clamp(worldFocus_.second+dy*8*worldStride_,-limit,limit);
        RefreshWorldAtlas();
        return;
    }
    const int x = std::clamp(regionX_ + dx, 0, macro_->settings.width - PreviewWidth());
    const int y = std::clamp(regionY_ + dy, 0, macro_->settings.depth - PreviewDepth());
    if (x == regionX_ && y == regionY_) return;
    const int previousX = regionX_, previousY = regionY_;
    regionX_ = x; regionY_ = y;
    if (fullMap_) return;
    try { Regenerate(seed_); }
    catch (...) { regionX_ = previousX; regionY_ = previousY; throw; }
}

void ModulePrototype::Follow(world::CameraView& camera) const
{
    camera.position = {static_cast<std::int64_t>(std::floor(player_.x)), static_cast<std::int64_t>(std::floor(player_.y))};
    camera.offset = {static_cast<float>(player_.x - camera.position.x), static_cast<float>(player_.y - camera.position.z)};
}

DebugPanelData ModulePrototype::Diagnostics() const
{
    DebugPanelData panel;
    if (modelPreview_)
    {
        panel.heading = L"환경 모델 검수";
        const auto name = environmentModels_.Name(*modelPreview_);
        panel.rows.push_back(std::wstring(name.begin(), name.end()));
        panel.rows.push_back(std::to_wstring(*modelPreview_ + 1) + L" / " + std::to_wstring(environmentModels_.Count()));
        panel.controls = L"← → 모델   PageUp/Down 10개   Esc 닫기";
        return panel;
    }
    if (manualsOpen_)
    {
        panel.heading = L"습득한 무공";
        for (const auto id : learnedSchools_)
        {
            const auto& art = minorSchools_.at(id).art;
            panel.rows.push_back((equippedSchool_ == id ? L"[장착] " : L"") + art.name + L"  ·  " + DescribeSchoolArt(art));
        }
        if (learnedSchools_.empty()) panel.rows = {L"도장을 찾아 수련하거나 도전해 무공을 습득하세요."};
        else panel.selectedRow = selectedManual_;
        panel.controls = L"↑↓ 선택   Enter 장착   4 사용   Esc 닫기";
        return panel;
    }
    if (schoolPanel_)
    {
        const auto& school = minorSchools_.at(*schoolPanel_);
        panel.heading = school.name + L" 도장";
        panel.rows = {school.art.name, DescribeSchoolArt(school.art)};
        const bool learned = std::find(learnedSchools_.begin(), learnedSchools_.end(), *schoolPanel_) != learnedSchools_.end();
        if (learned) panel.rows.push_back(L"이미 습득한 무공입니다.");
        else
        {
            panel.rows.push_back(L"1  지정 공격으로 목인 수련");
            panel.rows.push_back(L"2  도장깨기 비무");
            panel.rows.push_back(L"3  주변 도적 토벌 의뢰 / 보상 받기");
        }
        panel.controls = L"Esc 닫기";
        return panel;
    }
    if (destinationsOpen_)
    {
        panel.heading = L"이동할 거점 선택";
        const auto count = DestinationCount();
        const auto roadEnd = siteCells_.size() + availableRoads_.size();
        const auto cityEnd = roadEnd + availableCities_.size();
        const auto villageEnd = cityEnd + villageMap_.villages.size();
        const auto first = destination_ / 7 * 7;
        panel.selectedRow = destination_ - first;
        for (auto i = first; i < (std::min)(first + 7, count); ++i)
        {
            const GeographicSite* site = nullptr;
            std::wstring name;
            if (i < siteCells_.size()) site = &activeSites_[i];
            else if (i < roadEnd)
            {
                const auto& road = cityRoads[availableRoads_[i - siteCells_.size()]];
                name = road.kind == CityRoadKind::Ferry ? L"도로·나루  " : L"도로  ";
                name += GetCity(OtherCity(road, localCity_->id)).name;
            }
            else if (i < cityEnd) name = availableCities_[i - roadEnd]->name;
            else if (i < villageEnd)
            {
                const auto index = i - cityEnd;
                name = VillageKindName(villageMap_.villages[index].kind);
                name += L" " + std::to_wstring(index + 1);
            }
            else if (continuous_)
            {
                const auto school = std::next(minorSchools_.begin(), i - villageEnd);
                const auto city = continuousCityPlots_.find(school->first);
                name = (city == continuousCityPlots_.end() ? std::wstring(L"마을") : std::wstring(city->second->name))
                    + L"  ·  " + school->second.name + L" 도장";
            }
            else if (i - villageEnd < remoteSites_.size()) site = remoteSites_[i - villageEnd];
            else name = L"중원 강호로 돌아가기";
            if (site)
            {
                const bool city = !continuous_ && std::string_view(site->id) == "beggars" && (!InLocalRegion() || i >= villageEnd);
                name = city ? citySites[0].name : site->name;
                if (site->rank && !city)
                {
                    name += L"  ·  ";
                    name += rankNames[static_cast<std::size_t>(*site->rank)];
                }
                if (i >= villageEnd) name += L"  ·  지역 이동";
            }
            panel.rows.push_back((i == destination_ ? L"▶  " : L"     ") + name);
        }
        if (regionalState_ && destination_ + 1 < count)
            panel.feedback = {L"↑를 첫 항목에서 누르면 중원 복귀를 선택합니다."};
        if (!destinationError_.empty()) panel.feedback = {destinationError_};
        panel.controls = L"↑↓ 선택   PageUp/Down 페이지   Enter 이동";
        return panel;
    }
    panel.heading = localRoad_ ? L"도시간 이동로" : localCity_ ? localCity_->name : localFaction_ ? localFaction_->name :
        world_ == ModuleWorld::Wudang ? L"무당산  ·  지형 디버그" :
        world_ == ModuleWorld::Jianghu ? L"중원 강호  ·  지형 디버그" :
        continuous_ ? L"연속 강호  ·  이동 디버그" : L"강호  ·  지형 디버그";
    const auto add = [&](const auto&... values)
    {
        std::wostringstream line;
        line << std::fixed << std::setprecision(1);
        (line << ... << values);
        panel.rows.push_back(line.str());
    };
    if (continuous_) add(L"주변 지형 블록 ", expansionGeometry_.size(), L"  ·  시드 ", seed_);
    else add(L"월드 ", map_.Settings().width, L'×', map_.Settings().depth, L"  ·  시드 ", seed_);
    if (localRoad_)
    {
        const auto& road = cityRoads[*localRoad_];
        add(GetCity(road.first).name, L"  ↔  ", GetCity(road.second).name);
    }
    if (editingSeed_)
    {
        add(L"시드 입력  ", std::wstring(seedInput_.begin(), seedInput_.end()), L"_");
        panel.controls = L"Enter 적용   Esc 취소   F2 패널";
    }
    else if (atlasMode_)
    {
        constexpr const wchar_t* modes[]{L"", L"원본 고도", L"게임 목표 고도", L"계단식 고도", L"지형 유형", L"모듈·경로", L"확장 월드"};
        add(L"지도  ", modes[atlasMode_]);
        if (atlasMode_ == 6 && HasNationalAtlas())
        {
            panel.heading = L"전국 도시와 도로";
            panel.rows.clear();
            const auto& city = GetCity(nationalCity_);
            add(city.name);
            add(L"위도 ", city.latitude, L"°  경도 ", city.longitude, L"°");
            add(L"도시 ", std::size(citySites), L"곳  ·  연결 ", std::size(cityRoads), L"개");
            panel.feedback = {L"황색 육로  ·  청색 나루  ·  청록색 선택 도시"};
            panel.controls = L"방향키 선택   Enter 입장   F4/Esc 닫기";
            return panel;
        }
        if (continuous_)
        {
            panel.heading = L"주변 도로와 거점";
            panel.rows.clear();
            panel.feedback = {L"금색 도로  ·  보라색 마을  ·  청록색 거점", L"청색 수로  ·  붉은색 도적 출몰지",
                L"연두색 도장  ·  노란색 토벌 목표"};
            panel.controls = L"F9/Esc 닫기   F4 전국 지도";
            return panel;
        }
        if (atlasMode_ == 6)
        {
            add(L"선택 모듈  ", worldFocus_.first, L", ", worldFocus_.second);
            add(L"한 칸  ", worldStride_ * moduleSize, L" m   (+/− 배율)");
            if (!worldAtlas_.empty() && worldAtlas_[32 * 64 + 32])
                add(L"선택 고도  ", (worldAtlas_[32 * 64 + 32]->heightLevel - map_.Settings().baseLevel) * heightStep, L" m");
        }
        else
        {
            add(L"선택 영역  ", regionX_, L", ", regionY_);
            if (!siteCells_.empty() && atlasMode_ == 5)
                panel.feedback = {L"금색 도로  ·  밝은 내부 길  ·  보라색 마을  ·  청록색 도시"};
        }
        panel.controls = L"방향키 이동   Enter 입장   F4 지도   F2 패널";
    }
    else if (const auto ground = map_.Sample(player_))
    {
        const auto& module = map_.Modules()[ground->module];
        const auto multiplier = MovementSpeedMultiplier();
        add(L"PgUp/PgDn 속도 ×", std::defaultfloat, std::setprecision(4), multiplier, L"  ·  걷기 ", walkSpeed * multiplier,
            L" / 달리기 ", runSpeed * multiplier, L" m/s");
        add(L"F10  좌클릭 타일 이동 ", clickTravel_ ? L"켜짐" : L"꺼짐");
        add(L"위치  ", player_.x, L", ", player_.y, L" m");
        add(L"고도  ", ground->elevation, L" m  ·  층 ", module.heightLevel, ground->ramp >= 0 ? L"  ·  경사로" : L"");
        if (debug_)
        {
            std::wstring exits;
            for (int d = West; d >= North; --d)
                exits += map_.Seam(ground->module, d) != SeamKind::Closed ? L'1' : L'0';
            add(L"모듈  ", module.x, L", ", module.y, L"  ·  출입구(서남동북) ", exits);
            if (macro_ && !fullMap_) add(L"지도 셀  ", module.x + regionX_, L", ", module.y + regionY_);
        }
        if (continuous_) add(L"발견한 마을 ", villageMap_.villages.size());
        else add(L"훈련 상대 체력  ", static_cast<int>(std::ceil(fieldDummy_.fighter.health)), L"/36  ·  발견한 마을 ", villageMap_.villages.size());
        if (ground->module < villageMap_.occupiedPlots.size() && villageMap_.occupiedPlots[ground->module])
            for (const auto& village : villageMap_.villages)
                if (std::find(village.plots.begin(), village.plots.end(), ground->module) != village.plots.end())
                {
                    add(L"마을  ", VillageKindName(village.kind));
                    break;
                }
        const auto plot = compounds_.plots.find(ground->module);
        if (plot != compounds_.plots.end())
        {
            const auto& site = activeSites_[plot->second.site];
            add(L"거점  ", site.name);
            if (site.rank)
            {
                const auto size = std::count_if(compounds_.plots.begin(), compounds_.plots.end(), [&](const auto& entry)
                { return entry.second.site == plot->second.site; });
                add(rankNames[static_cast<std::size_t>(*site.rank)], L"  ·  ", size, L"타일");
                add(site.location);
                if (debug_) add(basisNames[static_cast<std::size_t>(site.basis)]);
            }
            add(GetCompoundPlotPlan(site.profile.style, plot->second.use).name);
        }
        add(L"전투  체력 ", static_cast<int>(std::ceil(fieldPlayer_.health)), L"/100  ·  내공 ",
            static_cast<int>(std::ceil(fieldPlayer_.innerPower)), L"/", static_cast<int>(fieldPlayer_.innerPowerCapacity));
        if (attackLockX_ || attackLockY_)
            add(L"공격 방향 고정 ", attackLockY_ > 0 ? L"↑" : attackLockY_ < 0 ? L"↓" : L"",
                attackLockX_ > 0 ? L"→" : attackLockX_ < 0 ? L"←" : L"");
        panel.feedback = residentFeedback_;
        panel.controls = continuous_ ? L"E 대화   G 도움   F4 지도   F7 이동" : L"F2 패널   F4 지도   F6 마을   F7 이동";
        if (const auto city = city_.plots.find(ground->module); city != city_.plots.end())
        {
            if (continuous_) add(continuousCityPlots_.at(ground->module)->name);
            add(GetCityPlotPlan(city->second.use).name);
            if (!continuous_ && ground->module == city_.gate && player_.y < map_.Center(city_.gate).y - 4)
                panel.controls = L"E 연결 도로 선택   F4 지도   F7 이동";
        }
        else if (!continuous_ && !InLocalRegion() && plot != compounds_.plots.end()
            && std::string_view(activeSites_[plot->second.site].id) == "beggars"
            && (ground->module == siteCells_[plot->second.site] || ground->module == compounds_.sites[plot->second.site].gate))
            panel.controls = L"E 개봉 입장   F4 지도   F7 이동";
        if (!InLocalRegion() && world_ == ModuleWorld::Jianghu && fullMap_)
            for (const auto& citySite : citySites)
                if (HasJianghuEntrance(citySite) && ground->module == JianghuCityCell(citySite, map_.Settings().width, map_.Settings().depth))
                    panel.controls = std::wstring(L"E ") + citySite.name + L" 입장   F4 지도   F7 이동";
        if (!destinationError_.empty()) panel.feedback = {destinationError_};
        if (localRoad_)
        {
            const auto& route = routes_.front();
            const auto& road = cityRoads[*localRoad_];
            if (ground->module == route.front() || ground->module == route.back())
                panel.controls = road.kind == CityRoadKind::Ferry && ground->module == route.back()
                    ? L"E 나루를 건너 도시 입장   F7 이동"
                    : L"E 도시 입장   F4 지도   F7 이동";
        }
        if (continuous_)
        {
            const ContinuousWorld::Cell current{module.x, module.y};
            if (const auto school = minorSchools_.find(ground->module); school != minorSchools_.end())
            {
                add(school->second.name, L" 도장");
                panel.controls = L"E 도장   K 무공 목록   F9 주변 지도";
            }
            if (schoolTrial_)
            {
                const auto& trial = *schoolTrial_;
                if (trial.duel) add(L"비무  ·  상대 체력 ", trial.hits, L"  ·  내 기력 ", trial.stamina);
                else add(L"목인 수련  ·  남은 타격 ", trial.hits, L"  ·  ", DescribeSchoolArt(minorSchools_.at(trial.school).art));
                panel.controls = L"1 참   2 관   3 타   E 중단";
            }
            else if (equippedSchool_) add(L"4 장착 무공  ", minorSchools_.at(*equippedSchool_).art.name);
            if (schoolOrder_)
            {
                const auto* target = bandits_->At(map_, schoolOrder_->target);
                add(target && target->Remaining() == 0 ? L"토벌 완료  ·  의뢰한 도장에 보고" : L"토벌 진행 중  ·  F9 목표   X 포기");
                if (debug_)
                {
                    const auto& cell = map_.Modules()[schoolOrder_->target];
                    add(L"토벌 목표 타일  ", cell.x, L", ", cell.y);
                }
            }
            if (const auto* encounter = bandits_->At(map_, ground->module))
            {
                add(encounter->camp ? CampName(encounter->kind) : BanditName(encounter->kind),
                    L"  ·  남은 적 ", encounter->Remaining(), L"  ·  내 체력 ", static_cast<int>(std::ceil(fieldPlayer_.health)), L"/100");
                if (encounter->Remaining()) panel.controls = L"F1 스킬셋   1–3 기본 공격   Z 방어";
            }
            if (current == ContinuousWorld::ferryShore[0] || current == ContinuousWorld::ferryShore[1])
                panel.controls = L"E 해협 나루 건너기   F4 지도";
            if (current == BanditEncounters::ferryDeck && ferryCleared_) panel.controls = L"E 항해 계속하기";
        }
    }
    return panel;
}

void ModulePrototype::DrawGeometry(Renderer& renderer, const Geometry& geometry,
    const world::CameraView& camera, float height) const
{
    const auto view = world::MakeTerrainViewTransform(geometry.anchor, camera, height, depthRange);
    const auto probes = PlayerProbes(player_, height, geometry.anchor);
    const auto ground = *map_.Sample(player_);
    const auto& modules = map_.Modules();
    const auto footingLevel = modules[ground.module].heightLevel;
    const auto footing = TileFooting(map_, ground.module, geometry.anchor);
    auto footingBounds = footing.front().bounds;
    for (const auto& face : footing)
    {
        footingBounds.Include({face.bounds.left, face.bounds.bottom});
        footingBounds.Include({face.bounds.right, face.bounds.top});
    }
    const auto& vertices = geometry.surface->vertices;
    const auto projected = [](const Renderer::SurfaceVertex& vertex)
    { return world::OcclusionVertex{vertex.point, vertex.depth}; };
    const auto inside = [](const VisibilityProbe& probe, const auto& bounds)
    {
        return probe.point.x >= bounds.left && probe.point.x <= bounds.right
            && probe.point.y >= bounds.bottom && probe.point.y <= bounds.top;
    };
    const auto covers = [&](const Occluder& object)
    {
        if (object.terrain && std::abs(modules[object.cell].heightLevel - footingLevel) <= 1) return false;
        for (const auto& probe : probes)
        {
            if (!inside(probe, object)) continue;
            for (auto i = object.mesh.first; i < object.mesh.first + object.mesh.count; i += 3)
                if (TriangleCovers(vertices[i], vertices[i + 1], vertices[i + 2], probe)) return true;
        }
        if (!object.terrain || !footingBounds.Overlaps({object.left, object.right, object.bottom, object.top}))
            return false;
        for (auto i = object.mesh.first; i < object.mesh.first + object.mesh.count; i += 3)
        {
            const world::OcclusionTriangle triangle{projected(vertices[i]), projected(vertices[i + 1]), projected(vertices[i + 2])};
            if (!footingBounds.Overlaps(triangle.bounds)) continue;
            if (std::any_of(footing.begin(), footing.end(), [&](const auto& face) { return world::CoversFooting(triangle, face); }))
                return true;
        }
        return false;
    };
    std::vector<GLint> terrainStarts, fadeStarts, debugStarts;
    std::vector<GLsizei> terrainCounts, fadeCounts, debugCounts;
    terrainStarts.reserve(geometry.blocks.size()); terrainCounts.reserve(geometry.blocks.size());
    const auto opaque = [&](GLint start, GLsizei count)
    {
        if (count <= 0) return;
        terrainStarts.push_back(start);
        terrainCounts.push_back(count);
    };
    for (const auto& block : geometry.blocks)
    {
        const float left = block.left * view.scaleX + view.offsetX, right = block.right * view.scaleX + view.offsetX;
        const float bottom = block.bottom * view.scaleY + view.offsetY, top = block.top * view.scaleY + view.offsetY;
        if (right < -1 || left > 1 || top < -1 || bottom > 1) continue;
        auto opaqueStart = block.terrain.first;
        if (footingBounds.Overlaps({block.left, block.right, block.bottom, block.top}) ||
            std::any_of(probes.begin(), probes.end(), [&](const auto& probe) { return inside(probe, block); }))
        {
            std::optional<std::size_t> fadedTerrain;
            for (auto i = block.firstOccluder; i < block.endOccluder; ++i)
            {
                const auto& object = geometry.occluders[i];
                // Retained geometry records a tile before the fixed objects placed on it.
                const bool inheritsFade = !object.terrain && fadedTerrain == object.cell;
                if (!inheritsFade && !covers(object)) continue;
                if (object.terrain) fadedTerrain = object.cell;
                opaque(opaqueStart, object.mesh.first - opaqueStart);
                if (!fadeStarts.empty() && fadeStarts.back() + fadeCounts.back() == object.mesh.first)
                    fadeCounts.back() += object.mesh.count;
                else
                {
                    fadeStarts.push_back(object.mesh.first);
                    fadeCounts.push_back(object.mesh.count);
                }
                opaqueStart = object.mesh.first + object.mesh.count;
            }
        }
        opaque(opaqueStart, block.terrain.first + block.terrain.count - opaqueStart);
        if (debug_) { debugStarts.push_back(block.debug.first); debugCounts.push_back(block.debug.count); }
    }
    renderer.DrawRetainedSurface(*geometry.surface, terrainStarts, terrainCounts, view, false);
    renderer.DeferOccluders(*geometry.surface, std::move(fadeStarts), std::move(fadeCounts), view);
    if (debug_)
    {
        if (geometry.debugRoutes.count)
        {
            debugStarts.push_back(geometry.debugRoutes.first);
            debugCounts.push_back(geometry.debugRoutes.count);
        }
        renderer.DrawRetainedSurface(*geometry.surface, debugStarts, debugCounts, view, true);
    }
}

void ModulePrototype::Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const
{
    if (modelPreview_) { environmentModels_.DrawPreview(renderer, camera, *modelPreview_); return; }
    if (atlasMode_) { RenderAtlas(renderer, camera); return; }
    const auto height = PlayerHeight();
    if (geometry_.surface) DrawGeometry(renderer, geometry_, camera, static_cast<float>(height));
    for (const auto& entry : expansionGeometry_) DrawGeometry(renderer, entry.second, camera, static_cast<float>(height));
    RenderFieldCombat(renderer, camera);
}

void ModulePrototype::RenderFieldCombat(Renderer& renderer, const world::CameraView& camera) const
{
    using namespace combat;
    const double eyeHeight = PlayerHeight();
    constexpr RenderTint elements[]{{1,1,1,1}, {0.40f,0.90f,0.45f,1}, {1,0.39f,0.20f,1},
        {0.86f,0.61f,0.28f,1}, {0.89f,0.92f,1,1}, {0.23f,0.68f,0.99f,1}};
    const auto draw = [&](const Face& face, RenderTint tint) { DrawFace(renderer, face, tint, camera, eyeHeight); };
    const auto effect = [&](const Fighter& fighter, Point position, RenderTint warning, MartialArtElement element, double burst)
    {
        const auto phase = CurrentPhase(fighter);
        if (phase == Phase::Ready && burst <= 0.0) return;
        const auto ground = map_.Sample(position);
        if (!ground) return;
        const auto screen = world::ProjectElevated(static_cast<float>(position.x - player_.x),
            static_cast<float>(position.y - player_.y), static_cast<float>(ground->elevation - eyeHeight), camera.pixelsPerMeter);
        if (std::abs(screen.x) > camera.width / 2.0f + 150 || std::abs(screen.y) > camera.height / 2.0f + 150) return;

        if (phase == Phase::Startup || phase == Phase::Active)
        {
            const auto area = Area(fighter);
            const auto& move = Techniques[fighter.action.slot];
            const auto offset = [&](Vec2 p) { return p - fighter.position; };
            const auto vertex = [&](Vec2 p, double lift)
            {
                const Point point{position.x + p.x, position.y + p.z};
                const auto floor = lift <= 0.1 ? map_.Sample(point) : ground;
                const bool sameHeight = floor && std::abs(floor->elevation - ground->elevation) <= 0.75;
                return sameHeight ? Face::value_type{point, floor->elevation + lift}
                    : Face::value_type{position, ground->elevation + lift};
            };
            if (phase == Phase::Startup)
            {
                const float progress = std::clamp(fighter.action.elapsed / move.startup, 0.0f, 1.0f);
                for (std::size_t i = 0; i < area.count; ++i)
                {
                    const auto a = offset(area.points[i]), b = offset(area.points[(i + 1) % area.count]);
                    warning.alpha = 0.13f;
                    const auto innerA = vertex(a * progress, 0.055), innerB = vertex(b * progress, 0.055);
                    draw({{innerA, vertex(a, 0.055), vertex(b, 0.055), innerB}}, warning);
                    warning.alpha = 0.48f;
                    const auto center = vertex({}, 0.055);
                    draw({{center, innerA, innerB, center}}, warning);
                }
            }
            else
            {
                const float progress = std::clamp((fighter.action.elapsed - move.startup) / move.active, 0.0f, 1.0f);
                auto tint = elements[static_cast<std::size_t>(element)];
                tint.alpha = (std::min)(0.90f, (1.0f - progress) * 2.4f);
                if (move.form == Form::Pierce)
                {
                    const auto left = offset(area.points[0]), right = offset(area.points[3]);
                    const auto forward = fighter.action.direction * move.reach;
                    const auto tail = forward * (std::max)(0.0f, progress - 0.48f);
                    const auto tip = forward * (0.35f + 0.65f * progress);
                    draw({{vertex(tail + left * 0.75f, 0.94), vertex(tip, 1.06),
                        vertex(tail + right * 0.75f, 0.94), vertex(tail, 0.94)}}, tint);
                }
                else
                {
                    const bool wave = move.form == Form::Strike;
                    const float outer = wave ? 0.15f + progress * 0.85f : 1.0f;
                    const float inner = (std::max)(0.0f, outer - (wave ? 0.16f : 0.29f));
                    const double lift = wave ? 0.075 : 0.96;
                    for (std::size_t i = wave ? 0 : 1; i < (wave ? area.count : area.count - 1); ++i)
                    {
                        if (!wave && static_cast<float>(i - 1) / (area.count - 2) > progress + 0.18f) break;
                        const auto a = offset(area.points[i]), b = offset(area.points[(i + 1) % area.count]);
                        draw({{vertex(a * inner, lift), vertex(a * outer, lift),
                            vertex(b * outer, lift), vertex(b * inner, lift)}}, tint);
                    }
                }
            }
        }

        if (burst > 0.0)
        {
            const float remaining = static_cast<float>(std::clamp(burst / FieldClashDuration, 0.0, 1.0));
            const Point anchor{position.x - 0.56, position.y - 0.56};
            constexpr std::array<world::ScreenPoint, 4> rays{{{0.92f,0.42f}, {-0.76f,0.57f}, {-0.85f,-0.36f}, {0.68f,-0.61f}}};
            const auto spark = [&](float x, float y)
            { return Face::value_type{{anchor.x + x * 0.57735, anchor.y - x * 0.57735}, ground->elevation + 1.93 + y}; };
            const float core = 0.28f + 0.38f * (1.0f - remaining);
            draw({{spark(-core, 0), spark(0, core * 0.7f), spark(core, 0), spark(0, -core * 0.7f)}},
                {1, 0.91f, 0.57f, remaining * remaining});
            const float spread = 0.33f + 0.80f * (1.0f - remaining);
            for (const auto ray : rays)
            {
                const float x = ray.x * spread, y = ray.y * spread;
                const float width = 0.07f * remaining;
                draw({{spark(x - ray.y * width, y + ray.x * width), spark(x + ray.y * width, y - ray.x * width),
                    spark(x + ray.x * 0.40f, y + ray.y * 0.40f), spark(x + ray.x * 0.40f, y + ray.y * 0.40f)}},
                    {1, 0.72f, 0.30f, remaining});
            }
        }
    };
    constexpr RenderTint enemyWarning{0.99f, 0.26f, 0.25f, 1};
    effect(fieldPlayer_, player_, {0.21f, 0.92f, 0.78f, 1}, fieldElement_, playerBurst_);
    effect(fieldDummy_.fighter, enemy_, enemyWarning, MartialArtElement::None, fieldDummy_.burst);
    if (activeEncounter_)
        for (const auto& bandit : activeEncounter_->bandits)
            if (const auto found = fieldBandits_.find(&bandit); found != fieldBandits_.end())
                effect(found->second.fighter, bandit.position, enemyWarning, MartialArtElement::None, found->second.burst);
    for (const auto& [id, resident] : fieldResidents_)
    {
        const auto& enemy = resident.enemy;
        const Point position{player_.x + enemy.fighter.position.x, player_.y + enemy.fighter.position.z};
        effect(enemy.fighter, position, enemyWarning, MartialArtElement::None, enemy.burst);
    }
}
bool ModulePrototype::DrawCharacterModel(Renderer& renderer, const world::CameraView& camera, Point position,
    double ground, double eyeHeight, const NpcPose& pose, bool canOccludePlayer) const
{
    if (camera.pixelsPerMeter * pose.height < 9) return false;
    const auto& mesh = npcModels_.Project(camera.position, position, ground, pose);
    if (mesh.empty()) return false;
    const auto view = world::MakeTerrainViewTransform(camera.position, camera, static_cast<float>(eyeHeight), depthRange);
    const auto center = world::ProjectElevated(static_cast<float>(position.x - player_.x),
        static_cast<float>(position.y - player_.y), static_cast<float>(ground - eyeHeight), 1);
    if (canOccludePlayer && std::abs(center.x) <= 3 && std::abs(center.y) <= 4
        && MeshCoversPlayer(mesh, PlayerProbes(player_, eyeHeight, camera.position)))
        renderer.DeferActorOccluder(mesh, view);
    else renderer.DrawSurfaceTriangles(mesh, view);
    return true;
}

void ModulePrototype::RenderFigure(Renderer& renderer, const world::CameraView& camera, bool enemy) const
{
    if (modelPreview_) return;
    if (atlasMode_) return;
    if (enemy && fieldDummy_.fighter.health <= 0) return;
    const auto p = enemy ? enemy_ : player_;
    const auto ground = map_.Sample(p);
    if (!ground) return;
    const double h = ground->elevation, height = PlayerHeight();
    if (enemy)
        QueueNpcLabel(camera, p, h, {0, 0, 0, L"훈련 상대", L"", {},
            static_cast<int>(std::ceil(fieldDummy_.fighter.health)), static_cast<int>(3 * FieldHealthUnit),
            static_cast<int>(std::ceil(fieldDummy_.fighter.innerPower)), static_cast<int>(fieldDummy_.fighter.innerPowerCapacity)});
    const RenderTint color = enemy ? RenderTint{0.89f, 0.33f, 0.24f, 1} : RenderTint{0.38f, 0.89f, 0.93f, 1};
    auto pose = enemy ? FighterPose(&fieldDummy_.fighter, {player_.x - p.x, player_.y - p.y},
        fieldDummy_.moving ? NpcMotion::Walk : NpcMotion::CombatIdle, static_cast<float>(characterAnimationTime_), color)
        : FighterPose(&fieldPlayer_, facing_, playerLocomotion_, static_cast<float>(characterAnimationTime_), color);
    if (!enemy)
    {
        pose.weapon = fieldPlayer_.weapon;
        if (camera.pixelsPerMeter * pose.height >= 9)
        {
            constexpr Point directions[]{{1, 0}, {0.707, 0.707}, {0, 1}, {-0.707, 0.707},
                {-1, 0}, {-0.707, -0.707}, {0, -1}, {0.707, -0.707}};
            const auto markerPoint = [&](Point direction, double radius)
            {
                const Point point{p.x + direction.x * radius, p.y + direction.y * radius};
                const auto floor = map_.Sample(point, 0);
                const double level = floor && std::abs(floor->elevation - h) < 0.6 ? floor->elevation : h;
                return Vertex{point, level + 0.04};
            };
            constexpr RenderTint marker{0.35f, 0.91f, 0.88f, 0.78f};
            for (std::size_t i = 0; i < std::size(directions); ++i)
            {
                const auto a = directions[i], b = directions[(i + 1) % std::size(directions)];
                DrawFace(renderer, {{markerPoint(a, 0.56), markerPoint(a, 0.68),
                    markerPoint(b, 0.68), markerPoint(b, 0.56)}}, marker, camera, height);
            }
        }
    }
    if (DrawCharacterModel(renderer, camera, p, h, height, pose, enemy)) return;
    DrawFigureMesh(renderer, camera, player_, height, p, h, enemy, [&](const auto& draw)
    {
        Box({p.x - 0.42, p.y - 0.42, p.x + 0.42, p.y + 0.42}, h, h + 1.4, color, draw);
        Box({p.x - 0.26, p.y - 0.26, p.x + 0.26, p.y + 0.26}, h + 1.4, h + 1.9, Shade(color, 0.80f), draw);
    });
}

void ModulePrototype::RenderResidents(Renderer& renderer, const world::CameraView& camera) const
{
    if (modelPreview_) return;
    if (atlasMode_) return;
    if (bandits_) RenderBandits(renderer, camera);
    if (schoolTrial_)
    {
        const auto& trial = *schoolTrial_;
        const auto position = trial.target;
        if (const auto ground = map_.Sample(position))
        {
            const auto maximum = trial.duel ? 3 + static_cast<int>(minorSchools_.at(trial.school).art.rarity) : 3;
            QueueNpcLabel(camera, position, ground->elevation, {0, 0, 0, trial.duel ? L"비무 상대" : L"목인",
                L"", {}, trial.hits, maximum, 0, 0});
            const auto h = ground->elevation, height = PlayerHeight();
            const auto tint = trial.duel ? RenderTint{0.72f,0.35f,0.52f,1} : RenderTint{0.62f,0.46f,0.28f,1};
            const NpcPose pose = FighterPose(nullptr, {player_.x - position.x, player_.y - position.y}, NpcMotion::CombatIdle,
                static_cast<float>(characterAnimationTime_), tint);
            if (!trial.duel || !DrawCharacterModel(renderer, camera, position, h, height, pose))
                DrawFigureMesh(renderer, camera, player_, height, position, h, true, [&](const auto& draw)
            {
                Box({position.x-0.42, position.y-0.42, position.x+0.42, position.y+0.42}, h, h+1.8, tint, draw);
            });
        }
    }
    if (villageMap_.villages.empty() && settlementResidents_.empty()) return;
    const double height = PlayerHeight();
    constexpr std::array<RenderTint, static_cast<std::size_t>(NpcRole::Leader) + 1> coats{{
        {0.67f,0.38f,0.31f,1}, {0.29f,0.39f,0.49f,1}, {0.57f,0.68f,0.55f,1}, {0.75f,0.58f,0.29f,1},
        {0.54f,0.31f,0.32f,1}, {0.41f,0.46f,0.31f,1}, {0.60f,0.47f,0.39f,1}, {0.29f,0.35f,0.57f,1},
        {0.68f,0.29f,0.25f,1}, {0.36f,0.43f,0.27f,1}, {0.34f,0.60f,0.57f,1}, {0.61f,0.59f,0.72f,1}, {0.75f,0.67f,0.82f,1}}};
    const auto drawResident = [&](const Resident& resident)
    {
        if (resident.health <= 0) return;
        const auto p = resident.position;
        const float x = static_cast<float>(p.x - camera.position.x - camera.offset.x);
        const float y = static_cast<float>(p.y - camera.position.z - camera.offset.z);
        const auto screen = world::ProjectElevated(x, y, static_cast<float>(resident.elevation - height), camera.pixelsPerMeter);
        if (std::abs(screen.x) > camera.width * 0.5f + 80 || std::abs(screen.y) > camera.height * 0.5f + 80) return;
        const auto h = resident.elevation;
        const auto affinity = villageMap_.affinity.Evaluate(resident.npc.id);
        const auto overall = static_cast<int>(std::lround(std::clamp(affinity.personal + affinity.surroundings, -100.0, 100.0)));
        const auto found = fieldResidents_.find(resident.npc.id);
        const auto* enemy = found == fieldResidents_.end() ? nullptr : &found->second.enemy;
        const bool speaking = !enemy && speechSeconds_ > 0 && speakingNpc_ == resident.npc.id;
        QueueNpcLabel(camera, p, h, {0, 0, 0, NpcRoleName(resident.npc.role), enemy ? L"적대 중" : speaking ? npcSpeech_ : L"", overall,
            resident.health, 3, enemy ? static_cast<int>(std::ceil(enemy->fighter.innerPower)) : 0,
            enemy ? static_cast<int>(enemy->fighter.innerPowerCapacity) : 0});
        const auto tint = coats[static_cast<std::size_t>(resident.npc.role)];
        const bool martial = IsMartialRole(resident.npc.role);
        const float seconds = static_cast<float>(characterAnimationTime_) + static_cast<float>(resident.npc.id % 17) * 0.137f;
        NpcPose pose{martial ? NpcBody::MartialArtist : NpcBody::Villager,
            speaking && !martial ? NpcMotion::Talk : resident.walking ? NpcMotion::Walk : NpcMotion::Idle,
            speaking ? Point{player_.x - p.x, player_.y - p.y} : resident.facing, seconds, martial ? 1.87f : 1.80f, tint};
        if (enemy)
        {
            const auto idle = martial ? NpcMotion::CombatIdle : NpcMotion::Idle;
            const auto combatPose = FighterPose(&enemy->fighter, {player_.x - p.x, player_.y - p.y},
                enemy->moving ? NpcMotion::Walk : idle, seconds, tint);
            pose.motion = combatPose.motion;
            pose.facing = combatPose.facing;
            pose.time = combatPose.time;
        }
        if (DrawCharacterModel(renderer, camera, p, h, height, pose)) return;
        const Point left{p.x - 0.40, p.y + 0.40}, right{p.x + 0.40, p.y - 0.40};
        DrawFigureMesh(renderer, camera, player_, height, p, h, true, [&](const auto& draw)
        {
            Wall(left, right, h, h, h + 1.35, h + 1.35, tint, draw);
            Wall({p.x-0.24,p.y+0.24}, {p.x+0.24,p.y-0.24},
                h+1.35, h+1.35, h+1.85, h+1.85, {0.77f,0.62f,0.48f,1}, draw);
            const auto role = resident.npc.role;
            if (role == NpcRole::CityGuard || role == NpcRole::Official || role == NpcRole::Gatekeeper
                || role == NpcRole::Elder || role == NpcRole::Leader)
                Wall({p.x-0.33,p.y+0.33}, {p.x+0.33,p.y-0.33},
                    h+1.68, h+1.68, h+1.98, h+1.98, Shade(tint, 0.62f), draw);
        });
    };
    if (continuous_ && lastDrawBlock_)
        VisitResidentBlocks(settlementResidents_, *lastDrawBlock_, continuousRadius + residentRouteBlockReach, drawResident);
    for (const auto& village : villageMap_.villages)
        for (const auto& resident : village.residents) drawResident(resident);
}

void ModulePrototype::RenderBandits(Renderer& renderer, const world::CameraView& camera) const
{
    const auto height = PlayerHeight();
    constexpr RenderTint coats[]{{0.67f,0.23f,0.22f,1}, {0.76f,0.34f,0.16f,1}, {0.25f,0.47f,0.72f,1}};
    for (const auto& [key, mesh] : expansionGeometry_)
    {
        const auto found = bandits_->All().find(key);
        if (found == bandits_->All().end() || !found->second) continue;
        const auto& encounter = *found->second;
        for (const auto& bandit : encounter.bandits)
        {
            if (bandit.health <= 0) continue;
            const auto ground = map_.Sample(bandit.position);
            if (!ground) continue;
            const auto p = bandit.position;
            const auto screen = world::ProjectElevated(static_cast<float>(p.x - player_.x),
                static_cast<float>(p.y - player_.y), static_cast<float>(ground->elevation - height), camera.pixelsPerMeter);
            if (std::abs(screen.x) > camera.width * 0.5f + 30 || std::abs(screen.y) > camera.height * 0.5f + 30) continue;
            const auto tint = coats[static_cast<std::size_t>(encounter.kind)];
            const auto fighter = fieldBandits_.find(&bandit);
            const auto* stats = fighter == fieldBandits_.end() ? nullptr : &fighter->second.fighter;
            QueueNpcLabel(camera, p, ground->elevation, {0, 0, 0, BanditName(encounter.kind), L"", {},
                static_cast<int>(std::ceil(stats ? stats->health : bandit.health * FieldHealthUnit)),
                static_cast<int>(3 * FieldHealthUnit), static_cast<int>(std::ceil(stats ? stats->innerPower : combat::MaxInnerPower)),
                static_cast<int>(stats ? stats->innerPowerCapacity : combat::MaxInnerPower)});
            const bool moving = fighter != fieldBandits_.end() && fighter->second.moving;
            const auto pose = FighterPose(stats, {player_.x - p.x, player_.y - p.y}, moving ? NpcMotion::Walk : NpcMotion::CombatIdle,
                static_cast<float>(characterAnimationTime_) + static_cast<float>(&bandit - encounter.bandits.data()) * 0.19f, tint);
            if (DrawCharacterModel(renderer, camera, p, ground->elevation, height, pose)) continue;
            DrawFigureMesh(renderer, camera, player_, height, p, ground->elevation, true, [&](const auto& draw)
            {
                const auto h = ground->elevation;
                Wall({p.x-0.44,p.y+0.44}, {p.x+0.44,p.y-0.44}, h, h, h+1.4, h+1.4, tint, draw);
                Wall({p.x-0.30,p.y+0.30}, {p.x+0.30,p.y-0.30}, h+1.4, h+1.4, h+1.97, h+1.97, Shade(tint, 0.60f), draw);
            });
        }
    }
}

void ModulePrototype::RenderWorldAtlas(Renderer& renderer, const world::CameraView& camera) const
{
    constexpr int width=64;
    if (worldAtlas_.size()!=width*width) return;
    const float size=(std::min)(camera.width,camera.height)*0.88f/width;
    const float left=-width*size*0.5f,bottom=left;
    const auto rect=[&](float x,float y,float w,float h,RenderTint color)
    {
        const world::ScreenPoint corners[]{{x,y},{x+w,y},{x+w,y+h},{x,y+h}};
        renderer.DrawSolidQuad(corners,color.red,color.green,color.blue,color.alpha);
    };
    for (int y=0;y<width;++y) for (int x=0;x<width;++x)
    {
        const auto& cell=worldAtlas_[y*width+x];
        if (!cell) continue;
        const double height=static_cast<double>(cell->heightLevel-map_.Settings().baseLevel);
        const auto shade=static_cast<float>(0.65+0.50*height/(height+12));
        const float sx=left+x*size,sy=bottom+y*size;
        rect(sx,sy,size,size,Shade(TerrainTint(cell->terrain),shade));
        // The blue outline marks the original DEM's outer boundary.
        const auto x0=worldFocus_.first+(x-width/2)*worldStride_;
        const auto y0=worldFocus_.second+(y-width/2)*worldStride_;
        constexpr RenderTint border{0.35f,0.82f,1,1};
        if (y0>=0 && y0<map_.Settings().depth)
        {
            if (x0<=0 && x0+worldStride_>0) rect(sx,sy,1,size,border);
            if (x0<map_.Settings().width && x0+worldStride_>=map_.Settings().width) rect(sx+size-1,sy,1,size,border);
        }
        if (x0>=0 && x0<map_.Settings().width)
        {
            if (y0<=0 && y0+worldStride_>0) rect(sx,sy,size,1,border);
            if (y0<map_.Settings().depth && y0+worldStride_>=map_.Settings().depth) rect(sx,sy+size-1,size,1,border);
        }
    }
    const auto& position=map_.Modules()[map_.Sample(player_)->module];
    for (const auto& village : villageMap_.villages)
    {
        const auto& cell = map_.Modules()[village.center];
        const double vx = static_cast<double>(cell.x - worldFocus_.first) / worldStride_ + width / 2;
        const double vy = static_cast<double>(cell.y - worldFocus_.second) / worldStride_ + width / 2;
        if (vx >= 0 && vy >= 0 && vx < width && vy < width)
            rect(left + static_cast<float>(vx + 0.15) * size, bottom + static_cast<float>(vy + 0.15) * size,
                size * 0.7f, size * 0.7f, {0.92f,0.49f,0.84f,1});
    }
    const double px=static_cast<double>(position.x-worldFocus_.first)/worldStride_+width/2;
    const double py=static_cast<double>(position.y-worldFocus_.second)/worldStride_+width/2;
    if (px>=0 && py>=0 && px<width && py<width)
        rect(left+static_cast<float>(px+0.2)*size,bottom+static_cast<float>(py+0.2)*size,
            size*0.6f,size*0.6f,{1,1,1,1});
    const float x=left+width/2*size,y=bottom+width/2*size;
    constexpr RenderTint cursor{1,0.82f,0.26f,1};
    rect(x-1,y-1,size+2,2,cursor); rect(x-1,y+size-1,size+2,2,cursor);
    rect(x-1,y-1,2,size+2,cursor); rect(x+size-1,y-1,2,size+2,cursor);
}

void ModulePrototype::RenderNationalAtlas(Renderer& renderer, const world::CameraView& camera) const
{
    const auto view = FitNationalAtlas(static_cast<float>(camera.width), static_cast<float>(camera.height));
    const auto project = [&](const CitySite& city) { return view.Project({city.longitude, city.latitude}); };
    const auto stroke = [&](world::ScreenPoint a, world::ScreenPoint b, float halfWidth, RenderTint color)
    {
        const float length = std::hypot(b.x - a.x, b.y - a.y);
        if (length < 0.01f) return;
        const float dx = (a.y - b.y) * halfWidth / length, dy = (b.x - a.x) * halfWidth / length;
        const world::ScreenPoint corners[]{{a.x-dx,a.y-dy},{b.x-dx,b.y-dy},{b.x+dx,b.y+dy},{a.x+dx,a.y+dy}};
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    };
    const auto mark = [&](world::ScreenPoint p, float radius, RenderTint color)
    {
        const world::ScreenPoint corners[]{{p.x-radius,p.y-radius},{p.x+radius,p.y-radius},
            {p.x+radius,p.y+radius},{p.x-radius,p.y+radius}};
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    };
    const auto outline = [&](const auto& points)
    {
        auto previous = view.Project(points[0]);
        for (const auto& point : points)
        {
            const auto current = view.Project(point);
            stroke(previous, current, 0.7f, {0.32f,0.48f,0.46f,1});
            previous = current;
        }
    };
    outline(mainlandOutline);
    outline(hainanOutline);
    for (const auto& road : cityRoads)
    {
        const bool selected = road.first == nationalCity_ || road.second == nationalCity_;
        const auto color = road.kind == CityRoadKind::Ferry ? RenderTint{0.29f,0.69f,0.87f,1}
            : selected ? RenderTint{1,0.84f,0.48f,1} : RenderTint{0.66f,0.49f,0.24f,1};
        stroke(project(GetCity(road.first)), project(GetCity(road.second)), selected ? 1.5f : 0.85f, color);
    }
    for (const auto& city : citySites) mark(project(city), city.halfWidth >= 8 ? 3.0f : 2.0f, {0.72f,0.83f,0.75f,1});
    mark(project(GetCity(nationalCity_)), 5, {0.26f,0.88f,0.81f,1});
    if (continuous_)
    {
        const auto [longitude, latitude] = ContinuousWorld::Geographic(player_);
        mark(view.Project({longitude, latitude}), 3, {1,1,1,1});
    }
}

void ModulePrototype::RenderContinuousLocalAtlas(Renderer& renderer, const world::CameraView& camera) const
{
    constexpr int radius = 32;
    const float size = (std::min)(camera.width, camera.height) * 0.86f / (radius * 2);
    const auto& current = map_.Modules()[map_.Sample(player_)->module];
    const auto rectangle = [&](float x, float y, float width, float height, RenderTint color)
    {
        const world::ScreenPoint corners[]{{x,y}, {x+width,y}, {x+width,y+height}, {x,y+height}};
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    };
    const auto mark = [&](std::int64_t x, std::int64_t y, float markerRadius, RenderTint color)
    {
        if (std::abs(x - current.x) >= radius || std::abs(y - current.y) >= radius) return;
        rectangle(static_cast<float>(x - current.x) * size - markerRadius,
            static_cast<float>(y - current.y) * size - markerRadius, markerRadius * 2, markerRadius * 2, color);
    };
    const float line = (std::max)(1.0f, size * 0.23f);
    constexpr RenderTint roadColor{0.91f,0.72f,0.38f,1};
    for (int dy = -radius; dy < radius; ++dy) for (int dx = -radius; dx < radius; ++dx)
    {
        const auto worldX = current.x + dx, worldY = current.y + dy;
        const float x = dx * size, y = dy * size;
        if (bandits_->RiverAt({worldX, worldY}))
            rectangle(x - line, y - line, 2 * line, 2 * line, {0.28f,0.62f,0.76f,1});
        auto links = continuous_->RoadsAt({worldX, worldY});
        if (const auto index = map_.IndexAt(worldX, worldY))
        {
            if (const auto city = city_.plots.find(*index); city != city_.plots.end()) links |= city->second.streets;
            if (const auto path = villageMap_.approach.find(*index); path != villageMap_.approach.end()) links |= path->second;
        }
        if ((links & Port(East)) && dx + 1 < radius) rectangle(x, y - line / 2, size, line, roadColor);
        if ((links & Port(North)) && dy + 1 < radius) rectangle(x - line / 2, y, line, size, roadColor);
    }
    for (const auto& city : citySites)
    {
        const auto [x, y] = ContinuousWorld::At(city.latitude, city.longitude);
        mark(x, y, 4, {0.28f,0.82f,0.79f,1});
    }
    for (const auto cell : siteCells_)
    {
        const auto& module = map_.Modules()[cell];
        mark(module.x, module.y, 3, {0.28f,0.82f,0.79f,1});
    }
    for (const auto& village : villageMap_.villages)
    {
        const auto& module = map_.Modules()[village.center];
        mark(module.x, module.y, 3, {0.92f,0.49f,0.84f,1});
    }
    for (const auto& [tile, school] : minorSchools_)
    {
        const auto& module = map_.Modules()[tile];
        mark(module.x, module.y, 3, schoolColor);
    }
    for (const auto& shore : ContinuousWorld::ferryShore) mark(shore.first, shore.second, 4, {0.29f,0.69f,0.87f,1});
    for (const auto& [key, mesh] : expansionGeometry_)
    {
        const auto found = bandits_->All().find(key);
        if (found == bandits_->All().end() || !found->second) continue;
        const auto& encounter = *found->second;
        const auto& cell = map_.Modules()[encounter.tile];
        mark(cell.x, cell.y, encounter.camp ? 3.6f : 2.6f, encounter.Remaining() > 0
            ? RenderTint{0.94f,0.35f,0.28f,1} : RenderTint{0.55f,0.45f,0.44f,1});
    }
    if (schoolOrder_)
    {
        const auto* target = bandits_->At(map_, schoolOrder_->target);
        const auto index = target && target->Remaining() > 0 ? schoolOrder_->target : schoolOrder_->school;
        const auto& tile = map_.Modules()[index];
        mark(tile.x, tile.y, 5, {1,0.85f,0.27f,1});
    }
    mark(current.x, current.y, 3, {1,1,1,1});
}

void ModulePrototype::RenderAtlas(Renderer& renderer, const world::CameraView& camera) const
{
    if (atlasMode_ == 6)
    {
        if (HasNationalAtlas()) RenderNationalAtlas(renderer, camera);
        else RenderWorldAtlas(renderer, camera);
        return;
    }
    if (continuous_) { RenderContinuousLocalAtlas(renderer, camera); return; }
    const auto& terrain = *macro_;
    const int width = terrain.settings.width, depth = terrain.settings.depth;
    const float size = (std::min)(camera.width * 0.88f / width, camera.height * 0.88f / depth);
    const float left = -width * size * 0.5f, bottom = -depth * size * 0.5f;
    const auto rectangle = [&](float x, float y, float w, float h, RenderTint color)
    {
        const world::ScreenPoint corners[]{{x,y}, {x+w,y}, {x+w,y+h}, {x,y+h}};
        renderer.DrawSolidQuad(corners, color.red, color.green, color.blue, color.alpha);
    };
    const auto number = [&](const MacroCell& cell)
    {
        if (atlasMode_ == 1) return cell.rawHeight;
        if (atlasMode_ == 2) return cell.targetHeight;
        return cell.terrace * heightStep;
    };
    if (atlasMode_ != 5)
    {
        const auto bounds = std::minmax_element(terrain.cells.begin(), terrain.cells.end(),
            [&](const auto& a, const auto& b) { return number(a) < number(b); });
        const double low = number(*bounds.first), span = (std::max)(1.0, number(*bounds.second) - low);
        for (int y = 0; y < depth; ++y)
            for (int x = 0; x < width; ++x)
            {
                const auto& cell = terrain.cells[static_cast<std::size_t>(y) * width + x];
                const auto value = static_cast<float>((number(cell) - low) / span);
                const auto tint = atlasMode_ == 4 ? TerrainTint(cell.kind)
                    : RenderTint{0.12f + 0.78f * value, 0.20f + 0.62f * value, 0.32f + 0.33f * value, 1};
                rectangle(left + x * size, bottom + y * size, size, size, tint);
            }
    }
    const float x0 = left + (fullMap_ ? 0 : regionX_) * size, y0 = bottom + (fullMap_ ? 0 : regionY_) * size;
    if (atlasMode_ == 5)
    {
        rectangle(x0, y0, map_.Settings().width * size, map_.Settings().depth * size, {0.12f,0.16f,0.17f,1});
        for (const auto& [index, plot] : city_.plots)
        {
            const auto& cell = map_.Modules()[index];
            const RenderTint color = plot.use == CityUse::Market ? RenderTint{0.80f,0.49f,0.26f,1}
                : plot.use == CityUse::Street ? RenderTint{0.50f,0.45f,0.39f,1} : RenderTint{0.56f,0.36f,0.29f,1};
            rectangle(x0 + cell.x * size, y0 + cell.y * size, size, size, color);
        }
        for (const auto& [index, plot] : compounds_.plots)
        {
            const auto& cell = map_.Modules()[index];
            const auto& palette = compoundPalettes[static_cast<std::size_t>(activeSites_[plot.site].profile.style)];
            rectangle(x0 + (cell.x + 0.08f) * size, y0 + (cell.y + 0.08f) * size,
                size * 0.84f, size * 0.84f, IsCompoundCourt(plot.use) ? palette.stone : palette.roof);
        }
        if (!approach_.empty())
        {
            const float thickness = (std::max)(2.0f, size * 0.24f);
            for (std::size_t i = 0; i < approach_.size(); ++i)
            {
                const auto& a = map_.Modules()[i];
                const float x = x0 + (a.x + 0.5f) * size - thickness * 0.5f;
                const float y = y0 + (a.y + 0.5f) * size - thickness * 0.5f;
                const auto plot = compounds_.plots.find(i);
                const unsigned internal = plot != compounds_.plots.end() ? plot->second.links : 0;
                const RenderTint externalColor{1,0.78f,0.28f,1}, internalColor{0.96f,0.91f,0.81f,1};
                if ((approach_[i] | internal) & Port(East))
                    rectangle(x, y, size + thickness, thickness, internal & Port(East) ? internalColor : externalColor);
                if ((approach_[i] | internal) & Port(North))
                    rectangle(x, y, thickness, size + thickness, internal & Port(North) ? internalColor : externalColor);
            }
        }
        else
            for (const auto& route : routes_)
                for (const auto i : route)
                {
                    const auto& cell = map_.Modules()[i];
                    rectangle(x0 + (cell.x + 0.35f) * size, y0 + (cell.y + 0.35f) * size,
                        size * 0.3f, size * 0.3f, {1,0.78f,0.28f,1});
                }
        if (world_ == ModuleWorld::Jianghu && fullMap_ && !InLocalRegion())
            for (const auto& site : citySites)
            {
                if (!HasJianghuEntrance(site)) continue;
                const auto& cell = map_.Modules()[JianghuCityCell(site, width, depth)];
                rectangle(x0 + (cell.x + 0.15f) * size, y0 + (cell.y + 0.15f) * size,
                    size * 0.7f, size * 0.7f, {0.28f,0.82f,0.79f,1});
            }
        const auto& start = map_.Modules()[map_.Start()];
        rectangle(x0 + (start.x + 0.24f) * size, y0 + (start.y + 0.24f) * size,
            size * 0.52f, size * 0.52f, {0.35f,0.96f,0.81f,1});
        for (const auto& village : villageMap_.villages)
        {
            const auto& center = map_.Modules()[village.center];
            rectangle(x0 + (center.x + 0.1f) * size, y0 + (center.y + 0.1f) * size,
                size * 0.8f, size * 0.8f, {0.92f,0.49f,0.84f,1});
        }
        for (const auto& site : compounds_.sites)
        {
            const auto& cell = map_.Modules()[site.gate];
            const float x = x0 + (cell.x + 0.5f) * size, y = y0 + (cell.y + 0.5f) * size;
            rectangle(x - size * 0.38f, y - size * 0.38f, size * 0.76f, size * 0.76f, {0.98f,0.94f,0.83f,1});
            rectangle(x - size * 0.22f, y - size * 0.22f, size * 0.44f, size * 0.44f, {0.31f,0.23f,0.18f,1});
        }
    }
    constexpr RenderTint outline{0.96f,0.90f,0.68f,1};
    const auto position = map_.Modules()[map_.Sample(player_)->module];
    if (position.x >= 0 && position.y >= 0 && position.x < map_.Settings().width && position.y < map_.Settings().depth)
        rectangle(x0 + (position.x + 0.25f) * size, y0 + (position.y + 0.25f) * size,
            size * 0.5f, size * 0.5f, {0.87f,0.93f,1,1});
    const float w = PreviewWidth() * size, h = PreviewDepth() * size;
    const float focusX = left + regionX_ * size, focusY = bottom + regionY_ * size;
    rectangle(focusX - 1, focusY - 1, w + 2, 2, outline);
    rectangle(focusX - 1, focusY + h - 1, w + 2, 2, outline);
    rectangle(focusX - 1, focusY - 1, 2, h + 2, outline);
    rectangle(focusX + w - 1, focusY - 1, 2, h + 2, outline);
}
}
