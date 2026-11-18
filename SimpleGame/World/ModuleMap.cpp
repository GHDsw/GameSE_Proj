#include "ModuleMap.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace wuxia
{
namespace
{
constexpr double half = moduleSize * 0.5;
constexpr Rect floor{-half, -half, half, half}, arena{-9, -9, 9, 9};
constexpr std::array<Rect, 2> rocks{{{-14, 10, -11, 14}, {11, -14, 14, -11}}};
constexpr std::array<Rect, 2> grove{{{-14, -14, -10, -11}, {10, 11, 14, 14}}};
constexpr std::array<ModuleTemplate, 11> templates{{
    {0, 0, floor, arena, rocks, 0},
    {1, 1, floor, arena, rocks, 0}, {2, 5, floor, arena, rocks, 0},
    {3, 3, floor, arena, rocks, 0}, {4, 7, floor, arena, rocks, 0},
    {5, 15, floor, arena, rocks, 0},
    {6, 1, floor, arena, grove, 1}, {7, 5, floor, arena, grove, 1},
    {8, 3, floor, arena, grove, 1}, {9, 7, floor, arena, grove, 1},
    {10, 15, floor, arena, grove, 1}
}};
constexpr double sweepStep = 0.20;
std::uint64_t Random(std::uint64_t& state)
{
    auto value = (state += 0x9e3779b97f4a7c15ULL);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31);
}
double Length(Point p) { return std::hypot(p.x, p.y); }
bool NearRect(Point point, Rect rectangle, double radius)
{
    const double x = point.x - std::clamp(point.x, rectangle.left, rectangle.right);
    const double y = point.y - std::clamp(point.y, rectangle.bottom, rectangle.top);
    return x * x + y * y <= radius * radius;
}
}

const ModuleTemplate& ModuleMap::Template(unsigned id) { return templates.at(id); }
unsigned ModuleMap::RotatePorts(unsigned ports, unsigned turns)
{
    turns %= 4;
    return ((ports << turns) | (ports >> (4 - turns))) & 15;
}
Rect ModuleMap::Rotate(Rect rect, unsigned turns)
{
    for (unsigned turn = 0; turn < turns % 4; ++turn)
        rect = {rect.bottom, -rect.right, rect.top, -rect.left};
    return rect;
}

std::optional<std::size_t> ModuleMap::Neighbor(std::size_t index, int direction) const
{
    const auto& module = modules_[index];
    return IndexAt(module.x + directionX[direction], module.y + directionY[direction]);
}
std::optional<std::size_t> ModuleMap::IndexAt(std::int64_t x, std::int64_t y) const
{
    if (x >= 0 && y >= 0 && x < settings_.width && y < settings_.depth)
        return static_cast<std::size_t>(y) * settings_.width + static_cast<std::size_t>(x);
    if (extension_.empty()) return {};
    const auto found = extension_.find({x, y});
    return found == extension_.end() ? std::nullopt : std::optional<std::size_t>(found->second);
}

void ModuleMap::EnableExpansion(std::uint64_t seed)
{
    if (!terrainDriven_ || expansionSeed_) return;
    expansionSeed_ = seed;
    for (std::int64_t x = -1; x <= settings_.width; ++x)
    {
        PrepareCell(x, -1); PrepareCell(x, settings_.depth);
    }
    for (std::int64_t y = 0; y < settings_.depth; ++y)
    {
        PrepareCell(-1, y); PrepareCell(settings_.width, y);
    }
}

void ModuleMap::PrepareExpansionBlock(std::int64_t x, std::int64_t y, int side)
{
    constexpr std::int64_t coordinateLimit = std::int64_t{1} << 44;
    if (!expansionSeed_ || side <= 0 || x <= -coordinateLimit || y <= -coordinateLimit
        || x >= coordinateLimit - side || y >= coordinateLimit - side) return;
    for (int dy = -1; dy <= side; ++dy)
        for (int dx = -1; dx <= side; ++dx) PrepareCell(x + dx, y + dy);
}

void ModuleMap::PrepareCell(std::int64_t x, std::int64_t y)
{
    if (IndexAt(x, y)) return;
    const auto anchorX = std::clamp(x, std::int64_t{0}, static_cast<std::int64_t>(settings_.width - 1));
    const auto anchorY = std::clamp(y, std::int64_t{0}, static_cast<std::int64_t>(settings_.depth - 1));
    const auto anchor = modules_[*IndexAt(anchorX, anchorY)];
    const auto hash = [&](std::int64_t ix, std::int64_t iy)
    {
        auto state = *expansionSeed_ ^ (static_cast<std::uint64_t>(ix) * 0x9e3779b97f4a7c15ULL)
            ^ (static_cast<std::uint64_t>(iy) * 0xc2b2ae3d27d4eb4fULL);
        return Random(state);
    };
    const auto noise = [&](int spacing)
    {
        const auto lattice = [&](std::int64_t value) { return value / spacing - (value % spacing < 0 ? 1 : 0); };
        const auto a = lattice(x), b = lattice(y);
        const double tx = static_cast<double>(x - a * spacing) / spacing;
        const double ty = static_cast<double>(y - b * spacing) / spacing;
        const auto sample = [&](std::int64_t ix, std::int64_t iy) { return (hash(ix, iy) >> 53) / 1024.0 - 1; };
        const double low = (1 - tx) * sample(a, b) + tx * sample(a + 1, b);
        const double high = (1 - tx) * sample(a, b + 1) + tx * sample(a + 1, b + 1);
        return (1 - ty) * low + ty * high;
    };
    const auto distance = (std::max)(std::abs(x - anchorX), std::abs(y - anchorY));
    const double blend = (std::min)(1.0, static_cast<double>(distance - 1) / 64);
    // Along the path back toward the DEM border the blend and noise can
    // change by less than one level per step, including after rounding.
    const auto rawShift = static_cast<std::int64_t>(std::llround(blend * (8 * noise(40) + 2 * noise(20))));
    const auto relative = anchor.heightLevel - settings_.baseLevel;
    const auto ceiling = (std::numeric_limits<std::int64_t>::max)()
        - (std::max)(relative, anchor.heightLevel);
    const auto shift = std::clamp(rawShift, -relative, ceiling);
    const auto level = anchor.heightLevel + shift;
    const auto decoration = hash(x, y);
    const auto kind = shift > 4 ? TerrainKind::Hill : anchor.terrain;
    const bool groveStyle = kind == TerrainKind::Plain || kind == TerrainKind::Hill;
    const auto index = modules_.size();
    modules_.push_back({x, y, level, groveStyle ? 10u : 5u, static_cast<unsigned>(decoration % 4), 0, decoration, kind});
    try { extension_.emplace(std::make_pair(x, y), index); }
    catch (...) { modules_.pop_back(); throw; }
}
SeamKind ModuleMap::Seam(std::size_t index, int direction) const
{
    const auto next = Neighbor(index, direction);
    if (!next) return SeamKind::Closed;
    if (modules_[index].heightLevel == modules_[*next].heightLevel) return SeamKind::Flat;
    return std::abs(modules_[index].heightLevel - modules_[*next].heightLevel) == 1
        ? SeamKind::Ramp : SeamKind::Closed;
}
Point ModuleMap::Center(std::size_t index) const
{
    return {(static_cast<double>(modules_[index].x) + 0.5) * moduleSize,
        (static_cast<double>(modules_[index].y) + 0.5) * moduleSize};
}
Point ModuleMap::Edge(std::size_t index, int direction, double inward) const
{
    const auto p = Center(index);
    return {p.x + directionX[direction] * (half - inward), p.y + directionY[direction] * (half - inward)};
}
Rect ModuleMap::Placed(std::size_t index, Rect local) const
{
    const auto p = Center(index);
    const auto r = Rotate(local, modules_[index].rotation);
    return {r.left + p.x, r.bottom + p.y, r.right + p.x, r.top + p.y};
}
double ModuleMap::Level(std::size_t index) const
{ return static_cast<double>(modules_[index].heightLevel - settings_.baseLevel) * heightStep; }
bool ModuleMap::ObstacleActive(std::size_t index, Rect local) const
{
    const auto box = Placed(index, local);
    const auto c = Center(index);
    constexpr double clearance = rampDepth + 2 * characterRadius + 1;
    for (int d = 0; d < 4; ++d)
    {
        if (Seam(index,d) != SeamKind::Ramp) continue;
        const double inward = d == North ? c.y + half - box.top : d == South ? box.bottom - c.y + half
            : d == East ? c.x + half - box.right : box.left - c.x + half;
        if (inward < clearance) return false;
    }
    return true;
}

double ModuleMap::SurfaceHeight(std::size_t index, Point point) const
{
    const auto center = Center(index);
    constexpr std::array<double, 4> cuts{-half, -half + rampDepth, half - rampDepth, half};
    const auto vertex = [&](int x, int y)
    {
        double height = Level(index);
        const int horizontal = x == 0 ? West : East, vertical = y == 0 ? South : North;
        const bool edgeX = x == 0 || x == 3, edgeY = y == 0 || y == 3;
        if (edgeX && edgeY)
        {
            const auto& module = modules_[index];
            double total = 0, low = height, high = height;
            int count = 0;
            for (int dx : {0, directionX[horizontal]}) for (int dy : {0, directionY[vertical]})
                if (const auto neighbor = IndexAt(module.x + dx, module.y + dy))
                {
                    const double h = Level(*neighbor);
                    low = (std::min)(low, h); high = (std::max)(high, h);
                    total += h; ++count;
                }
            if (high - low <= heightStep) return total / count;
            return height;
        }
        if (edgeX && Seam(index, horizontal) == SeamKind::Ramp)
            height = (height + Level(*Neighbor(index, horizontal))) * 0.5;
        if (edgeY && Seam(index, vertical) == SeamKind::Ramp)
            height = (height + Level(*Neighbor(index, vertical))) * 0.5;
        return height;
    };
    const double px = std::clamp(point.x - center.x, -half, half);
    const double py = std::clamp(point.y - center.y, -half, half);
    int x = 0, y = 0;
    while (x < 2 && px > cuts[x + 1]) ++x;
    while (y < 2 && py > cuts[y + 1]) ++y;
    const double tx = (px - cuts[x]) / (cuts[x + 1] - cuts[x]);
    const double ty = (py - cuts[y]) / (cuts[y + 1] - cuts[y]);
    const double a = vertex(x,y), b = vertex(x+1,y), c = vertex(x+1,y+1), d = vertex(x,y+1);
    return tx >= ty ? a + (b-a)*tx + (c-b)*ty : a + (c-d)*tx + (d-a)*ty;
}

ModuleMap ModuleMap::Generate(MapSettings settings, std::uint64_t seed)
{
    if (settings.width <= 0 || settings.depth <= 0 || settings.heightBands == 0u
        || static_cast<std::size_t>(settings.width) > std::vector<ModuleInstance>{}.max_size() / settings.depth)
        throw std::invalid_argument("invalid module map settings");
    ModuleMap map;
    map.settings_ = settings;
    const auto size = static_cast<std::size_t>(settings.width) * settings.depth;
    map.modules_.reserve(size);
    for (int y = 0; y < settings.depth; ++y)
        for (int x = 0; x < settings.width; ++x)
            map.modules_.push_back({x, y, settings.baseLevel, 0, 0, 0, 0});
    map.start_ = static_cast<std::size_t>(settings.depth / 2) * settings.width + settings.width / 2;
    const auto connect = [&](std::size_t from, std::size_t to, int direction)
    {
        map.modules_[from].ports |= Port(direction);
        map.modules_[to].ports |= Port(Opposite(direction));
    };
    std::vector<bool> visited(size);
    std::vector<std::size_t> stack{map.start_};
    visited[map.start_] = true;
    while (!stack.empty())
    {
        const auto from = stack.back();
        std::array<int, 4> choices{};
        unsigned count = 0;
        for (int d = 0; d < 4; ++d)
            if (const auto next = map.Neighbor(from, d); next && !visited[*next]) choices[count++] = d;
        if (!count) { stack.pop_back(); continue; }
        const int d = choices[Random(seed) % count];
        const auto next = *map.Neighbor(from, d);
        connect(from, next, d);
        visited[next] = true;
        stack.push_back(next);
    }
    struct UnusedEdge { std::size_t from, to; int direction; };
    std::vector<UnusedEdge> alternatives;
    bool addedLoop = false;
    for (std::size_t i = 0; i < size; ++i)
        for (int d : {North, East})
            if (const auto next = map.Neighbor(i, d); next && !(map.modules_[i].ports & Port(d)))
            {
                if (Random(seed) % 4 == 0) { connect(i, *next, d); addedLoop = true; }
                else alternatives.push_back({i, *next, d});
            }
    if (!addedLoop && !alternatives.empty())
    {
        const auto& edge = alternatives[Random(seed) % alternatives.size()];
        connect(edge.from, edge.to, edge.direction);
    }

    const std::size_t unseen = (std::numeric_limits<std::size_t>::max)();
    std::vector<std::size_t> distance(size, unseen), queue{map.start_};
    distance[map.start_] = 0;
    for (std::size_t i = 0; i < queue.size(); ++i)
    {
        const auto from = queue[i];
        for (int d = 0; d < 4; ++d)
        {
            if (!(map.modules_[from].ports & Port(d))) continue;
            const auto next = *map.Neighbor(from, d);
            if (distance[next] != unseen) continue;
            distance[next] = distance[from] + 1;
            queue.push_back(next);
        }
    }
    for (std::size_t i = 0; i < size; ++i)
    {
        // Neighbours differ by at most one in graph distance. Share a terrace
        // across two distances so open routes include level stretches as well.
        auto rise = static_cast<std::uint64_t>(distance[i] / 2 + distance[i] % 2);
        if (settings.heightBands)
        {
            const auto band = static_cast<std::uint64_t>(*settings.heightBands - 1);
            const auto phase = band ? rise % (2 * band) : 0;
            rise = (std::min)(phase, 2 * band - phase);
        }
        const auto delta = static_cast<std::int64_t>(rise);
        if (settings.baseLevel > (std::numeric_limits<std::int64_t>::max)() - delta)
            throw std::overflow_error("module elevation exceeds the coordinate range");
        map.modules_[i].heightLevel += delta;
    }
    for (std::size_t i = 0; i < size; ++i)
        for (int d : {North, East})
            if (const auto next = map.Neighbor(i, d); next && map.Seam(i, d) == SeamKind::Flat)
                connect(i, *next, d);
    for (auto& module : map.modules_)
    {
        std::array<std::pair<unsigned, unsigned>, templates.size() * 4> candidates{};
        unsigned count = 0;
        for (const auto& model : templates)
            for (unsigned turn = 0; turn < 4; ++turn)
                if (RotatePorts(model.ports, turn) == module.ports) candidates[count++] = {model.id, turn};
        if (!count) throw std::runtime_error("no template for module mask");
        const auto [id, turn] = candidates[Random(seed) % count];
        module.templateId = id;
        module.rotation = turn;
        module.decorationSeed = Random(seed);
    }
    if (!map.Validate()) throw std::runtime_error("module map validation failed");
    return map;
}

ModuleMap ModuleMap::FromTerrain(MapSettings settings, const std::vector<TerrainPlacement>& cells,
    std::size_t start, std::uint64_t seed)
{
    if (settings.width <= 0 || settings.depth <= 0 || cells.empty() || start >= cells.size()
        || cells.size() / settings.width != static_cast<std::size_t>(settings.depth)
        || cells.size() % settings.width != 0) throw std::invalid_argument("invalid terrain placement dimensions");
    ModuleMap map;
    map.settings_ = settings;
    map.start_ = start;
    map.terrainDriven_ = true;
    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        const auto& cell = cells[i];
        if (cell.level < 0 || settings.baseLevel > (std::numeric_limits<std::int64_t>::max)() - cell.level
            || cell.ramps > 15) throw std::invalid_argument("invalid terrain placement cell");
        const auto decoration = Random(seed);
        const bool useGrove = cell.terrain == TerrainKind::Plain || cell.terrain == TerrainKind::Hill;
        map.modules_.push_back({static_cast<std::int64_t>(i % settings.width), static_cast<std::int64_t>(i / settings.width),
            settings.baseLevel + cell.level, useGrove ? 10u : 5u, static_cast<unsigned>(decoration % 4),
            cell.ramps, decoration, cell.terrain});
    }
    for (std::size_t i = 0; i < cells.size(); ++i)
        for (int d = 0; d < 4; ++d)
        {
            const auto next = map.Neighbor(i, d);
            const bool ramp = (cells[i].ramps & Port(d)) != 0;
            if (ramp && (!next || !(cells[*next].ramps & Port(Opposite(d)))
                || std::abs(cells[i].level - cells[*next].level) != 1))
                throw std::invalid_argument("invalid terrain ramp");
            if (map.Seam(i, d) != SeamKind::Closed) map.modules_[i].ports |= Port(d);
        }
    if (!map.Validate()) throw std::runtime_error("terrain module placement is not traversable");
    return map;
}

std::optional<Ground> ModuleMap::Sample(Point point, double radius) const
{
    if (!std::isfinite(point.x) || !std::isfinite(point.y)
        || std::abs(point.x) >= 0x1p52 || std::abs(point.y) >= 0x1p52) return {};
    const auto found = IndexAt(static_cast<std::int64_t>(std::floor(point.x / moduleSize)),
        static_cast<std::int64_t>(std::floor(point.y / moduleSize)));
    if (!found) return {};
    const auto index = *found;
    const auto center = Center(index);
    const auto& module = modules_[index];
    const auto& model = Template(module.templateId);
    for (const auto obstacle : model.obstacles)
        if (ObstacleActive(index, obstacle) && NearRect(point, Placed(index, obstacle), radius)) return {};
    Ground ground{index, SurfaceHeight(index, point)};
    for (int d = 0; d < 4; ++d)
    {
        const double dx = point.x - center.x, dy = point.y - center.y;
        const double inward = half - dx * directionX[d] - dy * directionY[d];
        const auto seam = Seam(index, d);
        if (seam == SeamKind::Flat) continue;
        if (inward < radius + boundaryWallThickness && seam == SeamKind::Closed) return {};
        if (seam != SeamKind::Ramp || inward >= rampDepth) continue;
        ground.ramp = d;
    }
    return ground;
}

bool ModuleMap::CanStep(Point from, Point to) const
{
    const auto a = Sample(from), b = Sample(to);
    if (!a || !b) return false;
    if (a->module != b->module)
    {
        const auto& first = modules_[a->module];
        const auto& last = modules_[b->module];
        for (int d = 0; d < 4; ++d)
            if (Neighbor(a->module, d) == b->module)
                return Seam(a->module, d) != SeamKind::Closed
                    && std::abs(a->elevation - b->elevation) <= Length({to.x-from.x,to.y-from.y}) * 2 + 1e-7;
        if (std::abs(last.x - first.x) == 1 && std::abs(last.y - first.y) == 1)
        {
            // A diagonal sweep is clear only if all four platforms share the level.
            const int horizontal = last.x > first.x ? East : West;
            const int vertical = last.y > first.y ? North : South;
            return Seam(a->module, horizontal) == SeamKind::Flat && Seam(a->module, vertical) == SeamKind::Flat
                && Seam(b->module, Opposite(horizontal)) == SeamKind::Flat && Seam(b->module, Opposite(vertical)) == SeamKind::Flat;
        }
        return false;
    }
    // A sweep cannot jump from a ramp deck to the adjacent flat platform.
    return std::abs(a->elevation - b->elevation) <= Length({to.x - from.x, to.y - from.y}) * 2 + 1e-7;
}

Point ModuleMap::Move(Point from, Point displacement) const
{
    const double distance = Length(displacement);
    if (!std::isfinite(distance) || distance == 0
        || distance > std::hypot(settings_.width * moduleSize, settings_.depth * moduleSize)) return from;
    const auto steps = static_cast<std::size_t>(std::ceil(distance / sweepStep));
    const Point delta{displacement.x / steps, displacement.y / steps};
    for (std::size_t i = 0; i < steps; ++i)
    {
        const Point target{from.x + delta.x, from.y + delta.y};
        if (CanStep(from, target)) { from = target; continue; }
        if (CanStep(from, {target.x, from.y})) from.x = target.x;
        if (CanStep(from, {from.x, target.y})) from.y = target.y;
    }
    return from;
}

bool ModuleMap::Validate() const
{
    const auto size = InitialCount();
    if (modules_.size() < size || start_ >= size) return false;
    std::vector<bool> visited(size);
    std::vector<std::size_t> queue{start_};
    visited[start_] = true;
    bool hasRamp = false;
    for (std::size_t i = 0; i < queue.size(); ++i)
    {
        const auto cell = queue[i];
        const auto& module = modules_[cell];
        const auto& model = Template(module.templateId);
        if ((!terrainDriven_ && RotatePorts(model.ports, module.rotation) != module.ports) || (size > 1 && !module.ports)
            || !Sample(Center(cell))) return false;
        const auto combat = Placed(cell, model.arena);
        if (combat.right - combat.left < 18 || combat.top - combat.bottom < 18) return false;
        for (const auto local : model.obstacles)
        {
            const auto obstacle = Placed(cell, local);
            if (obstacle.left < combat.right + characterRadius && obstacle.right > combat.left - characterRadius
                && obstacle.bottom < combat.top + characterRadius && obstacle.top > combat.bottom - characterRadius) return false;
        }
        for (int d = 0; d < 4; ++d)
        {
            const auto next = Neighbor(cell, d);
            if (next && *next >= size) continue;
            const bool linked = (module.ports & Port(d)) != 0;
            if (linked != (next && (modules_[*next].ports & Port(Opposite(d))))) return false;
            if (Seam(cell, d) == SeamKind::Flat && !linked) return false;
            if (!linked) continue;
            const auto difference = std::abs(Level(cell) - Level(*next));
            if (difference > heightStep || !Sample(Edge(cell, d, 0.1)) || !Sample(Edge(*next, Opposite(d), 0.1))) return false;
            const auto seam = Edge(cell, d), approach = Edge(cell, d, portalDepth);
            const Rect clearance{
                (std::min)(seam.x, approach.x) - std::abs(directionY[d]) * portalHalfWidth,
                (std::min)(seam.y, approach.y) - std::abs(directionX[d]) * portalHalfWidth,
                (std::max)(seam.x, approach.x) + std::abs(directionY[d]) * portalHalfWidth,
                (std::max)(seam.y, approach.y) + std::abs(directionX[d]) * portalHalfWidth};
            for (const auto local : model.obstacles)
            {
                const auto obstacle = Placed(cell, local);
                if (obstacle.left < clearance.right && obstacle.right > clearance.left
                    && obstacle.bottom < clearance.top && obstacle.top > clearance.bottom) return false;
            }
            if (cell < *next)
            {
                const auto from = Center(cell), to = Center(*next);
                const auto reached = Move(from, {to.x - from.x, to.y - from.y});
                if (Length({reached.x - to.x, reached.y - to.y}) > 0.01) return false;
            }
            hasRamp |= difference > 0;
            if (!visited[*next]) { visited[*next] = true; queue.push_back(*next); }
        }
    }
    return queue.size() == size && (terrainDriven_ || size == 1 || settings_.heightBands == 1u || hasRamp);
}

bool StrikeContains(Strike kind, Point origin, Point facing, Point target)
{
    const Point delta{target.x - origin.x, target.y - origin.y};
    const double length = Length(delta);
    const double forward = delta.x * facing.x + delta.y * facing.y;
    const double lateral = std::abs(delta.x * facing.y - delta.y * facing.x);
    if (kind == Strike::Hit) return length <= 3;
    if (kind == Strike::Pierce) return forward >= 0 && forward <= 7 && lateral <= 0.9;
    return length <= 4.5 && forward >= length * 0.70710678118;
}
}
