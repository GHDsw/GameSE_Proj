#include "CityLots.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <tuple>

namespace world
{
namespace
{
constexpr int kMinimumLotSide = 12;
constexpr int kSidewalkMeters = 2;
using Point = std::pair<int, int>;
struct Rect
{
    int x0, z0, x1, z1;
};
auto Key(const Rect& r) { return std::make_tuple(r.x0, r.z0, r.x1, r.z1); }
bool Positive(const Rect& r) { return r.x0 < r.x1 && r.z0 < r.z1; }
bool Overlap(const Rect& a, const Rect& b)
{ return a.x0 < b.x1 && b.x0 < a.x1 && a.z0 < b.z1 && b.z0 < a.z1; }

void Subtract(const Rect& a, const Rect& b, std::vector<Rect>& output)
{
    if (!Overlap(a, b)) { output.push_back(a); return; }
    const int x0 = (std::max)(a.x0, b.x0), x1 = (std::min)(a.x1, b.x1);
    const int z0 = (std::max)(a.z0, b.z0), z1 = (std::min)(a.z1, b.z1);
    const Rect pieces[] = { { a.x0, a.z0, x0, a.z1 }, { x1, a.z0, a.x1, a.z1 },
        { x0, a.z0, x1, z0 }, { x0, z1, x1, a.z1 } };
    for (const auto& piece : pieces) if (Positive(piece)) output.push_back(piece);
}

void MergeFreeRectangles(std::vector<Rect>& rectangles)
{
    bool changed = true;
    while (changed)
    {
        changed = false;
        std::sort(rectangles.begin(), rectangles.end(), [](const Rect& a, const Rect& b) { return Key(a) < Key(b); });
        for (std::size_t i = 0; i < rectangles.size() && !changed; ++i)
            for (std::size_t j = i + 1; j < rectangles.size(); ++j)
            {
                auto& a = rectangles[i];
                const auto b = rectangles[j];
                const bool horizontal = a.z0 == b.z0 && a.z1 == b.z1 && (a.x1 == b.x0 || b.x1 == a.x0);
                const bool vertical = a.x0 == b.x0 && a.x1 == b.x1 && (a.z1 == b.z0 || b.z1 == a.z0);
                if (!horizontal && !vertical) continue;
                a = { (std::min)(a.x0, b.x0), (std::min)(a.z0, b.z0),
                    (std::max)(a.x1, b.x1), (std::max)(a.z1, b.z1) };
                rectangles.erase(rectangles.begin() + static_cast<std::ptrdiff_t>(j));
                changed = true; break;
            }
    }
}

struct Boundary
{
    Point a, b;
    int setback;
    std::uint64_t road;
};

bool Local(WorldPosition origin, WorldPosition position, Point& point)
{
    const double x = TransportCoordinateDelta(origin.x, position.x);
    const double z = TransportCoordinateDelta(origin.z, position.z);
    // Keeps all clipping arithmetic bounded even when auditing corrupt data.
    if (x < -65536.0 || x > 65536.0 || z < -65536.0 || z > 65536.0) return false;
    point = { static_cast<int>(x), static_cast<int>(z) };
    return true;
}

bool Inside(const std::vector<Boundary>& edges, double x, double z)
{
    bool inside = false;
    for (const auto& edge : edges)
    {
        const auto a = edge.a, b = edge.b;
        if ((a.second > z) != (b.second > z)
            && x < (b.first - a.first) * (z - a.second) / (b.second - a.second) + a.first)
            inside = !inside;
    }
    return inside;
}

bool Boundaries(const CityLayout& layout, const CityBlock& block, std::vector<Boundary>& edges)
{
    if (block.boundaryNodes.size() < 4 || block.frontageRoads.size() != block.boundaryNodes.size()) return false;
    std::map<std::uint64_t, WorldPosition> nodes;
    std::map<std::uint64_t, const UrbanRoadEdge*> roads;
    for (const auto& node : layout.roadNodes) nodes.emplace(node.id, node.position);
    for (const auto& road : layout.roads) roads.emplace(road.id, &road);
    std::int64_t twiceArea = 0;
    for (std::size_t i = 0; i < block.boundaryNodes.size(); ++i)
    {
        const auto a = nodes.find(block.boundaryNodes[i]);
        const auto b = nodes.find(block.boundaryNodes[(i + 1) % block.boundaryNodes.size()]);
        const auto road = roads.find(block.frontageRoads[i]);
        Boundary edge;
        if (a == nodes.end() || b == nodes.end() || road == roads.end()
            || !Local(layout.anchor.position, a->second, edge.a)
            || !Local(layout.anchor.position, b->second, edge.b)
            || (edge.a.first == edge.b.first) == (edge.a.second == edge.b.second)) return false;
        const auto& r = *road->second;
        if (r.roadClass > UrbanRoadClass::Alley
            || !((r.a == a->first && r.b == b->first) || (r.b == a->first && r.a == b->first))) return false;
        edge.road = r.id;
        edge.setback = static_cast<int>((UrbanRoadWidthMeters(r.roadClass) + 1) / 2) + kSidewalkMeters;
        twiceArea += static_cast<std::int64_t>(edge.a.first) * edge.b.second
            - static_cast<std::int64_t>(edge.b.first) * edge.a.second;
        edges.push_back(edge);
    }
    return twiceArea > 0;
}

std::vector<Rect> Buildable(const std::vector<Boundary>& edges)
{
    std::set<int> xs, zs;
    std::vector<Rect> exclusions;
    for (const auto& edge : edges)
    {
        const int x0 = (std::min)(edge.a.first, edge.b.first);
        const int x1 = (std::max)(edge.a.first, edge.b.first);
        const int z0 = (std::min)(edge.a.second, edge.b.second);
        const int z1 = (std::max)(edge.a.second, edge.b.second);
        // Axis-aligned clearance boxes are deliberately conservative at
        // corners: no diagonal sliver can encroach on a road or sidewalk.
        exclusions.push_back({ x0 - edge.setback, z0 - edge.setback,
            x1 + edge.setback, z1 + edge.setback });
        for (const int x : { x0, x1, x0 - edge.setback, x1 + edge.setback }) xs.insert(x);
        for (const int z : { z0, z1, z0 - edge.setback, z1 + edge.setback }) zs.insert(z);
    }
    const std::vector<int> xCuts(xs.begin(), xs.end()), zCuts(zs.begin(), zs.end());
    std::vector<Rect> result;
    // Horizontal runs followed by vertical merging produce disjoint rectangles
    // for concave orthogonal blocks; no convex-hull approximation is used.
    for (std::size_t z = 1; z < zCuts.size(); ++z)
    {
        std::vector<Rect> row;
        for (std::size_t x = 1; x < xCuts.size(); ++x)
        {
            Rect cell = { xCuts[x - 1], zCuts[z - 1], xCuts[x], zCuts[z] };
            if (!Inside(edges, (cell.x0 + cell.x1) * 0.5, (cell.z0 + cell.z1) * 0.5)) continue;
            bool excluded = false;
            for (const auto& box : exclusions) excluded |= Overlap(cell, box);
            if (excluded) continue;
            if (!row.empty() && row.back().x1 == cell.x0) row.back().x1 = cell.x1;
            else row.push_back(cell);
        }
        for (const auto& run : row)
        {
            auto previous = std::find_if(result.begin(), result.end(), [&](const Rect& r)
                { return r.x0 == run.x0 && r.x1 == run.x1 && r.z1 == run.z0; });
            if (previous != result.end()) previous->z1 = run.z1;
            else result.push_back(run);
        }
    }
    std::sort(result.begin(), result.end(), [](const Rect& a, const Rect& b) { return Key(a) < Key(b); });
    return result;
}

bool WorldRect(WorldPosition origin, const Rect& r, CityRectangle& result)
{ return TryMove(origin, r.x0, r.z0, result.minimum) && TryMove(origin, r.x1, r.z1, result.maximum); }
bool LocalRect(WorldPosition origin, const CityRectangle& r, Rect& result)
{
    Point a, b;
    if (!Local(origin, r.minimum, a) || !Local(origin, r.maximum, b)) return false;
    result = { a.first, a.second, b.first, b.second };
    return Positive(result);
}

bool Fronts(const Rect& r, const Boundary& edge)
{
    if (edge.b.first > edge.a.first) return r.z0 == edge.a.second + edge.setback;
    if (edge.b.first < edge.a.first) return r.z1 == edge.a.second - edge.setback;
    if (edge.b.second > edge.a.second) return r.x1 == edge.a.first - edge.setback;
    return r.x0 == edge.a.first + edge.setback;
}

Point Entrance(const Rect& r, const Boundary& edge)
{
    if (edge.b.first > edge.a.first) return { r.x0 + (r.x1 - r.x0) / 2, r.z0 };
    if (edge.b.first < edge.a.first) return { r.x0 + (r.x1 - r.x0) / 2, r.z1 };
    if (edge.b.second > edge.a.second) return { r.x1, r.z0 + (r.z1 - r.z0) / 2 };
    return { r.x0, r.z0 + (r.z1 - r.z0) / 2 };
}

std::pair<int, int> LotDimensions(DistrictType type)
{
    switch (type)
    {
    case DistrictType::Industrial:
    case DistrictType::Logistics: return { 96, 160 };
    case DistrictType::Corporate: return { 64, 120 };
    case DistrictType::Government: return { 64, 100 };
    case DistrictType::ResidentialHigh: return { 40, 60 };
    case DistrictType::Slum: return { 20, 35 };
    default: return { 28, 50 };
    }
}
}

bool TryGenerateCityLots(CityLayout& layout, std::uint64_t seed)
{
    std::map<std::uint64_t, DistrictType> districts;
    for (const auto& district : layout.districts)
        if (district.id == 0 || district.type > DistrictType::Government
            || !districts.emplace(district.id, district.type).second) return false;
    layout.lots.clear();
    layout.buildings.clear();
    layout.publicSpaces.clear();
    for (auto& block : layout.blocks)
    {
        std::vector<Boundary> edges;
        if (!districts.count(block.district) || !Boundaries(layout, block, edges)) return false;
        const auto areas = Buildable(edges);
        block.buildableAreas.clear();
        for (const auto& area : areas)
        {
            CityRectangle bounds;
            if (!WorldRect(layout.anchor.position, area, bounds)) return false;
            block.buildableAreas.push_back(bounds);
        }
        auto available = areas;
        const auto dimensions = LotDimensions(districts.at(block.district));
        std::sort(edges.begin(), edges.end(), [](const Boundary& a, const Boundary& b) { return a.road < b.road; });
        for (const auto& edge : edges)
        {
            // Snapshot: each accepted parcel is subtracted from the live free
            // set, so adjacent frontages never claim the same corner twice.
            const auto candidates = available;
            const bool horizontal = edge.a.second == edge.b.second;
            for (const auto& free : candidates)
            {
                if (!Fronts(free, edge)) continue;
                const int start = (std::max)(horizontal ? free.x0 : free.z0,
                    horizontal ? (std::min)(edge.a.first, edge.b.first) : (std::min)(edge.a.second, edge.b.second));
                const int end = (std::min)(horizontal ? free.x1 : free.z1,
                    horizontal ? (std::max)(edge.a.first, edge.b.first) : (std::max)(edge.a.second, edge.b.second));
                const int count = (end - start) / dimensions.first;
                const int divisions = (std::max)(1, count);
                for (int part = 0; part < divisions; ++part)
                {
                    const int a = start + (end - start) * part / divisions;
                    const int b = start + (end - start) * (part + 1) / divisions;
                    Rect lot = free;
                    if (horizontal) { lot.x0 = a; lot.x1 = b; }
                    else { lot.z0 = a; lot.z1 = b; }
                    if (edge.b.first > edge.a.first) lot.z1 = (std::min)(lot.z1, lot.z0 + dimensions.second);
                    else if (edge.b.first < edge.a.first) lot.z0 = (std::max)(lot.z0, lot.z1 - dimensions.second);
                    else if (edge.b.second > edge.a.second) lot.x0 = (std::max)(lot.x0, lot.x1 - dimensions.second);
                    else lot.x1 = (std::min)(lot.x1, lot.x0 + dimensions.second);
                    if (lot.x1 - lot.x0 < kMinimumLotSide || lot.z1 - lot.z0 < kMinimumLotSide) continue;
                    CityLot parcel;
                    parcel.block = block.id; parcel.district = block.district; parcel.frontageRoad = edge.road;
                    parcel.id = StableId(Mix64(seed ^ block.id), SeedCategory::CityLayout,
                        { lot.x0, lot.z0 }, Mix64(edge.road), kCityLayoutGeneratorVersion);
                    const auto entrance = Entrance(lot, edge);
                    const Point access = horizontal ? Point{ entrance.first, edge.a.second }
                        : Point{ edge.a.first, entrance.second };
                    if (!WorldRect(layout.anchor.position, lot, parcel.bounds)
                        || !TryMove(layout.anchor.position, entrance.first, entrance.second, parcel.entrance)
                        || !TryMove(layout.anchor.position, access.first, access.second, parcel.roadAccess)) return false;
                    layout.lots.push_back(parcel);
                    std::vector<Rect> remaining;
                    for (const auto& area : available) Subtract(area, lot, remaining);
                    available = std::move(remaining);
                }
            }
            MergeFreeRectangles(available);
        }
    }
    std::sort(layout.lots.begin(), layout.lots.end(), [](const CityLot& a, const CityLot& b) { return a.id < b.id; });
    return true;
}

std::vector<std::string> AuditCityLots(const CityLayout& layout)
{
    std::vector<std::string> issues;
    std::map<std::uint64_t, const CityBlock*> blocks;
    std::map<std::uint64_t, std::vector<Boundary>> boundaries;
    std::map<std::uint64_t, std::vector<Rect>> usable;
    for (const auto& block : layout.blocks)
    {
        blocks.emplace(block.id, &block);
        auto& edges = boundaries[block.id];
        if (!Boundaries(layout, block, edges)) { issues.push_back("Invalid parcel block boundary."); continue; }
        const auto expected = Buildable(edges);
        auto& areas = usable[block.id];
        for (const auto& bounds : block.buildableAreas)
        {
            Rect r;
            if (!LocalRect(layout.anchor.position, bounds, r)) issues.push_back("Invalid buildable rectangle.");
            else areas.push_back(r);
        }
        std::sort(areas.begin(), areas.end(), [](const Rect& a, const Rect& b) { return Key(a) < Key(b); });
        bool same = areas.size() == expected.size();
        if (same) for (std::size_t i = 0; i < areas.size(); ++i) same &= Key(areas[i]) == Key(expected[i]);
        if (!same) issues.push_back("Buildable area violates road/sidewalk setbacks.");
    }
    std::set<std::uint64_t> ids;
    std::map<std::uint64_t, std::vector<Rect>> occupied;
    for (const auto& lot : layout.lots)
    {
        const auto parent = blocks.find(lot.block);
        Rect r = {};
        if (lot.id == 0 || !ids.insert(lot.id).second || parent == blocks.end()
            || lot.district != parent->second->district || !LocalRect(layout.anchor.position, lot.bounds, r))
        { issues.push_back("Invalid lot identity, parent, district or bounds."); continue; }
        if (r.x1 - r.x0 < kMinimumLotSide || r.z1 - r.z0 < kMinimumLotSide)
            issues.push_back("Undersized parcel.");
        std::vector<Rect> uncovered = { r };
        for (const auto& area : usable[lot.block])
        {
            std::vector<Rect> remaining;
            for (const auto& piece : uncovered) Subtract(piece, area, remaining);
            uncovered = std::move(remaining);
        }
        if (!uncovered.empty()) issues.push_back("Parcel leaves buildable area.");
        for (const auto& other : occupied[lot.block])
            if (Overlap(r, other)) issues.push_back("Overlapping parcels.");
        occupied[lot.block].push_back(r);
        bool frontage = false;
        for (const auto& edge : boundaries[lot.block])
        {
            if (edge.road != lot.frontageRoad || !Fronts(r, edge)) continue;
            const bool horizontal = edge.a.second == edge.b.second;
            const int start = horizontal ? r.x0 : r.z0, end = horizontal ? r.x1 : r.z1;
            const int edgeStart = horizontal ? (std::min)(edge.a.first, edge.b.first) : (std::min)(edge.a.second, edge.b.second);
            const int edgeEnd = horizontal ? (std::max)(edge.a.first, edge.b.first) : (std::max)(edge.a.second, edge.b.second);
            const auto entrance = Entrance(r, edge);
            WorldPosition expectedEntrance, expectedAccess;
            frontage = start >= edgeStart && end <= edgeEnd
                && TryMove(layout.anchor.position, entrance.first, entrance.second, expectedEntrance)
                && TryMove(layout.anchor.position, horizontal ? entrance.first : edge.a.first,
                    horizontal ? edge.a.second : entrance.second, expectedAccess)
                && expectedEntrance.x == lot.entrance.x && expectedEntrance.z == lot.entrance.z
                && expectedAccess.x == lot.roadAccess.x && expectedAccess.z == lot.roadAccess.z;
        }
        if (!frontage) issues.push_back("Parcel lacks valid road frontage/entrance/access.");
    }
    return issues;
}
}
