#include "../SimpleGame/World/ModuleMap.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace
{
using namespace wuxia;
constexpr double tolerance = 0.001;
bool Near(Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y) < tolerance; }
void Require(bool result, const char* explanation)
{
    if (!result) throw std::runtime_error(explanation);
}

bool SameMap(const ModuleMap& a, const ModuleMap& b)
{
    if (a.Start() != b.Start() || a.Modules().size() != b.Modules().size()) return false;
    for (std::size_t i = 0; i < a.Modules().size(); ++i)
    {
        const auto& m = a.Modules()[i];
        const auto& n = b.Modules()[i];
        if (m.x != n.x || m.y != n.y || m.heightLevel != n.heightLevel || m.templateId != n.templateId
            || m.rotation != n.rotation || m.ports != n.ports || m.decorationSeed != n.decorationSeed) return false;
    }
    return true;
}

void VerifyMovement(const ModuleMap& map)
{
    bool ramp = false, flat = false, higher = false;
    std::size_t seamCount = 0;
    for (std::size_t i = 0; i < map.Modules().size(); ++i)
    {
        const auto& module = map.Modules()[i];
        Require(module.heightLevel >= 0, "default elevations start at zero");
        higher |= module.heightLevel > 1;
        const auto c = map.Center(i);
        Require(Near(map.Move(c, {5, -4}), {c.x + 5, c.y - 4}), "free movement inside the arena");
        const auto arena = map.Placed(i, ModuleMap::Template(module.templateId).arena);
        for (double x : {arena.left, c.x, arena.right})
            for (double y : {arena.bottom, c.y, arena.top})
            {
                const auto ground = map.Sample({x, y});
                Require(ground && ground->ramp < 0 && ground->elevation == map.Level(i), "arena is entirely flat");
            }
        for (const auto obstacle : ModuleMap::Template(module.templateId).obstacles)
        {
            const auto box = map.Placed(i, obstacle);
            const Point center{(box.left + box.right) * 0.5, (box.bottom + box.top) * 0.5};
            Require(!map.Sample(center), "rotated obstacle blocks player");
            const Point start{box.left - 1, center.y};
            if (map.Sample(start))
                Require(map.Move(start, {5, 0}).x <= box.left - characterRadius + tolerance, "dash cannot tunnel through obstacle");
        }
        for (int d = 0; d < 4; ++d)
        {
            const auto next = map.Neighbor(i, d);
            const auto x = directionX[d], y = directionY[d];
            if (next && map.Level(*next) == map.Level(i))
                Require(map.Seam(i, d) == SeamKind::Flat && (module.ports & Port(d)),
                    "all adjacent equal elevations become reciprocal flat seams");
            if (!(module.ports & Port(d)))
            {
                const auto blocked = map.Move(c, {x * moduleSize, y * moduleSize});
                const auto ground = map.Sample(blocked);
                Require(ground && ground->module == i, "closed or outer edge blocks a swept move");
                continue;
            }
            Require(next && (map.Modules()[*next].ports & Port(Opposite(d))), "bidirectional link");
            if (i < *next) ++seamCount;
            const auto target = map.Center(*next);
            Require(Near(map.Move(c, {target.x - c.x, target.y - c.y}), target), "open portal remains traversable");
            const auto edge = map.Edge(i, d);
            if (map.Seam(i, d) == SeamKind::Flat)
            {
                for (double lateral : {-14.5, -7.0, 0.0, 7.0, 14.5})
                {
                    const Point start{edge.x + y * lateral - x, edge.y - x * lateral - y};
                    const Point end{start.x + x * 2.0, start.y + y * 2.0};
                    Require(Near(map.Move(start, {x * 2.0, y * 2.0}), end),
                        "same-height seam is open across its width");
                }
                flat = true;
            }
            else
            {
                Require(std::abs(map.Level(i) - map.Level(*next)) == heightStep,
                    "every open ramp joins consecutive levels");
                const auto outsideDoor = Point{edge.x + y * 5 - x * 2, edge.y - x * 5 - y * 2};
                Require(map.Sample(outsideDoor) && map.Sample(map.Move(outsideDoor, {x * 5.0, y * 5.0}))->module == i,
                    "height change cannot be crossed outside the ramp width");
                const auto mid = map.Sample(edge);
                Require(mid && std::abs(mid->elevation - (map.Level(i) + map.Level(*next)) * 0.5) < tolerance,
                    "both ramp halves agree at the seam");
                const auto approach = map.Sample(map.Edge(i, d, 4.5));
                const auto oneMeterIn = map.Sample(map.Edge(i, d, 3.5));
                Require(approach && approach->ramp < 0 && oneMeterIn && oneMeterIn->ramp == d
                    && std::abs(std::abs(oneMeterIn->elevation - approach->elevation) - 1.0 / 3) < tolerance,
                    "ramp rises three metres over a nine-metre horizontal run");
                const auto p = map.Edge(i, d, 2);
                const auto side = map.Move(p, {y * 5.0, -x * 5.0});
                Require(std::abs((side.x-p.x) * y - (side.y-p.y) * x) <= portalHalfWidth - characterRadius + tolerance,
                    "cannot step off the side of a ramp");
                ramp = true;
            }
        }
    }
    Require(ramp && flat, "default worlds include level paths and elevation changes");
    Require(higher, "default worlds extend above the former height cap");
    Require(seamCount >= map.Modules().size(), "default worlds have at least one alternate route");
}
}

int main()
{
    std::uint64_t seed = 0;
    try
    {
        const auto first = ModuleMap::Generate({}, 0);
        const auto other = ModuleMap::Generate({}, 1);
        Require(!SameMap(first, other), "different seeds have different layouts or templates");
        Require(ModuleMap::RotatePorts(Port(North) | Port(West), 1) == (Port(East) | Port(North)), "rotation aligns port data");
        const auto rotated = ModuleMap::Rotate({0, 2, 1, 3}, 1);
        Require(rotated.left == 2 && rotated.right == 3 && rotated.bottom == -1 && rotated.top == 0,
            "rotation aligns obstacle geometry");
        for (; seed < 128; ++seed)
        {
            const auto map = ModuleMap::Generate({}, seed);
            Require(map.Modules().size() == 25 && map.Validate(), "default size and complete logical/physical validation");
            Require(SameMap(map, ModuleMap::Generate({}, seed)), "same seed generates the same map");
            VerifyMovement(map);
        }
        const auto expanded = ModuleMap::Generate({1, 41, 8000000000LL, {}}, 42);
        Require(expanded.Modules().size() == 41 && expanded.Validate()
            && std::any_of(expanded.Modules().begin(), expanded.Modules().end(),
                [](const auto& m) { return m.heightLevel == 8000000010LL; }), "uncapped levels extend with the graph");
        const auto sample = ModuleMap::Generate({}, 20261116);
        const auto highest = std::max_element(sample.Modules().begin(), sample.Modules().end(),
            [](const auto& a, const auto& b) { return a.heightLevel < b.heightLevel; });
        std::cout << "Default startup seed highest level: " << highest->heightLevel << '\n';
        Require(ModuleMap::Generate({1, 1, -45, 1}, 1).Validate(), "single-cell negative elevation");
        const auto plaza = ModuleMap::Generate({2, 2, 0, 1}, 7);
        Require(Near(plaza.Move({31, 31}, {2, 2}), {33, 33}), "four connected flat modules share a traversable corner");
        bool rejectedOverflow = false;
        try { ModuleMap::Generate({1, 2, (std::numeric_limits<std::int64_t>::max)(), {}}, 7); }
        catch (const std::overflow_error&) { rejectedOverflow = true; }
        Require(rejectedOverflow, "height overflow is detected before storing the level");
        Require(StrikeContains(Strike::Slash, {}, {1, 0}, {2, 1})
            && !StrikeContains(Strike::Slash, {}, {1, 0}, {-2, 1})
            && StrikeContains(Strike::Pierce, {}, {1, 0}, {6, 0.5})
            && !StrikeContains(Strike::Pierce, {}, {1, 0}, {6, 1.1})
            && StrikeContains(Strike::Hit, {}, {1, 0}, {-2, 0})
            && !StrikeContains(Strike::Hit, {}, {1, 0}, {-4, 0}), "three attack footprints");
        std::cout << "Module map tests passed for 128 seeds.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Module map test failed at seed " << seed << ": " << error.what() << '\n';
        return 1;
    }
}
