#include "CityStreets.h"
#include "CityDesignRules.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <set>
#include <utility>

namespace world
{
namespace
{
using Key = std::pair<int, int>;
using Pair = std::pair<std::uint64_t, std::uint64_t>;
constexpr int kDirections[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };

Pair Ordered(std::uint64_t a, std::uint64_t b)
{ return { (std::min)(a, b), (std::max)(a, b) }; }

struct StreetIndex
{
    std::map<Key, const UrbanCell*> cells;
    std::map<Key, std::uint64_t> nodes;
    std::map<std::uint64_t, Key> coordinates;
    std::map<Pair, std::uint64_t> roads;
    std::map<Key, std::set<Key>> graph;
};

StreetIndex Index(const CityLayout& layout)
{
    StreetIndex index;
    std::map<std::pair<std::int64_t, std::int64_t>, Key> positions;
    for (const auto& cell : layout.cells)
    {
        if (cell.coordinate.x < -48 || cell.coordinate.x > 48
            || cell.coordinate.z < -48 || cell.coordinate.z > 48) continue;
        const Key key = { static_cast<int>(cell.coordinate.x), static_cast<int>(cell.coordinate.z) };
        index.cells.emplace(key, &cell);
        positions.emplace(std::make_pair(cell.position.x, cell.position.z), key);
    }
    for (const auto& node : layout.roadNodes)
    {
        const auto found = positions.find({ node.position.x, node.position.z });
        if (found == positions.end()) continue; // Gateway tails cannot bound a face.
        index.nodes.emplace(found->second, node.id);
        index.coordinates.emplace(node.id, found->second);
    }
    for (const auto& road : layout.roads)
    {
        index.roads.emplace(Ordered(road.a, road.b), road.id);
        const auto a = index.coordinates.find(road.a), b = index.coordinates.find(road.b);
        if (a == index.coordinates.end() || b == index.coordinates.end()) continue;
        if (std::abs(a->second.first - b->second.first)
            + std::abs(a->second.second - b->second.second) != 1) continue;
        index.graph[a->second].insert(b->second);
        index.graph[b->second].insert(a->second);
    }
    return index;
}

bool Inside(const std::vector<Key>& polygon, double x, double z)
{
    bool inside = false;
    for (std::size_t i = 0, j = polygon.size() - 1; i < polygon.size(); j = i++)
    {
        const auto a = polygon[i], b = polygon[j];
        if ((a.second > z) != (b.second > z)
            && x < (b.first - a.first) * (z - a.second) / (b.second - a.second) + a.first)
            inside = !inside;
    }
    return inside;
}

struct Face
{
    std::vector<Key> polygon;
    std::vector<Key> tiles; // Unit squares between four occupied cell centers.
};

bool DescribeFace(const std::vector<Key>& polygon, const StreetIndex& index, Face& result)
{
    if (polygon.size() < 4) return false;
    std::set<Key> unique;
    int twiceArea = 0;
    Key minimum = polygon.front(), maximum = polygon.front();
    for (std::size_t i = 0; i < polygon.size(); ++i)
    {
        const auto a = polygon[i], b = polygon[(i + 1) % polygon.size()];
        if (!unique.insert(a).second || !index.cells.count(a)
            || !index.graph.count(a) || !index.graph.at(a).count(b)) return false;
        twiceArea += a.first * b.second - b.first * a.second;
        minimum.first = (std::min)(minimum.first, a.first);
        minimum.second = (std::min)(minimum.second, a.second);
        maximum.first = (std::max)(maximum.first, a.first);
        maximum.second = (std::max)(maximum.second, a.second);
    }
    if (twiceArea <= 0) return false; // Exterior, zero-area or clockwise walk.
    result.polygon = polygon;
    for (int z = minimum.second; z < maximum.second; ++z)
        for (int x = minimum.first; x < maximum.first; ++x)
            if (Inside(polygon, x + 0.5, z + 0.5))
            {
                for (int dz = 0; dz <= 1; ++dz)
                    for (int dx = 0; dx <= 1; ++dx)
                        if (!index.cells.count({ x + dx, z + dz })) return false;
                result.tiles.emplace_back(x, z);
            }
    return !result.tiles.empty() && 2 * result.tiles.size() == static_cast<std::size_t>(twiceArea);
}

std::vector<Face> ExtractFaces(const StreetIndex& index)
{
    std::vector<Face> faces;
    std::set<std::pair<Key, Key>> visited;
    for (const auto& entry : index.graph)
        for (const auto neighbor : entry.second)
        {
            const std::pair<Key, Key> start = { entry.first, neighbor };
            auto cursor = start;
            if (visited.count(start)) continue;
            std::vector<Key> polygon;
            bool closed = false;
            while (visited.insert(cursor).second)
            {
                polygon.push_back(cursor.first);
                const auto a = cursor.first, b = cursor.second;
                int reverse = 0;
                for (int direction = 0; direction < 4; ++direction)
                    if (b.first + kDirections[direction][0] == a.first
                        && b.second + kDirections[direction][1] == a.second) reverse = direction;
                // Clockwise successor of the incoming reverse direction keeps
                // the face on the left. Each directed edge is visited once.
                for (int turn = 1; turn <= 4; ++turn)
                {
                    const int direction = (reverse + 4 - turn) % 4;
                    const Key next = { b.first + kDirections[direction][0],
                        b.second + kDirections[direction][1] };
                    if (index.graph.at(b).count(next)) { cursor = { b, next }; break; }
                }
                if (cursor == start) { closed = true; break; }
            }
            if (!closed) continue;
            // Canonical rotation: stable even if node IDs or input order change.
            std::rotate(polygon.begin(), std::min_element(polygon.begin(), polygon.end()), polygon.end());
            Face face;
            // Repeated vertices (spurs/holes/articulations) are intentionally
            // not turned into an overlapping or self-touching building block.
            if (DescribeFace(polygon, index, face)) faces.push_back(std::move(face));
        }
    return faces;
}

std::uint64_t DominantDistrict(const Face& face, const StreetIndex& index)
{
    std::map<std::uint64_t, int> votes;
    for (const auto tile : face.tiles)
        for (int dz = 0; dz <= 1; ++dz)
            for (int dx = 0; dx <= 1; ++dx)
                ++votes[index.cells.at({ tile.first + dx, tile.second + dz })->district];
    int majority = -1;
    std::uint64_t result = 0;
    for (const auto& vote : votes)
        if (vote.second > majority) { majority = vote.second; result = vote.first; }
    return result;
}

// Merge only complete simple faces. The boundary stays on the existing planar
// street lattice; arterial/collector edges and mixed-district faces are immutable.
// Disjoint two/three-face groups bound work and avoid iterative road simplification.
void VaryBlockShapes(CityLayout& layout, std::uint64_t seed)
{
    const auto index = Index(layout);
    const auto faces = ExtractFaces(index);
    if (faces.empty()) return;
    std::map<std::uint64_t, DistrictType> types;
    for (const auto& district : layout.districts) types.emplace(district.id, district.type);
    std::map<std::uint64_t, UrbanRoadClass> classes;
    for (const auto& road : layout.roads) classes.emplace(road.id, road.roadClass);
    std::set<std::uint64_t> protectedNodes;
    for (const auto& node : layout.roadNodes)
    {
        if (node.position.x == layout.anchor.position.x && node.position.z == layout.anchor.position.z)
            protectedNodes.insert(node.id);
        for (const auto& center : layout.centers)
            if (node.position.x == center.position.x && node.position.z == center.position.z) protectedNodes.insert(node.id);
    }
    for (const auto& gateway : layout.gateways) protectedNodes.insert(gateway.roadNode);
    std::vector<std::uint64_t> owners(faces.size(), 0);
    std::map<Pair, std::vector<std::size_t>> edgeFaces;
    for (std::size_t i = 0; i < faces.size(); ++i)
    {
        const auto owner = index.cells.at(faces[i].polygon.front())->district;
        bool homogeneous = types.count(owner) != 0;
        for (const auto tile : faces[i].tiles)
            for (int dz = 0; dz <= 1; ++dz) for (int dx = 0; dx <= 1; ++dx)
                homogeneous &= index.cells.at({ tile.first + dx, tile.second + dz })->district == owner;
        if (!homogeneous || CityBlockVariationFor(types.at(owner), layout.anchor.profile) == CityBlockVariation::Uniform) continue;
        owners[i] = owner;
        const auto& polygon = faces[i].polygon;
        for (std::size_t j = 0; j < polygon.size(); ++j)
            edgeFaces[Ordered(index.nodes.at(polygon[j]), index.nodes.at(polygon[(j + 1) % polygon.size()]))].push_back(i);
    }
    std::vector<std::set<std::size_t>> neighbors(faces.size());
    for (const auto& entry : edgeFaces)
        if (entry.second.size() == 2 && classes.at(index.roads.at(entry.first)) >= UrbanRoadClass::Local)
        {
            const auto a = entry.second[0], b = entry.second[1];
            if (owners[a] == owners[b]) { neighbors[a].insert(b); neighbors[b].insert(a); }
        }
    struct Candidate
    {
        std::vector<std::size_t> faces;
        std::uint64_t priority;
    };
    std::vector<Candidate> candidates;
    std::set<std::vector<std::size_t>> seen;
    const auto offer = [&](std::vector<std::size_t> group)
    {
        std::sort(group.begin(), group.end());
        if (!seen.insert(group).second) return;
        std::uint64_t priority = Mix64(seed ^ layout.anchor.id ^ owners[group.front()]);
        for (const auto face : group)
            for (const auto point : faces[face].polygon)
                priority = Mix64(priority ^ index.nodes.at(point));
        const auto variation = CityBlockVariationFor(types.at(owners[group.front()]), layout.anchor.profile);
        const int chance = variation == CityBlockVariation::Elongated ? 100
            : static_cast<int>(40.0f + 60.0f * (1.0f - layout.anchor.profile.roadRegularity));
        if (priority % 100 < static_cast<std::uint64_t>(chance)) candidates.push_back({ std::move(group), priority });
    };
    for (std::size_t a = 0; a < faces.size(); ++a)
        for (const auto b : neighbors[a])
        {
            offer({ a, b });
            if (CityBlockVariationFor(types.at(owners[a]), layout.anchor.profile) != CityBlockVariation::Mixed) continue;
            for (const auto c : neighbors[a]) if (b < c) offer({ a, b, c });
        }
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b)
    {
        // Prefer an L-shaped three-face grouping before rectangular pairs.
        if (a.faces.size() != b.faces.size()) return a.faces.size() > b.faces.size();
        return a.priority != b.priority ? a.priority < b.priority : a.faces < b.faces;
    });
    std::vector<bool> used(faces.size(), false);
    std::set<std::uint64_t> removedRoads;
    for (const auto& candidate : candidates)
    {
        if (std::any_of(candidate.faces.begin(), candidate.faces.end(), [&](std::size_t i) { return used[i]; })) continue;
        std::map<std::pair<Key, Key>, int> directed;
        std::size_t tiles = 0;
        for (const auto i : candidate.faces)
        {
            tiles += faces[i].tiles.size();
            const auto& polygon = faces[i].polygon;
            for (std::size_t j = 0; j < polygon.size(); ++j)
                ++directed[{ polygon[j], polygon[(j + 1) % polygon.size()] }];
        }
        std::map<Key, Key> boundary;
        std::set<std::uint64_t> internalRoads;
        bool valid = true;
        for (const auto& entry : directed)
        {
            const auto a = entry.first.first, b = entry.first.second;
            if (entry.second != 1) { valid = false; break; }
            if (directed.count({ b, a }))
            {
                const auto road = index.roads.at(Ordered(index.nodes.at(a), index.nodes.at(b)));
                if (classes.at(road) < UrbanRoadClass::Local
                    || protectedNodes.count(index.nodes.at(a)) || protectedNodes.count(index.nodes.at(b)))
                { valid = false; break; }
                internalRoads.insert(road);
            }
            else if (!boundary.emplace(a, b).second) { valid = false; break; }
        }
        if (!valid || internalRoads.empty() || boundary.empty()) continue;
        std::vector<Key> polygon;
        auto cursor = boundary.begin()->first;
        do
        {
            polygon.push_back(cursor);
            const auto next = boundary.find(cursor);
            if (next == boundary.end() || polygon.size() > boundary.size()) { valid = false; break; }
            cursor = next->second;
        } while (cursor != polygon.front());
        Face merged;
        if (!valid || polygon.size() != boundary.size() || !DescribeFace(polygon, index, merged)
            || merged.tiles.size() != tiles) continue; // No holes, pinches, crossings or filled notches.
        Key minimum = polygon.front(), maximum = polygon.front();
        for (const auto point : polygon)
        {
            minimum.first = (std::min)(minimum.first, point.first); minimum.second = (std::min)(minimum.second, point.second);
            maximum.first = (std::max)(maximum.first, point.first); maximum.second = (std::max)(maximum.second, point.second);
        }
        const int width = maximum.first - minimum.first, depth = maximum.second - minimum.second;
        const bool concave = tiles < static_cast<std::size_t>(width * depth);
        const auto variation = CityBlockVariationFor(types.at(owners[candidate.faces.front()]), layout.anchor.profile);
        if (variation == CityBlockVariation::Elongated
            && (concave || (std::max)(width, depth) < 1.5 * (std::min)(width, depth))) continue;
        if (candidate.faces.size() == 3 && !concave) continue;
        for (const auto face : candidate.faces) used[face] = true;
        removedRoads.insert(internalRoads.begin(), internalRoads.end());
    }
    layout.roads.erase(std::remove_if(layout.roads.begin(), layout.roads.end(),
        [&](const UrbanRoadEdge& road) { return removedRoads.count(road.id) != 0; }), layout.roads.end());
    std::set<std::uint64_t> retainedNodes = protectedNodes;
    for (const auto& road : layout.roads) { retainedNodes.insert(road.a); retainedNodes.insert(road.b); }
    // A middle node of a removed divider may have become unused. Preserve all
    // semantic anchors as well, even in a degenerate one-node road network.
    layout.roadNodes.erase(std::remove_if(layout.roadNodes.begin(), layout.roadNodes.end(),
        [&](const UrbanRoadNode& node) { return retainedNodes.count(node.id) == 0; }), layout.roadNodes.end());
}
}

bool TryGenerateCityStreets(CityLayout& layout, std::uint64_t seed)
{
    auto index = Index(layout);
    if (!ValidCityDesignProfile(layout.anchor.profile) || layout.cellMeters < 128 || layout.cellMeters > 1024
        || layout.cellMeters % 2 != 0 || !index.cells.count({ 0, 0 })
        || index.cells.size() != layout.cells.size() || layout.districts.empty()) return false;
    std::map<std::uint64_t, const UrbanDistrict*> districts;
    for (const auto& district : layout.districts)
    {
        if (district.id == 0 || district.type > DistrictType::Government
            || district.seedCell.x < -48 || district.seedCell.x > 48
            || district.seedCell.z < -48 || district.seedCell.z > 48
            || district.coreSpan < 1 || district.coreSpan > 3
            || district.coreCell.x < -48 || district.coreCell.x > 48
            || district.coreCell.z < -48 || district.coreCell.z > 48
            || !index.cells.count({ static_cast<int>(district.seedCell.x), static_cast<int>(district.seedCell.z) })
            || !districts.emplace(district.id, &district).second) return false;
    }
    for (const auto& cell : layout.cells)
        if (!districts.count(cell.district)) return false;
    const auto id = [&](Key key, std::uint64_t kind)
    { return StableId(Mix64(seed ^ layout.anchor.id), SeedCategory::CityLayout,
        { key.first, key.second }, kind, kCityLayoutGeneratorVersion); };
    std::map<Pair, std::size_t> roadIndices;
    for (std::size_t i = 0; i < layout.roads.size(); ++i)
        roadIndices.emplace(Ordered(layout.roads[i].a, layout.roads[i].b), i);
    // Track actual grid-road connectivity, not mere node existence. Reusing a
    // rooted loop avoids turning every potential divider into a Collector.
    std::map<Key, Key> components;
    for (const auto& cell : index.cells) components.emplace(cell.first, cell.first);
    const auto leader = [&](Key key)
    {
        Key root = key;
        while (components.at(root) != root) root = components.at(root);
        while (key != root) { const auto next = components.at(key); components.at(key) = root; key = next; }
        return root;
    };
    const auto join = [&](Key a, Key b)
    {
        a = leader(a); b = leader(b);
        if (a != b) components.at((std::max)(a, b)) = (std::min)(a, b);
    };
    for (const auto& entry : index.graph) for (const auto next : entry.second) join(entry.first, next);
    const auto node = [&](Key key)
    {
        auto found = index.nodes.find(key);
        if (found != index.nodes.end()) return found->second;
        const auto stable = id(key, 30);
        index.nodes.emplace(key, stable);
        layout.roadNodes.push_back({ stable, index.cells.at(key)->position });
        return stable;
    };
    const auto connect = [&](Key a, Key b, UrbanRoadClass roadClass)
    {
        join(a, b);
        const auto pair = Ordered(node(a), node(b));
        const auto existing = roadIndices.find(pair);
        if (existing != roadIndices.end())
        {
            auto& road = layout.roads[existing->second];
            if (road.roadClass > roadClass)
            {
                road.roadClass = roadClass;
                road.lanes = roadClass == UrbanRoadClass::Alley ? 1 : 2;
                road.speedLimitKph = roadClass == UrbanRoadClass::Collector ? 40.0f : 25.0f;
            }
            return;
        }
        const auto stable = Mix64(id({}, 31) ^ Mix64(pair.first) ^ Mix64(pair.second));
        index.roads.emplace(pair, stable);
        roadIndices.emplace(pair, layout.roads.size());
        layout.roads.push_back({ stable, pair.first, pair.second, roadClass,
            roadClass == UrbanRoadClass::Alley ? 1 : 2,
            roadClass == UrbanRoadClass::Collector ? 40.0f :
                (roadClass == UrbanRoadClass::Alley ? 15.0f : 25.0f) });
    };
    // A connector is needed only until the actual road component reaches the
    // root. An unrelated pre-existing loop is not considered connected.
    std::map<Key, Key> parents;
    std::queue<Key> pending;
    parents.emplace(Key{ 0, 0 }, Key{ 0, 0 }); pending.push({ 0, 0 });
    while (!pending.empty())
    {
        const auto current = pending.front(); pending.pop();
        for (const auto& d : kDirections)
        {
            const Key next = { current.first + d[0], current.second + d[1] };
            if (index.cells.count(next) && parents.emplace(next, current).second) pending.push(next);
        }
    }
    if (parents.size() != index.cells.size()) return false;
    const auto connectToRoot = [&](Key key)
    {
        node(key);
        while (leader(key) != leader({ 0, 0 }))
        {
            const auto parent = parents.at(key);
            connect(key, parent, UrbanRoadClass::Collector); key = parent;
        }
    };
    for (const auto& district : layout.districts)
        connectToRoot({ static_cast<int>(district.seedCell.x), static_cast<int>(district.seedCell.z) });
    std::set<std::uint64_t> loopDistricts;
    for (const auto& entry : index.cells)
    {
        const auto& district = *districts.at(entry.second->district);
        const int span = CityBlockSpan(district.type, layout.anchor);
        const int x = entry.first.first, z = entry.first.second;
        const auto gridOrigin = district.coreSpan >= span + 1 ? district.coreCell : district.seedCell;
        if (FloorMod(x - gridOrigin.x, span) != 0
            || FloorMod(z - gridOrigin.z, span) != 0) continue;
        bool fits = true;
        for (int dz = 0; dz <= span; ++dz)
            for (int dx = 0; dx <= span; ++dx)
            {
                const auto found = index.cells.find({ x + dx, z + dz });
                // Keep loops inside a single functional district. Narrow and
                // ragged leftovers remain accessible but are not forced blocks.
                fits &= found != index.cells.end()
                    && found->second->district == district.id;
            }
        if (!fits) continue;
        loopDistricts.insert(district.id);
        const auto roadClass = district.type == DistrictType::Slum
            ? UrbanRoadClass::Alley : UrbanRoadClass::Local;
        for (int step = 0; step < span; ++step)
        {
            connect({ x + step, z }, { x + step + 1, z }, roadClass);
            connect({ x + span, z + step }, { x + span, z + step + 1 }, roadClass);
            connect({ x + step, z + span }, { x + step + 1, z + span }, roadClass);
            connect({ x, z + step }, { x, z + step + 1 }, roadClass);
        }
        connectToRoot(entry.first);
    }
    // Coarse grids can miss an irregular district even when it has usable
    // land. Prefer the largest smaller loop, keeping freight blocks spacious
    // when a 3x3 patch fits instead of immediately using a residential scale.
    for (const auto& district : layout.districts)
    {
        if (loopDistricts.count(district.id)) continue;
        bool found = false;
        Key selected;
        int selectedSpan = 0;
        for (int span = (std::max)(1, CityBlockSpan(district.type, layout.anchor) - 1); span >= 1 && !found; --span)
        {
            std::int64_t best = 1000; // Local grid coordinates are bounded to [-48, 48].
            for (const auto& entry : index.cells)
            {
                const int x = entry.first.first, z = entry.first.second;
                bool fits = true;
                for (int dz = 0; dz <= span; ++dz)
                    for (int dx = 0; dx <= span; ++dx)
                    {
                        const auto cell = index.cells.find({ x + dx, z + dz });
                        fits &= cell != index.cells.end() && cell->second->district == district.id;
                    }
                const auto distance = std::abs(x - district.seedCell.x) + std::abs(z - district.seedCell.z);
                // Ordered cells and strict comparison give stable tie breaks.
                if (fits && distance < best)
                { best = distance; selected = entry.first; selectedSpan = span; found = true; }
            }
        }
        if (!found) continue; // Never cross water or steal another district's land.
        const int x = selected.first, z = selected.second;
        const auto roadClass = district.type == DistrictType::Slum
            ? UrbanRoadClass::Alley : UrbanRoadClass::Local;
        for (int step = 0; step < selectedSpan; ++step)
        {
            connect({ x + step, z }, { x + step + 1, z }, roadClass);
            connect({ x + selectedSpan, z + step }, { x + selectedSpan, z + step + 1 }, roadClass);
            connect({ x + step, z + selectedSpan }, { x + step + 1, z + selectedSpan }, roadClass);
            connect({ x, z + step }, { x, z + step + 1 }, roadClass);
        }
        connectToRoot(selected);
    }
    // A geometrically closed large loop can still contain a rooted road spur.
    // Face extraction deliberately rejects those self-touching walks. Confirm
    // actual faces before considering a district served; a unit loop contains
    // no interior grid vertices, so it cannot enclose an unaccounted spur.
    std::set<std::uint64_t> faceDistricts;
    const auto completedIndex = Index(layout);
    for (const auto& face : ExtractFaces(completedIndex))
        faceDistricts.insert(DominantDistrict(face, completedIndex));
    for (const auto& district : layout.districts)
    {
        if (faceDistricts.count(district.id)) continue;
        bool found = false;
        Key selected{};
        std::int64_t best = 1000;
        for (const auto& entry : index.cells)
        {
            const auto key = entry.first;
            bool fits = true;
            for (int z = 0; z <= 1; ++z) for (int x = 0; x <= 1; ++x)
            {
                const auto cell = index.cells.find({ key.first + x, key.second + z });
                fits &= cell != index.cells.end() && cell->second->district == district.id;
            }
            const auto distance = std::abs(key.first - district.seedCell.x)
                + std::abs(key.second - district.seedCell.z);
            if (fits && distance < best) { found = true; best = distance; selected = key; }
        }
        if (!found) continue;
        const int x = selected.first, z = selected.second;
        const auto roadClass = district.type == DistrictType::Slum
            ? UrbanRoadClass::Alley : UrbanRoadClass::Local;
        connect({ x, z }, { x + 1, z }, roadClass);
        connect({ x + 1, z }, { x + 1, z + 1 }, roadClass);
        connect({ x + 1, z + 1 }, { x, z + 1 }, roadClass);
        connect({ x, z + 1 }, { x, z }, roadClass);
        connectToRoot(selected);
    }
    VaryBlockShapes(layout, seed);
    std::sort(layout.roadNodes.begin(), layout.roadNodes.end(),
        [](const UrbanRoadNode& a, const UrbanRoadNode& b) { return a.id < b.id; });
    std::sort(layout.roads.begin(), layout.roads.end(),
        [](const UrbanRoadEdge& a, const UrbanRoadEdge& b) { return a.id < b.id; });
    index = Index(layout);
    layout.blocks.clear();
    layout.lots.clear(); // Invalidate downstream data when streets are rebuilt.
    layout.buildings.clear();
    layout.publicSpaces.clear();
    for (const auto& face : ExtractFaces(index))
    {
        CityBlock block;
        block.id = id(face.polygon.front(), 80);
        block.district = DominantDistrict(face, index);
        // Include the canonical ring in the ID: several faces can share one corner.
        for (const auto key : face.polygon)
        {
            const auto stable = index.nodes.at(key);
            block.boundaryNodes.push_back(stable); block.id = Mix64(block.id ^ stable);
        }
        for (std::size_t i = 0; i < block.boundaryNodes.size(); ++i)
            block.frontageRoads.push_back(index.roads.at(Ordered(block.boundaryNodes[i],
                block.boundaryNodes[(i + 1) % block.boundaryNodes.size()])));
        block.areaSquareMeters = static_cast<double>(face.tiles.size()) * layout.cellMeters * layout.cellMeters;
        const auto tile = face.tiles.front();
        if (!TryMove(layout.anchor.position, tile.first * layout.cellMeters + layout.cellMeters / 2,
            tile.second * layout.cellMeters + layout.cellMeters / 2, block.labelPosition)) return false;
        layout.blocks.push_back(std::move(block));
    }
    std::sort(layout.blocks.begin(), layout.blocks.end(),
        [](const CityBlock& a, const CityBlock& b) { return a.id < b.id; });
    return true;
}

std::vector<std::string> AuditCityBlocks(const CityLayout& layout)
{
    std::vector<std::string> issues;
    const auto index = Index(layout);
    for (const auto& road : layout.roads)
    {
        const auto a = index.coordinates.find(road.a), b = index.coordinates.find(road.b);
        if (a != index.coordinates.end() && b != index.coordinates.end()
            && std::abs(a->second.first - b->second.first)
                + std::abs(a->second.second - b->second.second) != 1)
            issues.push_back("Non-planar or unsplit grid street.");
        if (road.roadClass > UrbanRoadClass::Alley || road.lanes < 1
            || !std::isfinite(road.speedLimitKph) || road.speedLimitKph <= 0.0f)
            issues.push_back("Invalid street class or traffic attributes.");
    }
    std::set<std::uint64_t> ids, districts;
    for (const auto& district : layout.districts) districts.insert(district.id);
    std::set<std::vector<Key>> expected;
    for (const auto& face : ExtractFaces(index)) expected.insert(face.polygon);
    std::set<Key> occupied;
    for (const auto& block : layout.blocks)
    {
        if (block.id == 0 || !ids.insert(block.id).second || !districts.count(block.district))
            issues.push_back("Duplicate block or unknown block district.");
        if (block.boundaryNodes.size() != block.frontageRoads.size())
        { issues.push_back("Block frontage count mismatch."); continue; }
        std::vector<Key> polygon;
        bool valid = true;
        for (std::size_t i = 0; i < block.boundaryNodes.size(); ++i)
        {
            const auto a = block.boundaryNodes[i], b = block.boundaryNodes[(i + 1) % block.boundaryNodes.size()];
            const auto found = index.coordinates.find(a);
            const auto road = index.roads.find(Ordered(a, b));
            if (found == index.coordinates.end() || road == index.roads.end()
                || road->second != block.frontageRoads[i]) valid = false;
            else polygon.push_back(found->second);
        }
        if (!valid || polygon.size() < 4)
        { issues.push_back("Block has invalid road frontage or boundary nodes."); continue; }
        std::rotate(polygon.begin(), std::min_element(polygon.begin(), polygon.end()), polygon.end());
        Face face;
        if (!DescribeFace(polygon, index, face) || expected.erase(polygon) != 1)
        { issues.push_back("Block is not a unique simple bounded road face."); continue; }
        if (block.areaSquareMeters != static_cast<double>(face.tiles.size()) * layout.cellMeters * layout.cellMeters)
            issues.push_back("Block area mismatch.");
        if (block.district != DominantDistrict(face, index)) issues.push_back("Block district mismatch.");
        const auto x = TransportCoordinateDelta(layout.anchor.position.x, block.labelPosition.x) / layout.cellMeters;
        const auto z = TransportCoordinateDelta(layout.anchor.position.z, block.labelPosition.z) / layout.cellMeters;
        if (!Inside(polygon, x, z)) issues.push_back("Block label is outside its polygon.");
        for (const auto tile : face.tiles)
            if (!occupied.insert(tile).second) issues.push_back("Overlapping city blocks.");
    }
    if (!expected.empty()) issues.push_back("Missing simple bounded road faces.");
    return issues;
}
}
