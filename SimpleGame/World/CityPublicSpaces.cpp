#include "CityPublicSpaces.h"

#include <algorithm>
#include <map>
#include <set>

namespace world
{
namespace
{
bool Rich(DistrictType t) { return t == DistrictType::Corporate || t == DistrictType::ResidentialHigh; }
bool Poor(DistrictType t) { return t == DistrictType::ResidentialLow || t == DistrictType::Slum; }
bool Positive(const CityRectangle& r) { return r.minimum.x < r.maximum.x && r.minimum.z < r.maximum.z; }
bool Overlap(const CityRectangle& a, const CityRectangle& b)
{ return a.minimum.x < b.maximum.x && b.minimum.x < a.maximum.x
    && a.minimum.z < b.maximum.z && b.minimum.z < a.maximum.z; }
bool Contains(const CityRectangle& a, const CityRectangle& b)
{ return a.minimum.x <= b.minimum.x && a.minimum.z <= b.minimum.z
    && a.maximum.x >= b.maximum.x && a.maximum.z >= b.maximum.z; }
double Area(const CityRectangle& r)
{ return TransportCoordinateDelta(r.minimum.x, r.maximum.x) * TransportCoordinateDelta(r.minimum.z, r.maximum.z); }

struct Edge { WorldPosition a, b; std::uint64_t id; std::int64_t margin; };
bool Connect(const CityRectangle& r, const Edge& edge, WorldPosition& entrance, WorldPosition& access)
{
    const auto dx = TransportCoordinateDelta(edge.a.x, edge.b.x);
    const auto dz = TransportCoordinateDelta(edge.a.z, edge.b.z);
    const auto w = TransportCoordinateDelta(r.minimum.x, r.maximum.x);
    const auto d = TransportCoordinateDelta(r.minimum.z, r.maximum.z);
    if (w <= 0.0 || d <= 0.0 || w > 131072.0 || d > 131072.0) return false;
    const auto width = static_cast<std::int64_t>(w), depth = static_cast<std::int64_t>(d);
    if (!TryMove(r.minimum, width / 2, depth / 2, entrance)) return false;
    if (dx != 0.0 && dz == 0.0)
    {
        if (r.minimum.x < (std::min)(edge.a.x, edge.b.x) || r.maximum.x > (std::max)(edge.a.x, edge.b.x)) return false;
        entrance.z = dx > 0.0 ? r.minimum.z : r.maximum.z;
        if (TransportCoordinateDelta(edge.a.z, entrance.z) != (dx > 0.0 ? edge.margin : -edge.margin)) return false;
        access = { entrance.x, edge.a.z }; return true;
    }
    if (dz != 0.0 && dx == 0.0)
    {
        if (r.minimum.z < (std::min)(edge.a.z, edge.b.z) || r.maximum.z > (std::max)(edge.a.z, edge.b.z)) return false;
        entrance.x = dz > 0.0 ? r.maximum.x : r.minimum.x;
        if (TransportCoordinateDelta(edge.a.x, entrance.x) != (dz > 0.0 ? -edge.margin : edge.margin)) return false;
        access = { edge.a.x, entrance.z }; return true;
    }
    return false;
}

std::vector<Edge> Edges(const CityLayout& layout, const CityBlock& block)
{
    std::vector<Edge> result;
    std::map<std::uint64_t, WorldPosition> nodes;
    std::map<std::uint64_t, UrbanRoadClass> roads;
    for (const auto& node : layout.roadNodes) nodes.emplace(node.id, node.position);
    for (const auto& road : layout.roads) roads.emplace(road.id, road.roadClass);
    if (block.boundaryNodes.size() != block.frontageRoads.size()) return result;
    for (std::size_t i = 0; i < block.boundaryNodes.size(); ++i)
    {
        const auto a = nodes.find(block.boundaryNodes[i]), b = nodes.find(block.boundaryNodes[(i + 1) % block.boundaryNodes.size()]);
        const auto road = roads.find(block.frontageRoads[i]);
        if (a == nodes.end() || b == nodes.end() || road == roads.end()) continue;
        result.push_back({ a->second, b->second, road->first, (UrbanRoadWidthMeters(road->second) + 1) / 2 + 2 });
    }
    return result;
}
}

bool TryGenerateCityPublicSpaces(CityLayout& layout, std::uint64_t seed)
{
    std::map<std::uint64_t, DistrictType> districts;
    for (const auto& district : layout.districts)
        if (!districts.emplace(district.id, district.type).second) return false;
    int initialRich = 0, initialPoor = 0, initialCorporate = 0;
    for (auto& lot : layout.lots)
    {
        if (!districts.count(lot.district)) return false;
        lot.publicSpace = 0;
        initialRich += Rich(districts.at(lot.district)); initialPoor += Poor(districts.at(lot.district));
        initialCorporate += districts.at(lot.district) == DistrictType::Corporate;
    }
    layout.publicSpaces.clear(); layout.buildings.clear();
    const bool city = layout.anchor.type >= SettlementType::City;
    const int minimumRich = (std::min)(initialRich, city ? 3 : 2);
    const int minimumPoor = (std::min)(initialPoor, 2);
    const int minimumCorporate = city ? (std::min)(initialCorporate, 1) : 0;
    const auto minimumTotal = (std::min)(layout.lots.size(), static_cast<std::size_t>(city ? 8 : 7));
    const auto preservesServices = [&](const CityRectangle& bounds)
    {
        int rich = 0, poor = 0, corporate = 0;
        std::size_t total = 0;
        for (const auto& lot : layout.lots)
            if (lot.publicSpace == 0 && !Overlap(bounds, lot.bounds))
            {
                ++total; rich += Rich(districts.at(lot.district)); poor += Poor(districts.at(lot.district));
                corporate += districts.at(lot.district) == DistrictType::Corporate;
            }
        return total >= minimumTotal && rich >= minimumRich && poor >= minimumPoor && corporate >= minimumCorporate;
    };
    // Large rich park, modest poor park, then a government/downtown civic plaza.
    for (int role = 0; role < 3; ++role)
    {
        CityPublicSpace best;
        double score = -1.0;
        const int minimumSide = role == 0 ? 96 : (role == 1 ? 24 : 32);
        for (const auto& block : layout.blocks)
        {
            if (!districts.count(block.district)) return false;
            const auto type = districts.at(block.district);
            if ((role == 0 && !Rich(type)) || (role == 1 && !Poor(type))
                || (role == 2 && type != DistrictType::Government && type != DistrictType::Downtown)) continue;
            for (const auto& edge : Edges(layout, block))
                for (const auto& area : block.buildableAreas) for (int tier = 0; tier < 3; ++tier)
                {
                    constexpr int widths[3][3] = { { 192, 144, 96 }, { 48, 32, 24 }, { 64, 48, 32 } };
                    constexpr int depths[3][3] = { { 160, 128, 96 }, { 40, 28, 24 }, { 64, 48, 32 } };
                    const int targetWidth = widths[role][tier], targetDepth = depths[role][tier];
                    if (!Positive(area)) continue;
                    const bool horizontal = edge.a.z == edge.b.z;
                    const auto start = horizontal ? (std::max)(area.minimum.x, (std::min)(edge.a.x, edge.b.x))
                        : (std::max)(area.minimum.z, (std::min)(edge.a.z, edge.b.z));
                    const auto end = horizontal ? (std::min)(area.maximum.x, (std::max)(edge.a.x, edge.b.x))
                        : (std::min)(area.maximum.z, (std::max)(edge.a.z, edge.b.z));
                    const double length = TransportCoordinateDelta(start, end);
                    if (length < minimumSide) continue;
                    const auto width = static_cast<std::int64_t>((std::min)(length, static_cast<double>(targetWidth)));
                    const auto normalDepth = static_cast<std::int64_t>((std::min)(static_cast<double>(targetDepth),
                        horizontal ? TransportCoordinateDelta(area.minimum.z, area.maximum.z)
                            : TransportCoordinateDelta(area.minimum.x, area.maximum.x)));
                    CityRectangle bounds = area;
                    WorldPosition offset;
                    if (!TryMove(horizontal ? WorldPosition{ start, area.minimum.z } : WorldPosition{ area.minimum.x, start },
                        horizontal ? static_cast<std::int64_t>((length - width) / 2) : 0,
                        horizontal ? 0 : static_cast<std::int64_t>((length - width) / 2), offset)) return false;
                    if (horizontal)
                    {
                        bounds.minimum.x = offset.x;
                        if (!TryAdd(offset.x, width, bounds.maximum.x)) return false;
                        if (edge.b.x > edge.a.x)
                            { if (!TryAdd(bounds.minimum.z, normalDepth, offset.z)) return false; bounds.maximum.z = offset.z; }
                        else { if (!TryAdd(bounds.maximum.z, -normalDepth, offset.z)) return false; bounds.minimum.z = offset.z; }
                    }
                    else
                    {
                        bounds.minimum.z = offset.z;
                        if (!TryAdd(offset.z, width, bounds.maximum.z)) return false;
                        if (edge.b.z > edge.a.z)
                            { if (!TryAdd(bounds.maximum.x, -normalDepth, offset.x)) return false; bounds.minimum.x = offset.x; }
                        else { if (!TryAdd(bounds.minimum.x, normalDepth, offset.x)) return false; bounds.maximum.x = offset.x; }
                    }
                    if (TransportCoordinateDelta(bounds.minimum.x, bounds.maximum.x) < minimumSide
                        || TransportCoordinateDelta(bounds.minimum.z, bounds.maximum.z) < minimumSide) continue;
                    bool conflict = false;
                    for (const auto& space : layout.publicSpaces) conflict |= Overlap(space.bounds, bounds);
                    for (const auto& lot : layout.lots)
                        conflict |= lot.publicSpace != 0 && Overlap(lot.bounds, bounds);
                    CityPublicSpace candidate;
                    if (conflict || !Connect(bounds, edge, candidate.entrance, candidate.roadAccess)
                        || !preservesServices(bounds)) continue;
                    candidate.bounds = bounds; candidate.block = block.id; candidate.district = block.district;
                    candidate.type = role == 2 ? PublicSpaceType::Plaza : PublicSpaceType::Park;
                    candidate.frontageRoad = edge.id;
                    candidate.id = StableId(Mix64(seed ^ block.id), SeedCategory::CityLayout,
                        { static_cast<std::int64_t>(TransportCoordinateDelta(layout.anchor.position.x, bounds.minimum.x)),
                          static_cast<std::int64_t>(TransportCoordinateDelta(layout.anchor.position.z, bounds.minimum.z)) },
                        Mix64(edge.id) ^ (120 + role), kCityLayoutGeneratorVersion);
                    const double priority = Area(bounds) + (role == 0 && type == DistrictType::ResidentialHigh ? 1.0e6 : 0.0)
                        + (role == 2 && type == DistrictType::Government ? 1.0e6 : 0.0);
                    if (priority > score || (priority == score && candidate.id < best.id))
                    { best = candidate; score = priority; }
                }
        }
        if (score < 0.0) continue;
        for (auto& lot : layout.lots)
            if (Overlap(lot.bounds, best.bounds)) lot.publicSpace = best.id;
        layout.publicSpaces.push_back(best);
    }
    std::sort(layout.publicSpaces.begin(), layout.publicSpaces.end(),
        [](const CityPublicSpace& a, const CityPublicSpace& b) { return a.id < b.id; });
    return true;
}

std::vector<std::string> AuditCityPublicSpaces(const CityLayout& layout)
{
    std::vector<std::string> issues;
    std::map<std::uint64_t, const CityBlock*> blocks;
    std::map<std::uint64_t, const CityPublicSpace*> spaces;
    std::map<std::uint64_t, DistrictType> districts;
    for (const auto& district : layout.districts) districts.emplace(district.id, district.type);
    for (const auto& block : layout.blocks) blocks.emplace(block.id, &block);
    for (const auto& space : layout.publicSpaces)
    {
        const auto block = blocks.find(space.block);
        if (space.id == 0 || !spaces.emplace(space.id, &space).second || block == blocks.end()
            || space.district != block->second->district || !Positive(space.bounds) || space.type > PublicSpaceType::Plaza)
        { issues.push_back("Invalid public space identity, block, district or bounds."); continue; }
        bool inside = false, access = false;
        for (const auto& area : block->second->buildableAreas) inside |= Contains(area, space.bounds);
        for (const auto& edge : Edges(layout, *block->second))
        {
            WorldPosition entrance, road;
            if (edge.id == space.frontageRoad && Connect(space.bounds, edge, entrance, road))
                access = entrance.x == space.entrance.x && entrance.z == space.entrance.z
                    && road.x == space.roadAccess.x && road.z == space.roadAccess.z;
        }
        if (!inside || !access) issues.push_back("Public space leaves buildable land or lacks road access.");
        const auto type = districts.find(space.district);
        if (type == districts.end()) issues.push_back("Public space references an unknown district.");
        else if (space.type == PublicSpaceType::Park)
        {
            const double width = TransportCoordinateDelta(space.bounds.minimum.x, space.bounds.maximum.x);
            const double depth = TransportCoordinateDelta(space.bounds.minimum.z, space.bounds.maximum.z);
            if ((Rich(type->second) && (width < 96.0 || depth < 96.0))
                || (Poor(type->second) && (width < 24.0 || depth < 24.0 || width > 48.0 || depth > 48.0))
                || (!Rich(type->second) && !Poor(type->second)))
                issues.push_back("Park scale does not match its district.");
        }
        for (const auto& lot : layout.lots)
            if (Overlap(lot.bounds, space.bounds) && lot.publicSpace != space.id)
                issues.push_back("Public space overlaps an unreserved/differently reserved parcel.");
    }
    for (std::size_t i = 0; i < layout.publicSpaces.size(); ++i)
        for (std::size_t j = i + 1; j < layout.publicSpaces.size(); ++j)
            if (Overlap(layout.publicSpaces[i].bounds, layout.publicSpaces[j].bounds))
                issues.push_back("Overlapping public spaces.");
    for (const auto& lot : layout.lots)
        if (lot.publicSpace != 0 && (!spaces.count(lot.publicSpace)
            || lot.block != spaces.at(lot.publicSpace)->block
            || !Overlap(lot.bounds, spaces.at(lot.publicSpace)->bounds)))
            issues.push_back("Orphan public-space parcel reservation.");
    int initialRich = 0, initialPoor = 0, rich = 0, poor = 0, initialCorporate = 0, corporate = 0;
    std::size_t available = 0;
    for (const auto& lot : layout.lots)
        if (districts.count(lot.district))
        {
            initialRich += Rich(districts.at(lot.district)); initialPoor += Poor(districts.at(lot.district));
            initialCorporate += districts.at(lot.district) == DistrictType::Corporate;
            if (lot.publicSpace == 0)
            {
                ++available; rich += Rich(districts.at(lot.district)); poor += Poor(districts.at(lot.district));
                corporate += districts.at(lot.district) == DistrictType::Corporate;
            }
        }
    const bool city = layout.anchor.type >= SettlementType::City;
    if (available < (std::min)(layout.lots.size(), static_cast<std::size_t>(city ? 8 : 7))
        || rich < (std::min)(initialRich, city ? 3 : 2) || poor < (std::min)(initialPoor, 2)
        || (city && corporate < (std::min)(initialCorporate, 1)))
        issues.push_back("Public reservations consume required service land.");
    return issues;
}
}
