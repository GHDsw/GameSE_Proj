#include "CityLayout.h"
#include "CityStreets.h"
#include "CityLots.h"
#include "CityBuildings.h"
#include "CityPublicSpaces.h"
#include "CityDiagnostics.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <set>
#include <utility>

namespace world
{
std::vector<std::string> AuditCityLayout(const CityLayout& layout)
{
    std::vector<std::string> issues;
    using Key = std::pair<std::int64_t, std::int64_t>;
    const auto key = [](WorldPosition p) { return Key{ p.x, p.z }; };
    if (layout.cellMeters < 128 || layout.cellMeters > 1024
        || layout.cells.empty() || layout.boundary.empty())
        return { "Missing city footprint." };
    std::map<Key, WorldPosition> cells;
    std::set<std::uint64_t> cellIds;
    for (const auto& cell : layout.cells)
    {
        WorldPosition expected;
        if (!std::isfinite(cell.hazard) || cell.hazard < 0.0f || cell.hazard > 1.0f)
            issues.push_back("Invalid cell hazard.");
        if (!cells.emplace(Key{ cell.coordinate.x, cell.coordinate.z }, cell.position).second
            || !cellIds.insert(cell.id).second) issues.push_back("Duplicate city cell.");
        if (cell.coordinate.x < -48 || cell.coordinate.x > 48
            || cell.coordinate.z < -48 || cell.coordinate.z > 48
            || !TryMove(layout.anchor.position, cell.coordinate.x * layout.cellMeters,
                cell.coordinate.z * layout.cellMeters, expected)
            || key(expected) != key(cell.position)) issues.push_back("Invalid city cell position.");
    }
    const auto cellAt = [&](WorldPosition position)
    {
        const auto x = TransportCoordinateDelta(layout.anchor.position.x, position.x);
        const auto z = TransportCoordinateDelta(layout.anchor.position.z, position.z);
        return Key{ static_cast<std::int64_t>(std::floor((x + layout.cellMeters / 2) / layout.cellMeters)),
            static_cast<std::int64_t>(std::floor((z + layout.cellMeters / 2) / layout.cellMeters)) };
    };
    std::set<Key> visited;
    std::queue<Key> pendingCells;
    if (cells.count({ 0, 0 })) { visited.insert({ 0, 0 }); pendingCells.push({ 0, 0 }); }
    constexpr int directions[4][2] = { { -1, 0 }, { 0, -1 }, { 0, 1 }, { 1, 0 } };
    while (!pendingCells.empty())
    {
        const auto current = pendingCells.front(); pendingCells.pop();
        for (const auto& d : directions)
        {
            const Key next = { current.first + d[0], current.second + d[1] };
            if (cells.count(next) && visited.insert(next).second) pendingCells.push(next);
        }
    }
    if (visited.size() != cells.size()) issues.push_back("Disconnected city footprint.");
    double area = 0.0;
    int outerRings = 0;
    std::set<Key> vertices;
    for (const auto& ring : layout.boundary)
    {
        if (ring.size() < 4) { issues.push_back("Invalid boundary ring."); continue; }
        double signedArea = 0.0;
        for (std::size_t i = 0; i < ring.size(); ++i)
        {
            const auto a = ring[i], b = ring[(i + 1) % ring.size()];
            const auto dx = TransportCoordinateDelta(a.x, b.x);
            const auto dz = TransportCoordinateDelta(a.z, b.z);
            if (!vertices.insert(key(a)).second || (dx != 0.0 && dz != 0.0)
                || std::fabs(dx) + std::fabs(dz) != layout.cellMeters)
                issues.push_back("Boundary crossing, duplicate vertex or broken edge.");
            const auto ax = TransportCoordinateDelta(layout.anchor.position.x, a.x);
            const auto az = TransportCoordinateDelta(layout.anchor.position.z, a.z);
            const auto bx = TransportCoordinateDelta(layout.anchor.position.x, b.x);
            const auto bz = TransportCoordinateDelta(layout.anchor.position.z, b.z);
            signedArea += ax * bz - bx * az;
        }
        if (signedArea > 0.0) ++outerRings;
        if (signedArea == 0.0) issues.push_back("Zero-area boundary.");
        area += signedArea * 0.5;
    }
    const double expectedArea = static_cast<double>(cells.size()) * layout.cellMeters * layout.cellMeters;
    if (outerRings != 1 || area != expectedArea) issues.push_back("Boundary area does not match footprint.");
    std::map<std::uint64_t, WorldPosition> nodes;
    std::map<Key, std::uint64_t> positionIds;
    for (const auto& node : layout.roadNodes)
        if (!nodes.emplace(node.id, node.position).second
            || !positionIds.emplace(key(node.position), node.id).second)
            issues.push_back("Duplicate road node or unmerged junction.");
    std::map<std::uint64_t, std::set<std::uint64_t>> graph;
    std::set<std::uint64_t> edgeIds;
    std::set<std::pair<std::uint64_t, std::uint64_t>> pairs;
    for (const auto& edge : layout.roads)
    {
        const auto pair = std::minmax(edge.a, edge.b);
        if (edge.a == edge.b || !nodes.count(edge.a) || !nodes.count(edge.b)
            || !edgeIds.insert(edge.id).second || !pairs.emplace(pair.first, pair.second).second)
        { issues.push_back("Invalid or duplicate road edge."); continue; }
        graph[edge.a].insert(edge.b); graph[edge.b].insert(edge.a);
        const auto a = nodes.at(edge.a), b = nodes.at(edge.b);
        for (int probe = 1; probe <= 3; ++probe)
        {
            WorldPosition point;
            if (!TryMove(a, static_cast<std::int64_t>(std::llround(TransportCoordinateDelta(a.x, b.x) * probe / 4.0)),
                static_cast<std::int64_t>(std::llround(TransportCoordinateDelta(a.z, b.z) * probe / 4.0)), point)
                || !cells.count(cellAt(point))) issues.push_back("Road leaves city footprint.");
        }
    }
    std::set<std::uint64_t> reachable;
    std::queue<std::uint64_t> pending;
    const auto root = positionIds.find(key(layout.anchor.position));
    if (root != positionIds.end()) { reachable.insert(root->second); pending.push(root->second); }
    while (!pending.empty())
    {
        const auto current = pending.front(); pending.pop();
        for (const auto next : graph[current]) if (reachable.insert(next).second) pending.push(next);
    }
    std::set<std::uint64_t> centerIds, gatewayIds;
    int downtowns = 0;
    for (const auto& center : layout.centers)
    {
        if (center.type == UrbanCenterType::Downtown)
        {
            ++downtowns;
            if (key(center.position) != key(layout.anchor.position))
                issues.push_back("Downtown does not match the city anchor.");
        }
        const auto node = positionIds.find(key(center.position));
        if (!centerIds.insert(center.id).second
            || Key{ center.cell.x, center.cell.z } != cellAt(center.position)
            || !cells.count(cellAt(center.position))
            || node == positionIds.end() || !reachable.count(node->second))
            issues.push_back("Unreachable, duplicate or exterior urban center.");
    }
    if (downtowns != 1) issues.push_back("Missing or duplicated downtown.");
    if (reachable.size() != nodes.size()) issues.push_back("Disconnected road graph.");
    for (const auto& gateway : layout.gateways)
    {
        bool onBoundary = false;
        for (const auto& ring : layout.boundary)
            for (std::size_t i = 0; i < ring.size(); ++i)
            {
                const auto a = ring[i], b = ring[(i + 1) % ring.size()];
                const auto p = gateway.position;
                onBoundary |= (a.x == b.x && p.x == a.x
                    && p.z >= (std::min)(a.z, b.z) && p.z <= (std::max)(a.z, b.z))
                    || (a.z == b.z && p.z == a.z
                        && p.x >= (std::min)(a.x, b.x) && p.x <= (std::max)(a.x, b.x));
            }
        if (!onBoundary) issues.push_back("Gateway does not meet the city boundary.");
        if (!gatewayIds.insert(gateway.id).second || !nodes.count(gateway.roadNode)
            || key(nodes.at(gateway.roadNode)) != key(gateway.position)
            || !reachable.count(gateway.roadNode)) issues.push_back("Invalid or unreachable city gateway.");
    }
    std::map<std::uint64_t, const UrbanDistrict*> districts;
    std::map<std::uint64_t, std::set<Key>> districtCells;
    for (const auto& district : layout.districts)
    {
        if (district.id == 0 || !districts.emplace(district.id, &district).second
            || district.type > DistrictType::Government)
            issues.push_back("Invalid or duplicate district.");
        const float values[] = { district.density, district.wealth, district.crime,
            district.pollution, district.pedestrianDemand, district.vehicleDemand };
        for (const float value : values)
            if (!std::isfinite(value) || value < 0.0f || value > 1.0f)
                issues.push_back("Invalid district profile.");
        if (district.type == DistrictType::Corporate && district.wealth < 0.75f)
            issues.push_back("Corporate district must be wealthy.");
        if (district.center != 0 && !centerIds.count(district.center))
            issues.push_back("District references an unknown center.");
    }
    for (const auto& cell : layout.cells)
    {
        if (!districts.count(cell.district)) issues.push_back("Unassigned or unknown cell district.");
        districtCells[cell.district].emplace(cell.coordinate.x, cell.coordinate.z);
    }
    for (const auto& district : layout.districts)
    {
        const auto& owned = districtCells[district.id];
        const Key seed = { district.seedCell.x, district.seedCell.z };
        std::set<Key> connected;
        std::queue<Key> queue;
        if (owned.count(seed)) { connected.insert(seed); queue.push(seed); }
        while (!queue.empty())
        {
            const auto current = queue.front(); queue.pop();
            for (const auto& d : directions)
            {
                const Key next = { current.first + d[0], current.second + d[1] };
                if (owned.count(next) && connected.insert(next).second) queue.push(next);
            }
        }
        if (owned.empty() || district.cellCount != owned.size() || connected.size() != owned.size())
            issues.push_back("Empty, disconnected district or incorrect cell count/seed.");
        if (district.coreSpan < 1 || district.coreSpan > 3
            || district.coreCell.x < -48 || district.coreCell.x > 48
            || district.coreCell.z < -48 || district.coreCell.z > 48)
            issues.push_back("Invalid protected district core.");
        else
        {
            const auto core = district.coreCell;
            if (district.seedCell.x < core.x || district.seedCell.x >= core.x + district.coreSpan
                || district.seedCell.z < core.z || district.seedCell.z >= core.z + district.coreSpan)
                issues.push_back("District seed is outside its protected core.");
            for (int z = 0; z < district.coreSpan; ++z) for (int x = 0; x < district.coreSpan; ++x)
                if (!owned.count({ core.x + x, core.z + z }))
                    issues.push_back("District core was lost to another district or leaves land.");
        }
        if (district.center != 0)
            for (const auto& center : layout.centers)
                if (center.id == district.center)
                {
                    if (Key{ center.cell.x, center.cell.z } != seed)
                        issues.push_back("District seed does not match its center.");
                    const DistrictType expected[] = { DistrictType::Downtown, DistrictType::Logistics,
                        DistrictType::Corporate, DistrictType::Industrial, DistrictType::Commercial,
                        DistrictType::Entertainment };
                    const auto type = static_cast<std::size_t>(center.type);
                    if (type >= sizeof(expected) / sizeof(expected[0]) || district.type != expected[type])
                        issues.push_back("District use does not match its center.");
                }
    }
    for (const auto& center : layout.centers)
    {
        int owners = 0;
        for (const auto& district : layout.districts) owners += district.center == center.id;
        if (owners != 1) issues.push_back("Center must own exactly one district.");
    }
    const auto blockIssues = AuditCityBlocks(layout);
    issues.insert(issues.end(), blockIssues.begin(), blockIssues.end());
    const auto lotIssues = AuditCityLots(layout);
    issues.insert(issues.end(), lotIssues.begin(), lotIssues.end());
    const auto buildingIssues = AuditCityBuildings(layout);
    issues.insert(issues.end(), buildingIssues.begin(), buildingIssues.end());
    const auto spaceIssues = AuditCityPublicSpaces(layout);
    issues.insert(issues.end(), spaceIssues.begin(), spaceIssues.end());
    const auto accessIssues = AuditCityAccess(layout);
    issues.insert(issues.end(), accessIssues.begin(), accessIssues.end());
    return issues;
}
}
