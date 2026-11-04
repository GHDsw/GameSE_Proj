#include "CityLayout.h"
#include "CityStreets.h"
#include "CityLots.h"
#include "CityBuildings.h"
#include "CityPublicSpaces.h"
#include "CityDistrictCores.h"
#include "CityDesignRules.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <set>
#include <tuple>

namespace world
{
namespace
{
using CellKey = std::pair<int, int>;
constexpr int kDirections[4][2] = { { -1, 0 }, { 0, -1 }, { 0, 1 }, { 1, 0 } };

double SegmentDistance(double x, double z, double ax, double az, double bx, double bz)
{
    const double dx = bx - ax, dz = bz - az;
    const double square = dx * dx + dz * dz;
    const double t = square > 0.0
        ? (std::max)(0.0, (std::min)(1.0, ((x - ax) * dx + (z - az) * dz) / square)) : 0.0;
    return std::hypot(x - ax - t * dx, z - az - t * dz);
}

// Connected seeded growth, not an unconstrained geometric Voronoi diagram.
// A cell is claimed only through an already owned neighbor. Water/holes are
// absent from the mask, so no district can jump across them.
bool GenerateDistricts(CityLayout& layout, std::uint64_t seed)
{
    std::map<CellKey, std::size_t> indices;
    for (std::size_t i = 0; i < layout.cells.size(); ++i)
        indices.emplace(CellKey{ static_cast<int>(layout.cells[i].coordinate.x),
            static_cast<int>(layout.cells[i].coordinate.z) }, i);
    const auto distance = [](GridCoordinate a, GridCoordinate b)
    { return std::hypot(static_cast<double>(a.x - b.x), static_cast<double>(a.z - b.z)); };
    std::set<CellKey> seeds;
    const auto add = [&](DistrictType type, GridCoordinate cell, std::uint64_t center)
    {
        UrbanDistrict district;
        district.id = StableId(Mix64(seed ^ layout.anchor.id), SeedCategory::CityLayout,
            cell, 60 + static_cast<int>(type), kCityLayoutGeneratorVersion);
        district.type = type; district.seedCell = cell; district.center = center;
        district.coreCell = cell;
        const auto& profile = layout.anchor.profile;
        district.wealth = std::clamp(profile.wealth, 0.0f, 1.0f);
        district.crime = std::clamp(profile.crime, 0.0f, 1.0f);
        district.pollution = std::clamp(profile.pollution, 0.0f, 1.0f);
        district.pedestrianDemand = 0.5f; district.vehicleDemand = 0.5f;
        switch (type)
        {
        case DistrictType::Corporate:
            district.wealth = 0.85f + 0.15f * district.wealth;
            district.crime *= 0.2f;
            district.pollution *= 0.3f; district.vehicleDemand = 0.8f; break;
        case DistrictType::ResidentialHigh:
            district.wealth = 0.75f + 0.25f * district.wealth;
            district.crime *= 0.3f;
            district.pollution *= 0.25f; break;
        case DistrictType::ResidentialLow:
            district.wealth *= 0.4f;
            district.crime = 0.35f + 0.5f * district.crime; break;
        case DistrictType::Slum:
            district.wealth *= 0.15f;
            district.crime = 0.65f + 0.35f * district.crime;
            district.pollution = 0.5f + 0.5f * district.pollution; break;
        case DistrictType::Industrial:
        case DistrictType::Logistics:
            district.pollution = 0.65f + 0.35f * district.pollution;
            district.pedestrianDemand = 0.2f; district.vehicleDemand = 0.95f; break;
        case DistrictType::Government:
            district.wealth = 0.55f; district.crime *= 0.4f;
            district.pedestrianDemand = 0.7f; break;
        default:
            district.pedestrianDemand = 0.9f;
            district.vehicleDemand = 0.7f; break;
        }
        district.density = CityDistrictDensity(type, profile);
        seeds.emplace(static_cast<int>(cell.x), static_cast<int>(cell.z));
        layout.districts.push_back(district);
    };
    for (const auto& center : layout.centers)
    {
        DistrictType type = DistrictType::Downtown;
        switch (center.type)
        {
        case UrbanCenterType::TransitHub: type = DistrictType::Logistics; break;
        case UrbanCenterType::CorporateCenter: type = DistrictType::Corporate; break;
        case UrbanCenterType::IndustrialCenter: type = DistrictType::Industrial; break;
        case UrbanCenterType::CommercialCenter: type = DistrictType::Commercial; break;
        case UrbanCenterType::OldTown: type = DistrictType::Entertainment; break;
        default: break;
        }
        add(type, center.cell, center.id);
    }
    CityDistrictCorePlanner cores(layout.cells);
    for (const auto& district : layout.districts)
        if (!cores.ReserveSeed(district.id, district.seedCell)) return false;
    const auto reserveCore = [&](UrbanDistrict& district)
    {
        CityDistrictCore core;
        const int preferred = district.type == DistrictType::Corporate || district.type == DistrictType::Industrial ? 3 : 2;
        if (!cores.TryReserve(district.id, district.seedCell, preferred, core)) return false;
        district.coreCell = core.minimum; district.coreSpan = core.span; return true;
    };
    // Protect the corporate footprint before later neighborhood seeds are sited.
    // All other center seeds are already protected and cannot be consumed.
    std::vector<std::size_t> centerOrder;
    for (std::size_t i = 0; i < layout.districts.size(); ++i) centerOrder.push_back(i);
    std::sort(centerOrder.begin(), centerOrder.end(), [&](std::size_t a, std::size_t b)
    {
        const auto& da = layout.districts[a]; const auto& db = layout.districts[b];
        if ((da.type == DistrictType::Corporate) != (db.type == DistrictType::Corporate))
            return da.type == DistrictType::Corporate;
        return da.id < db.id;
    });
    for (const auto index : centerOrder) if (!reserveCore(layout.districts[index])) return false;
    GridCoordinate rich = {}, poor = {};
    for (const auto& center : layout.centers)
        if (center.type == UrbanCenterType::CorporateCenter) rich = center.cell;
    const DistrictType neighborhoods[] = { DistrictType::ResidentialHigh,
        DistrictType::ResidentialLow, DistrictType::Slum, DistrictType::Government };
    for (const auto type : neighborhoods)
    {
        if (!WantsCityNeighborhood(type, layout.anchor)) continue;
        double best = -1.0e30;
        const UrbanCell* selected = nullptr;
        bool bestSupported = false;
        for (const auto& cell : layout.cells)
        {
            const CellKey key = { static_cast<int>(cell.coordinate.x), static_cast<int>(cell.coordinate.z) };
            if (seeds.count(key) || cores.Ownership().count({ key.first, key.second })) continue;
            double separation = 1.0e30;
            for (const auto& district : layout.districts)
                separation = (std::min)(separation, distance(cell.coordinate, district.seedCell));
            if (separation < 2.0) continue;
            double score = 0.12 * (std::min)(separation, 8.0);
            if (type == DistrictType::ResidentialHigh)
                score += cell.flatness + cell.transportAccess - cell.hazard
                    - 0.15 * distance(cell.coordinate, rich);
            else if (type == DistrictType::Government)
                score += cell.transportAccess - 0.3 * std::hypot(
                    cell.coordinate.x - (rich.x + poor.x) * 0.5,
                    cell.coordinate.z - (rich.z + poor.z) * 0.5);
            else
                score += 0.12 * distance(cell.coordinate, rich)
                    + 0.04 * distance(cell.coordinate, {}) - cell.transportAccess + cell.hazard;
            GridCoordinate minimum;
            const bool supported = cores.Find(cell.coordinate, 2, 0, minimum);
            if (!selected || (supported && !bestSupported) || (supported == bestSupported && score > best))
            { best = score; selected = &cell; bestSupported = supported; }
        }
        // A tiny or terrain-limited settlement need not contain every type.
        if (!selected) continue;
        add(type, selected->coordinate, 0);
        if (!reserveCore(layout.districts.back())) return false;
        if (type == DistrictType::ResidentialHigh) rich = selected->coordinate;
        if (type == DistrictType::ResidentialLow) poor = selected->coordinate;
    }
    std::sort(layout.districts.begin(), layout.districts.end(),
        [](const UrbanDistrict& a, const UrbanDistrict& b) { return a.id < b.id; });
    // Road corridors influence growth costs, without changing the Phase 4
    // routes or treating the unfinished arterial tree as a closed city block.
    std::map<std::uint64_t, WorldPosition> nodes;
    for (const auto& node : layout.roadNodes) nodes.emplace(node.id, node.position);
    std::vector<double> access(layout.cells.size(), 0.0);
    for (std::size_t i = 0; i < layout.cells.size(); ++i)
    {
        double nearest = 100.0;
        const auto& cell = layout.cells[i];
        for (const auto& road : layout.roads)
        {
            const auto a = nodes.at(road.a), b = nodes.at(road.b);
            nearest = (std::min)(nearest, SegmentDistance(0.0, 0.0,
                TransportCoordinateDelta(cell.position.x, a.x) / layout.cellMeters,
                TransportCoordinateDelta(cell.position.z, a.z) / layout.cellMeters,
                TransportCoordinateDelta(cell.position.x, b.x) / layout.cellMeters,
                TransportCoordinateDelta(cell.position.z, b.z) / layout.cellMeters));
        }
        access[i] = 1.0 / (1.0 + nearest);
    }
    using Claim = std::tuple<double, std::uint64_t, std::size_t, std::size_t>;
    std::priority_queue<Claim, std::vector<Claim>, std::greater<Claim>> frontier;
    std::vector<double> growthWeights;
    for (const auto& district : layout.districts)
        growthWeights.push_back(CityDistrictGrowthWeight(district.type, layout.anchor.profile));
    const auto expand = [&](std::size_t index, std::size_t owner, double cost)
    {
        const auto& cell = layout.cells[index];
        const auto type = layout.districts[owner].type;
        for (const auto& d : kDirections)
        {
            const auto found = indices.find({ static_cast<int>(cell.coordinate.x) + d[0],
                static_cast<int>(cell.coordinate.z) + d[1] });
            if (found == indices.end() || layout.cells[found->second].district != 0) continue;
            const auto next = found->second;
            const auto& neighbor = layout.cells[next];
            double step = 1.0 + 0.6 * (1.0 - neighbor.flatness)
                + 0.8 * std::fabs(access[index] - access[next]);
            if (type == DistrictType::Corporate || type == DistrictType::ResidentialHigh
                || type == DistrictType::Government)
                step += 0.7 * (1.0 - neighbor.flatness) + 0.4 * (1.0 - access[next])
                    + 1.5 * neighbor.hazard;
            if (type == DistrictType::Industrial || type == DistrictType::Logistics)
                step += 0.9 * (1.0 - access[next]);
            if (type == DistrictType::Slum)
                step += 0.7 * access[next] + 0.4 * (1.0 - neighbor.hazard);
            frontier.push({ cost + step / growthWeights[owner], layout.districts[owner].id, next, owner });
        }
    };
    // Every protected core is connected to its own seed. Expansion can never
    // take these cells, so later cheap claims cannot choke a functional center.
    std::map<std::uint64_t, std::size_t> districtIndices;
    for (std::size_t i = 0; i < layout.districts.size(); ++i)
        districtIndices.emplace(layout.districts[i].id, i);
    for (const auto& owned : cores.Ownership())
        layout.cells[indices.at({ static_cast<int>(owned.first.first), static_cast<int>(owned.first.second) })].district = owned.second;
    for (const auto& owned : cores.Ownership())
    {
        const auto index = indices.at({ static_cast<int>(owned.first.first), static_cast<int>(owned.first.second) });
        const auto owner = districtIndices.at(owned.second);
        expand(index, owner, distance(layout.cells[index].coordinate, layout.districts[owner].seedCell) / growthWeights[owner]);
    }
    while (!frontier.empty())
    {
        const auto claim = frontier.top(); frontier.pop();
        const auto index = std::get<2>(claim), owner = std::get<3>(claim);
        if (layout.cells[index].district != 0) continue;
        layout.cells[index].district = layout.districts[owner].id;
        expand(index, owner, std::get<0>(claim));
    }
    std::map<std::uint64_t, std::uint32_t> counts;
    for (const auto& cell : layout.cells) ++counts[cell.district];
    for (auto& district : layout.districts) district.cellCount = counts[district.id];
    return true;
}
}

bool CityLayoutGenerator::TryGenerate(const CityAnchor& city,
    const TransportNetwork& transport, CityLayout& output) const
{
    const auto& p = parameters_;
    if (!terrain_ || p.cellMeters < 128 || p.cellMeters > 1024 || p.cellMeters % 2 != 0
        || p.maximumRadiusCells < 4 || p.maximumRadiusCells > 48
        || p.baseTargetCells < 16 || p.baseTargetCells > 512
        || p.cellsPerGrade < 0 || p.cellsPerGrade > 128
        || p.minimumCenterSeparationCells < 1 || p.minimumCenterSeparationCells > 8
        || !std::isfinite(p.maximumSlope) || p.maximumSlope <= 0.0f
        || city.type > SettlementType::MegaCity || !ValidCityDesignProfile(city.profile))
        return false;
    CityLayout layout;
    layout.anchor = city;
    layout.cellMeters = p.cellMeters;
    const auto id = [&](GridCoordinate cell, std::uint64_t kind)
    { return StableId(Mix64(seed_ ^ city.id), SeedCategory::CityLayout, cell,
        kind, kCityLayoutGeneratorVersion); };
    const auto position = [&](CellKey cell, WorldPosition& result)
    { return TryMove(city.position, cell.first * p.cellMeters,
        cell.second * p.cellMeters, result); };
    const double extent = p.maximumRadiusCells * static_cast<double>(p.cellMeters);
    // Stable order, and only the city-side prefix is relevant to city growth.
    std::vector<const TransportLink*> incoming;
    for (const auto& link : transport.links)
        if (link.settlementA == city.id || link.settlementB == city.id)
            incoming.push_back(&link);
    std::sort(incoming.begin(), incoming.end(),
        [](const TransportLink* a, const TransportLink* b) { return a->id < b->id; });
    std::vector<std::vector<WorldPosition>> approaches;
    for (const auto* link : incoming)
    {
        if (link->route.size() < 2) return false;
        auto route = link->route;
        if (link->settlementB == city.id) std::reverse(route.begin(), route.end());
        if (route.front().x != city.position.x || route.front().z != city.position.z)
            return false;
        std::vector<WorldPosition> prefix;
        for (const auto point : route)
        {
            prefix.push_back(point);
            if (std::fabs(TransportCoordinateDelta(city.position.x, point.x)) > 2.0 * extent
                || std::fabs(TransportCoordinateDelta(city.position.z, point.z)) > 2.0 * extent)
                break;
        }
        approaches.push_back(std::move(prefix));
    }
    std::map<CellKey, UrbanCell> accepted;
    std::set<CellKey> examined;
    using Candidate = std::tuple<double, int, int>;
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<Candidate>> frontier;
    std::map<CellKey, UrbanCell> candidates;
    const auto offer = [&](CellKey key)
    {
        if (std::abs(key.first) > p.maximumRadiusCells
            || std::abs(key.second) > p.maximumRadiusCells || !examined.insert(key).second)
            return;
        WorldPosition center;
        if (!position(key, center)) return;
        const auto sample = terrain_(center);
        if (!std::isfinite(sample.elevationMeters) || !std::isfinite(sample.hazard)
            || !std::isfinite(sample.waterProximity)) return;
        if (sample.ocean || sample.river) return;
        if (sample.terraced)
        {
            // Urban cells must not average a cliff away across a 256m probe.
            // Boundary/midpoint samples are an admission check, not navigation.
            const auto half = p.cellMeters / 2;
            for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x)
            {
                if (x == 0 && z == 0) continue;
                WorldPosition probe;
                if (!TryMove(center, x * half, z * half, probe)) return;
                const auto boundary = terrain_(probe);
                if (boundary.ocean || boundary.river || boundary.elevationMeters != sample.elevationMeters) return;
            }
        }
        float slope = 0.0f;
        for (const auto& d : kDirections)
        {
            WorldPosition probe;
            if (!TryMove(center, d[0] * p.cellMeters, d[1] * p.cellMeters, probe)) return;
            slope = (std::max)(slope,
                std::fabs(terrain_(probe).elevationMeters - sample.elevationMeters)
                    / static_cast<float>(p.cellMeters));
        }
        if (!std::isfinite(slope) || slope > p.maximumSlope) return;
        double distance = extent;
        const double x = key.first * static_cast<double>(p.cellMeters);
        const double z = key.second * static_cast<double>(p.cellMeters);
        for (const auto& route : approaches)
            for (std::size_t i = 1; i < route.size(); ++i)
                distance = (std::min)(distance, SegmentDistance(x, z,
                    TransportCoordinateDelta(city.position.x, route[i - 1].x),
                    TransportCoordinateDelta(city.position.z, route[i - 1].z),
                    TransportCoordinateDelta(city.position.x, route[i].x),
                    TransportCoordinateDelta(city.position.z, route[i].z)));
        int neighbors = 0;
        for (const auto& d : kDirections)
            neighbors += accepted.count({ key.first + d[0], key.second + d[1] }) != 0;
        UrbanCell cell;
        cell.coordinate = { key.first, key.second };
        cell.id = id(cell.coordinate, 1);
        cell.position = center;
        cell.flatness = 1.0f - slope / p.maximumSlope;
        cell.hazard = std::clamp(sample.hazard, 0.0f, 1.0f);
        cell.transportAccess = static_cast<float>(1.0 / (1.0 + distance / (3.0 * p.cellMeters)));
        const float noise = static_cast<float>(Mix64(cell.id) % 10000) / 10000.0f;
        cell.growthScore = 0.35f * cell.flatness + 0.15f * sample.waterProximity
            + 0.25f * cell.transportAccess
            + 0.10f * neighbors + 0.10f * noise - 0.30f * sample.hazard
            - 0.06f * static_cast<float>(std::hypot(x, z) / extent);
        candidates.emplace(key, cell);
        frontier.push({ -cell.growthScore, key.first, key.second });
    };
    offer({ 0, 0 });
    const int target = p.baseTargetCells + p.cellsPerGrade * static_cast<int>(city.type);
    while (!frontier.empty() && accepted.size() < static_cast<std::size_t>(target))
    {
        const auto next = frontier.top(); frontier.pop();
        const CellKey key = { std::get<1>(next), std::get<2>(next) };
        // Avoid diagonal-only contacts: each boundary vertex must have one
        // predecessor/successor. Enclosed holes remain separate valid rings.
        const auto occupied = [&](int x, int z)
        { return CellKey{ x, z } == key || accepted.count({ x, z }) != 0; };
        bool pinch = false;
        for (int z = key.second - 1; z <= key.second; ++z)
            for (int x = key.first - 1; x <= key.first; ++x)
            {
                const bool a = occupied(x, z), b = occupied(x + 1, z);
                const bool c = occupied(x, z + 1), d = occupied(x + 1, z + 1);
                pinch |= a == d && b == c && a != b;
            }
        if (pinch) continue;
        accepted.emplace(key, candidates.at(key));
        for (const auto& d : kDirections) offer({ key.first + d[0], key.second + d[1] });
    }
    if (accepted.size() < 4 || accepted.count({ 0, 0 }) == 0) return false;
    layout.growthLimited = accepted.size() < static_cast<std::size_t>(target);
    for (const auto& entry : accepted) layout.cells.push_back(entry.second);
    std::map<CellKey, CellKey> boundaryEdges;
    for (const auto& entry : accepted)
    {
        const int x = entry.first.first, z = entry.first.second;
        const auto edge = [&](CellKey a, CellKey b)
        { return boundaryEdges.emplace(a, b).second; };
        if (!accepted.count({ x, z - 1 }) && !edge({ x, z }, { x + 1, z })) return false;
        if (!accepted.count({ x + 1, z }) && !edge({ x + 1, z }, { x + 1, z + 1 })) return false;
        if (!accepted.count({ x, z + 1 }) && !edge({ x + 1, z + 1 }, { x, z + 1 })) return false;
        if (!accepted.count({ x - 1, z }) && !edge({ x, z + 1 }, { x, z })) return false;
    }
    while (!boundaryEdges.empty())
    {
        const CellKey start = boundaryEdges.begin()->first;
        CellKey cursor = start;
        std::vector<WorldPosition> ring;
        do
        {
            const auto found = boundaryEdges.find(cursor);
            if (found == boundaryEdges.end()) return false;
            WorldPosition vertex;
            if (!TryMove(city.position, cursor.first * p.cellMeters - p.cellMeters / 2,
                cursor.second * p.cellMeters - p.cellMeters / 2, vertex)) return false;
            ring.push_back(vertex);
            cursor = found->second;
            boundaryEdges.erase(found);
        } while (cursor != start);
        if (ring.size() < 4) return false;
        layout.boundary.push_back(std::move(ring));
    }
    CityDistrictCorePlanner centerSpace(layout.cells);
    const auto addCenter = [&](UrbanCenterType type, CellKey key)
    {
        const auto& cell = accepted.at(key);
        const auto stable = id(cell.coordinate, 10 + static_cast<int>(type));
        if (!centerSpace.ReserveSeed(stable, cell.coordinate)) return false;
        if (type == UrbanCenterType::CorporateCenter)
        {
            CityDistrictCore protectedCore;
            if (!centerSpace.TryReserve(stable, cell.coordinate, 3, protectedCore)) return false;
        }
        layout.centers.push_back({ stable, type, cell.position, cell.coordinate });
        return true;
    };
    if (!addCenter(UrbanCenterType::Downtown, { 0, 0 })) return false;
    const auto roles = CityCenterRoles(city);
    for (std::size_t roleIndex = 1; roleIndex < roles.size(); ++roleIndex)
    {
        const auto role = roles[roleIndex];
        double best = -1.0e30;
        CellKey selected;
        bool found = false;
        int bestSupport = 0;
        for (const auto& entry : accepted)
        {
            if (centerSpace.Ownership().count({ entry.first.first, entry.first.second })) continue;
            double separation = 1.0e30;
            for (const auto& center : layout.centers)
                separation = (std::min)(separation,
                    std::hypot(entry.first.first - static_cast<double>(center.cell.x),
                        entry.first.second - static_cast<double>(center.cell.z)));
            if (separation < p.minimumCenterSeparationCells) continue;
            const auto sample = terrain_(entry.second.position);
            const double radial = std::hypot(static_cast<double>(entry.first.first), static_cast<double>(entry.first.second));
            const double score = entry.second.growthScore + 0.04 * separation
                + (role == UrbanCenterType::CorporateCenter ? city.profile.wealth * entry.second.flatness - 0.04 * radial : 0.0)
                + (role == UrbanCenterType::IndustrialCenter ? sample.resources * city.profile.industrialization + 0.03 * radial : 0.0)
                + (role == UrbanCenterType::TransitHub ? entry.second.transportAccess : 0.0);
            GridCoordinate minimum;
            int support = centerSpace.Find(entry.second.coordinate, 2, 0, minimum) ? 2 : 1;
            if ((role == UrbanCenterType::CorporateCenter || role == UrbanCenterType::IndustrialCenter)
                && centerSpace.Find(entry.second.coordinate, 3, 0, minimum)) support = 3;
            if (!found || support > bestSupport || (support == bestSupport && score > best))
            { best = score; selected = entry.first; found = true; bestSupport = support; }
        }
        if (found && !addCenter(role, selected)) return false;
    }
    std::map<CellKey, std::uint64_t> nodeIds;
    std::map<std::pair<std::int64_t, std::int64_t>, std::uint64_t> nodePositions;
    std::set<std::pair<std::uint64_t, std::uint64_t>> edges;
    const auto node = [&](CellKey key)
    {
        const auto stable = id({ key.first, key.second }, 30);
        if (nodeIds.emplace(key, stable).second)
        {
            layout.roadNodes.push_back({ stable, accepted.at(key).position });
            const auto pos = accepted.at(key).position;
            nodePositions.emplace(std::make_pair(pos.x, pos.z), stable);
        }
        return stable;
    };
    const auto connect = [&](std::uint64_t a, std::uint64_t b)
    {
        const auto pair = std::minmax(a, b);
        if (a != b && edges.emplace(pair.first, pair.second).second)
            layout.roads.push_back({ Mix64(id({}, 31) ^ Mix64(pair.first) ^ Mix64(pair.second)),
                pair.first, pair.second, UrbanRoadClass::Arterial,
                city.type >= SettlementType::City ? 4 : 2, 50.0f });
    };
    // One shared rooted road tree: branches use the same cell node IDs and
    // edges, so overlaps are junctions, not duplicated disconnected strokes.
    std::map<CellKey, CellKey> parents;
    std::queue<CellKey> queue;
    parents.emplace(CellKey{ 0, 0 }, CellKey{ 0, 0 }); queue.push({ 0, 0 });
    while (!queue.empty())
    {
        const auto current = queue.front(); queue.pop();
        for (const auto& d : kDirections)
        {
            const CellKey next = { current.first + d[0], current.second + d[1] };
            if (accepted.count(next) && parents.emplace(next, current).second) queue.push(next);
        }
    }
    const auto connectCell = [&](CellKey key)
    {
        if (!parents.count(key)) return false;
        node(key);
        while (key != CellKey{ 0, 0 })
        {
            const auto parent = parents.at(key);
            connect(node(key), node(parent)); key = parent;
        }
        return true;
    };
    node({ 0, 0 });
    for (const auto& center : layout.centers)
        if (!connectCell({ static_cast<int>(center.cell.x), static_cast<int>(center.cell.z) })) return false;
    for (std::size_t routeIndex = 0; routeIndex < approaches.size(); ++routeIndex)
    {
        const auto& route = approaches[routeIndex];
        bool found = false;
        for (std::size_t i = 1; i < route.size() && !found; ++i)
        {
            const double ax = TransportCoordinateDelta(city.position.x, route[i - 1].x);
            const double az = TransportCoordinateDelta(city.position.z, route[i - 1].z);
            const double dx = TransportCoordinateDelta(route[i - 1].x, route[i].x);
            const double dz = TransportCoordinateDelta(route[i - 1].z, route[i].z);
            double bestT = 2.0;
            WorldPosition crossing;
            for (const auto& ring : layout.boundary)
                for (std::size_t j = 0; j < ring.size(); ++j)
                {
                    const auto a = ring[j], b = ring[(j + 1) % ring.size()];
                    const double x = TransportCoordinateDelta(city.position.x, a.x);
                    const double z = TransportCoordinateDelta(city.position.z, a.z);
                    const double ex = TransportCoordinateDelta(a.x, b.x);
                    const double ez = TransportCoordinateDelta(a.z, b.z);
                    const double determinant = dx * ez - dz * ex;
                    if (std::fabs(determinant) < 1.0e-9) continue;
                    const double t = ((x - ax) * ez - (z - az) * ex) / determinant;
                    const double u = ((x - ax) * dz - (z - az) * dx) / determinant;
                    if (t >= 0.0 && t <= 1.0 && u >= 0.0 && u <= 1.0 && t < bestT)
                    {
                        const double step = 0.01 / (1.0 + std::hypot(dx, dz));
                        const auto contains = [&](double along)
                        {
                            const CellKey cell = {
                                static_cast<int>(std::floor((ax + dx * along + p.cellMeters / 2) / p.cellMeters)),
                                static_cast<int>(std::floor((az + dz * along + p.cellMeters / 2) / p.cellMeters)) };
                            return accepted.count(cell) != 0;
                        };
                        if (!contains((std::max)(0.0, t - step)) || contains(t + step)) continue;
                        bestT = t;
                        if (!TryMove(route[i - 1], static_cast<std::int64_t>(std::llround(dx * t)),
                            static_cast<std::int64_t>(std::llround(dz * t)), crossing)) return false;
                    }
                }
            if (bestT > 1.0) continue;
            const double before = (std::max)(0.0, bestT - 0.01 / (1.0 + std::hypot(dx, dz)));
            const CellKey inside = {
                static_cast<int>(std::floor((ax + dx * before + p.cellMeters / 2) / p.cellMeters)),
                static_cast<int>(std::floor((az + dz * before + p.cellMeters / 2) / p.cellMeters)) };
            if (!accepted.count(inside) || !connectCell(inside)) return false;
            const auto stable = Mix64(id({}, 40) ^ incoming[routeIndex]->id);
            const auto existing = nodePositions.find({ crossing.x, crossing.z });
            const auto gatewayNode = existing == nodePositions.end() ? stable : existing->second;
            if (existing == nodePositions.end())
            {
                layout.roadNodes.push_back({ gatewayNode, crossing });
                nodePositions.emplace(std::make_pair(crossing.x, crossing.z), gatewayNode);
            }
            connect(node(inside), gatewayNode);
            layout.gateways.push_back({ stable, incoming[routeIndex]->id, gatewayNode, crossing });
            found = true;
        }
        // Co-located logical transfers may have no boundary crossing.
        if (!found && route.size() > 1
            && (route.back().x != city.position.x || route.back().z != city.position.z)) return false;
    }
    std::sort(layout.roadNodes.begin(), layout.roadNodes.end(),
        [](const UrbanRoadNode& a, const UrbanRoadNode& b) { return a.id < b.id; });
    std::sort(layout.roads.begin(), layout.roads.end(),
        [](const UrbanRoadEdge& a, const UrbanRoadEdge& b) { return a.id < b.id; });
    if (!GenerateDistricts(layout, seed_)) return false;
    if (!TryGenerateCityStreets(layout, seed_)) return false;
    if (!TryGenerateCityLots(layout, seed_)) return false;
    if (!TryGenerateCityPublicSpaces(layout, seed_)) return false;
    if (!TryGenerateCityBuildings(layout, seed_)) return false;
    output = std::move(layout);
    return true;
}
}
