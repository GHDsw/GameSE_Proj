#include "MacroTerrain.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <stdexcept>

namespace wuxia
{
namespace
{
class Grid
{
public:
    Grid(int width, int depth) : width_(width), depth_(depth) {}
    std::size_t At(int x, int y) const { return static_cast<std::size_t>(y) * width_ + x; }
    int X(std::size_t i) const { return static_cast<int>(i % width_); }
    int Y(std::size_t i) const { return static_cast<int>(i / width_); }
    std::optional<std::size_t> Neighbor(std::size_t i, int d) const
    {
        const int x = X(i) + directionX[d], y = Y(i) + directionY[d];
        if (x < 0 || y < 0 || x >= width_ || y >= depth_) return {};
        return At(x, y);
    }
    int DirectionTo(std::size_t from, std::size_t to) const
    {
        for (int d = 0; d < 4; ++d) if (Neighbor(from, d) == to) return d;
        throw std::logic_error("non-adjacent terrain route");
    }
    int Distance(std::size_t a, std::size_t b) const { return std::abs(X(a) - X(b)) + std::abs(Y(a) - Y(b)); }
private:
    int width_, depth_;
};
constexpr auto noCell = (std::numeric_limits<std::size_t>::max)();
constexpr double infinity = (std::numeric_limits<double>::infinity)();
}

double SyntheticElevation(double x, double y)
{
    const auto ridge = std::exp(-std::pow((x - 2650 - 230 * std::sin(y / 500)) / 440, 2));
    const auto valley = std::exp(-std::pow((y - 1550 - 190 * std::sin(x / 400)) / 120, 2));
    return 240 + 410 * ridge * (1 - 0.7 * valley) + 23 * std::sin(x / 330) * std::sin(y / 520);
}

MacroTerrain GenerateMacroTerrain(MacroSettings settings, const ElevationSource& elevation)
{
    if (settings.width <= 0 || settings.depth <= 0 || !elevation
        || !std::isfinite(settings.horizontalScale) || settings.horizontalScale <= 0
        || !std::isfinite(settings.verticalScale) || settings.verticalScale <= 0
        || !std::isfinite(settings.compression) || settings.compression < 0
        || !std::isfinite(settings.smoothing) || settings.smoothing < 0 || settings.smoothing > 1
        || (settings.datum && !std::isfinite(*settings.datum))
        || static_cast<std::size_t>(settings.width) > std::vector<MacroCell>{}.max_size() / settings.depth)
        throw std::invalid_argument("invalid macro terrain settings");
    MacroTerrain result;
    result.settings = settings;
    result.minimum = infinity;
    result.maximum = -infinity;
    result.cells.resize(static_cast<std::size_t>(settings.width) * settings.depth);
    const Grid grid(settings.width, settings.depth);
    const double spacing = moduleSize * settings.horizontalScale;
    for (std::size_t i = 0; i < result.cells.size(); ++i)
    {
        const double height = elevation((grid.X(i) + 0.5) * spacing, (grid.Y(i) + 0.5) * spacing);
        if (!std::isfinite(height)) throw std::runtime_error("missing macro elevation sample");
        result.cells[i].rawHeight = height;
        result.minimum = (std::min)(result.minimum, height);
        result.maximum = (std::max)(result.maximum, height);
    }
    result.datum = settings.datum.value_or(result.minimum);
    const double range = (std::max)(1.0, result.maximum - result.minimum);
    for (std::size_t i = 0; i < result.cells.size(); ++i)
    {
        auto& cell = result.cells[i];
        double total = 0, low = cell.rawHeight, high = cell.rawHeight;
        int count = 0;
        for (int d = 0; d < 4; ++d)
            if (const auto next = grid.Neighbor(i, d))
            {
                const double h = result.cells[*next].rawHeight;
                total += h; ++count;
                low = (std::min)(h, low); high = (std::max)(h, high);
            }
        const double relative = (cell.rawHeight - result.minimum) / range;
        const double average = count ? total / count : cell.rawHeight;
        cell.slope = (high - low) / (2 * spacing);
        const auto elevatedPair = [&](int first, int second)
        {
            const auto a = grid.Neighbor(i, first), b = grid.Neighbor(i, second);
            return a && b && result.cells[*a].rawHeight > cell.rawHeight + 14
                && result.cells[*b].rawHeight > cell.rawHeight + 14;
        };
        if (cell.slope > 0.55) cell.kind = TerrainKind::Cliff;
        else if (elevatedPair(North, South) || elevatedPair(East, West)) cell.kind = TerrainKind::Gorge;
        else if (relative > 0.55 && cell.slope > 0.09) cell.kind = TerrainKind::Mountain;
        else if (cell.slope > 0.075 || relative > 0.20) cell.kind = TerrainKind::Hill;
        const double flatten = cell.kind == TerrainKind::Plain ? settings.smoothing : settings.smoothing * 0.5;
        const double offset = cell.rawHeight + (average - cell.rawHeight) * flatten - result.datum;
        cell.targetHeight = offset * settings.verticalScale / (1 + settings.compression * std::abs(offset) / range);
        if (!std::isfinite(cell.targetHeight) || std::abs(cell.targetHeight / heightStep) >= 0x1p61)
            throw std::overflow_error("macro terrain height outside supported range");
    }
    // Flood near-level cells around an anchored height, then quantize one
    // representative per plateau. Comparing to the anchor prevents drift.
    std::vector<bool> assigned(result.cells.size());
    for (std::size_t i = 0; i < result.cells.size(); ++i)
    {
        if (assigned[i]) continue;
        std::vector<std::size_t> plateau{i};
        assigned[i] = true;
        const double anchor = result.cells[i].targetHeight;
        double total = 0;
        for (std::size_t next = 0; next < plateau.size(); ++next)
        {
            const auto index = plateau[next];
            const auto& cell = result.cells[index];
            total += cell.targetHeight;
            if (cell.kind == TerrainKind::Cliff) continue;
            const double tolerance = cell.kind == TerrainKind::Plain ? heightStep * 0.95 : heightStep * 0.55;
            for (int d = 0; d < 4; ++d)
                if (const auto neighbor = grid.Neighbor(index, d); neighbor && !assigned[*neighbor]
                    && result.cells[*neighbor].kind != TerrainKind::Cliff
                    && std::abs(result.cells[*neighbor].targetHeight - anchor) <= tolerance)
                {
                    assigned[*neighbor] = true;
                    plateau.push_back(*neighbor);
                }
        }
        const auto level = std::llround(total / plateau.size() / heightStep);
        for (const auto index : plateau) result.cells[index].terrace = level;
    }
    return result;
}

TerrainPreview GenerateTerrainPreview(const MacroTerrain& terrain, int x, int y, MapSettings settings, std::uint64_t seed)
{
    if (settings.width <= 0 || settings.depth <= 0 || x < 0 || y < 0
        || x > terrain.settings.width - settings.width || y > terrain.settings.depth - settings.depth)
        throw std::invalid_argument("terrain preview outside macro grid");
    const Grid local(settings.width, settings.depth), source(terrain.settings.width, terrain.settings.depth);
    const auto size = static_cast<std::size_t>(settings.width) * settings.depth;
    std::vector<const MacroCell*> cells;
    for (std::size_t i = 0; i < size; ++i)
        cells.push_back(&terrain.cells.at(source.At(x + local.X(i), y + local.Y(i))));
    const auto minLevel = (*std::min_element(cells.begin(), cells.end(),
        [](auto a, auto b) { return a->terrace < b->terrace; }))->terrace;
    const auto maxLevel = (*std::max_element(cells.begin(), cells.end(),
        [](auto a, auto b) { return a->terrace < b->terrace; }))->terrace;
    std::size_t start = 0, goal = 0;
    double startCost = infinity, goalCost = -infinity;
    for (std::size_t i = 0; i < size; ++i)
    {
        const double score = static_cast<double>(cells[i]->terrace - minLevel) + cells[i]->slope * 5
            + local.Distance(i, size / 2) * 0.2;
        if (score < startCost) { start = i; startCost = score; }
    }
    for (std::size_t i = 0; i < size; ++i)
    {
        const double score = static_cast<double>(cells[i]->terrace - maxLevel) * 2 + local.Distance(start, i);
        if (score > goalCost) { goal = i; goalCost = score; }
    }
    const auto cost = [&](std::size_t a, std::size_t b)
    {
        const double grade = std::abs(cells[a]->targetHeight - cells[b]->targetHeight) / heightStep;
        const double cliff = cells[a]->kind == TerrainKind::Cliff || cells[b]->kind == TerrainKind::Cliff ? 6 : 0;
        // Steep values can be visited as grading candidates, never as open cliffs.
        return 1 + grade * grade + cliff;
    };
    using Entry = std::pair<double, std::size_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> queue;
    std::vector<double> distance(size, infinity);
    std::vector<std::size_t> parent(size, noCell);
    distance[start] = 0;
    queue.emplace(local.Distance(start, goal), start);
    while (!queue.empty())
    {
        const auto [estimate, i] = queue.top(); queue.pop();
        if (estimate > distance[i] + local.Distance(i, goal)) continue;
        if (i == goal) break;
        for (int d = 0; d < 4; ++d)
            if (const auto next = local.Neighbor(i, d))
            {
                const double candidate = distance[i] + cost(i, *next);
                if (candidate >= distance[*next]) continue;
                parent[*next] = i; distance[*next] = candidate;
                queue.emplace(candidate + local.Distance(*next, goal), *next);
            }
    }
    std::vector<std::size_t> primary;
    for (auto cell = goal; cell != noCell; cell = parent[cell]) primary.push_back(cell);
    std::reverse(primary.begin(), primary.end());
    if (primary.front() != start) throw std::runtime_error("no main terrain route");

    std::vector<TerrainPlacement> placement(size);
    std::vector<bool> ready(size);
    const auto desired = [&](std::size_t i) { return cells[i]->terrace - minLevel; };
    const auto graded = [&](std::size_t from, std::size_t to)
    {
        const auto level = placement[from].level;
        return std::clamp(desired(to), (std::max)(std::int64_t{0}, level - 1), level + 1);
    };
    const auto connect = [&](std::size_t from, std::size_t to)
    {
        placement[to] = {graded(from, to), 0, cells[to]->kind};
        ready[to] = true; parent[to] = from;
        if (placement[to].level == placement[from].level) return;
        const int d = local.DirectionTo(from, to);
        placement[from].ramps |= Port(d); placement[to].ramps |= Port(Opposite(d));
    };
    placement[start] = {desired(start), 0, cells[start]->kind};
    ready[start] = true; parent[start] = noCell;
    for (std::size_t i = 1; i < primary.size(); ++i) connect(primary[i - 1], primary[i]);

    // Extend access from the graded route. Prefer edges that preserve the DEM
    // terrace height. Unused edges retain cliffs even when only one level apart.
    using Frontier = std::pair<double, std::pair<std::size_t, std::size_t>>;
    std::priority_queue<Frontier, std::vector<Frontier>, std::greater<Frontier>> frontier;
    const auto extend = [&](std::size_t from)
    {
        for (int d = 0; d < 4; ++d)
            if (const auto next = local.Neighbor(from, d); next && !ready[*next])
            {
                const double adjustment = static_cast<double>(std::abs(graded(from, *next) - desired(*next)));
                frontier.emplace(cost(from, *next) + 2 * adjustment, std::make_pair(from, *next));
            }
    };
    for (const auto cell : primary) extend(cell);
    while (!frontier.empty())
    {
        const auto [from, to] = frontier.top().second; frontier.pop();
        if (ready[to]) continue;
        connect(from, to); extend(to);
    }
    std::vector<std::vector<std::size_t>> routes{std::move(primary)};
    std::size_t spur = start;
    int separation = 0;
    for (std::size_t i = 0; i < size; ++i)
    {
        int gap = (std::numeric_limits<int>::max)();
        for (const auto anchor : routes.front()) gap = (std::min)(gap, local.Distance(i, anchor));
        if (gap > separation) { spur = i; separation = gap; }
    }
    if (spur != start)
    {
        auto& route = routes.emplace_back();
        for (auto cell = spur; cell != noCell; cell = parent[cell]) route.push_back(cell);
        std::reverse(route.begin(), route.end());
    }
    return {ModuleMap::FromTerrain(settings, placement, start, seed), x, y, std::move(routes)};
}
}
