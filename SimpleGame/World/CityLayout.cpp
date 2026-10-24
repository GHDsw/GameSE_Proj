#include "CityLayout.h"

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
        || city.type > SettlementType::MegaCity)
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
    const auto addCenter = [&](UrbanCenterType type, CellKey key)
    {
        const auto& cell = accepted.at(key);
        layout.centers.push_back({ id(cell.coordinate, 10 + static_cast<int>(type)),
            type, cell.position, cell.coordinate });
    };
    addCenter(UrbanCenterType::Downtown, { 0, 0 });
    const int centerCount = (std::min)(6, 1 + static_cast<int>(city.type));
    for (int role = 1; role < centerCount; ++role)
    {
        double best = -1.0e30;
        CellKey selected;
        bool found = false;
        for (const auto& entry : accepted)
        {
            double separation = 1.0e30;
            for (const auto& center : layout.centers)
                separation = (std::min)(separation,
                    std::hypot(entry.first.first - static_cast<double>(center.cell.x),
                        entry.first.second - static_cast<double>(center.cell.z)));
            if (separation < p.minimumCenterSeparationCells) continue;
            const auto sample = terrain_(entry.second.position);
            const double score = entry.second.growthScore
                + 0.04 * separation + (role == 2 ? city.profile.wealth * entry.second.flatness : 0.0)
                + (role == 3 ? sample.resources * city.profile.industrialization : 0.0)
                + (role == 1 ? entry.second.transportAccess : 0.0);
            if (score > best) { best = score; selected = entry.first; found = true; }
        }
        if (found) addCenter(static_cast<UrbanCenterType>(role), selected);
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
    output = std::move(layout);
    return true;
}
}
