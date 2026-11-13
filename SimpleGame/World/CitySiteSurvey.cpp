#include "CitySiteSurvey.h"
#include "EnvironmentInspection.h"
#include "TerrainPresentation.h"
#include "ViewProjection.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>

namespace world
{
namespace
{
constexpr int plotWidth = kCitySurveyWidth;
constexpr int plotCount = plotWidth * plotWidth;
constexpr std::size_t minimumSitePlots = 16, maximumSites = 12;
constexpr float maximumPlotRelief = 4;
constexpr float maximumRoadGrade = 0.04f, maximumRampGrade = 0.10f;
constexpr float maximumBridgeSpan = 192, bridgeClearance = 3, approachLength = 32;
constexpr float rampCostMultiplier = 1.35f, bridgeFixedCost = 96, bridgeCostPerMeter = 2;
constexpr int profileStep = 4;
constexpr float maximumCrossGrade = 0.12f;
constexpr std::size_t sectionSamples = 5;
constexpr float sectionSpacing = kCityRoadWidth / (sectionSamples - 1);

bool ValidSample(const EnvironmentSample& sample)
{
    return std::isfinite(sample.height) && std::isfinite(sample.slope) && sample.slope >= 0
        && std::isfinite(sample.waterCoverage) && sample.waterCoverage >= 0 && sample.waterCoverage <= 1
        && (sample.waterCoverage == 0 || std::isfinite(sample.waterHeight));
}

double Difference(std::int64_t a, std::int64_t b)
{
    if (a >= b) return static_cast<double>(static_cast<std::uint64_t>(a) - static_cast<std::uint64_t>(b));
    return -static_cast<double>(static_cast<std::uint64_t>(b) - static_cast<std::uint64_t>(a));
}

struct ProfilePoint
{
    WorldPosition position;
    std::array<EnvironmentSample, sectionSamples> section;
    float distance = 0;
    const EnvironmentSample& Center() const { return section[sectionSamples / 2]; }
    bool Wet() const
    {
        return std::any_of(section.begin(), section.end(), [](const auto& sample) { return sample.waterCoverage > 0; });
    }
    bool CrossSloped() const
    {
        for (std::size_t i = 1; i < section.size(); ++i)
            if (std::abs(section[i].height - section[i - 1].height) > maximumCrossGrade * sectionSpacing)
                return true;
        return false;
    }
};

bool DryApproach(const std::vector<ProfilePoint>& profile, int bank, int direction, float deckLift)
{
    const auto lift = [&](int index)
    {
        const float distance = std::abs(profile[index].distance - profile[bank].distance);
        return deckLift * (std::max)(0.0f, 1 - distance / approachLength);
    };
    for (int index = bank; index >= 0 && index < static_cast<int>(profile.size()); index += direction)
    {
        const auto& point = profile[index];
        if (point.Wet() || point.CrossSloped()) return false;
        if (index != bank)
        {
            const auto& previous = profile[index - direction];
            for (std::size_t i = 0; i < sectionSamples; ++i)
            {
                const float rise = point.section[i].height - previous.section[i].height + lift(index) - lift(index - direction);
                if (std::abs(rise) > maximumRampGrade * std::abs(point.distance - previous.distance)) return false;
            }
        }
        if (std::abs(point.distance - profile[bank].distance) >= approachLength) return true;
    }
    return false;
}
CityConnection AssessConnection(WorldPosition from, WorldPosition to, const TerrainSampler& sampleAt,
    bool allowBridge)
{
    CityConnection result;
    result.from = from;
    result.to = to;
    const double dx = Difference(to.x, from.x), dz = Difference(to.z, from.z);
    const double length = std::hypot(dx, dz);
    constexpr double maximumLength = plotWidth * kCityPlotMeters * 1.42;
    if (length < 1 || length > maximumLength) return result;

    const auto steps = static_cast<int>(std::ceil(length / profileStep));
    std::vector<ProfilePoint> profile;
    profile.reserve(static_cast<std::size_t>(steps) + 1);
    int firstObstacle = steps + 1, lastObstacle = -1;
    bool needsRamp = false;
    for (int i = 0; i <= steps; ++i)
    {
        const double t = static_cast<double>(i) / steps;
        ProfilePoint point;
        if (!TryMove(from, std::llround(dx * t), std::llround(dz * t), point.position)) return result;
        for (std::size_t lane = 0; lane < sectionSamples; ++lane)
        {
            const double offset = static_cast<double>(lane) * sectionSpacing - kCityRoadWidth * 0.5;
            WorldPosition position;
            if (!TryMove(point.position, std::llround(-dz / length * offset), std::llround(dx / length * offset), position)
                || !sampleAt(position, point.section[lane]) || !ValidSample(point.section[lane])) return result;
        }
        if (point.Wet() || point.CrossSloped())
        {
            firstObstacle = (std::min)(firstObstacle, i);
            lastObstacle = i;
        }
        if (!profile.empty())
        {
            const auto& previous = profile.back();
            const auto segmentLength = static_cast<float>(std::hypot(
                Difference(point.position.x, previous.position.x), Difference(point.position.z, previous.position.z)));
            if (segmentLength <= 0) return result;
            point.distance = previous.distance + segmentLength;
            float grade = 0;
            for (std::size_t lane = 0; lane < sectionSamples; ++lane)
                grade = (std::max)(grade, std::abs(point.section[lane].height - previous.section[lane].height) / segmentLength);
            needsRamp |= grade > maximumRoadGrade;
            if (grade > maximumRampGrade)
            {
                firstObstacle = (std::min)(firstObstacle, i - 1);
                lastObstacle = i;
            }
        }
        profile.push_back(point);
    }
    if (lastObstacle < 0)
    {
        result.kind = needsRamp ? CityConnectionKind::Ramp : CityConnectionKind::Road;
        return result;
    }

    result.kind = CityConnectionKind::Blocked;
    if (!allowBridge) return result;
    for (int left = firstObstacle; left >= 0; --left)
    {
        const auto& start = profile[left];
        if (profile[lastObstacle].distance - start.distance > maximumBridgeSpan) break;
        if (start.Wet() || start.CrossSloped()) continue;
        for (int right = (std::max)(lastObstacle, left + 1); right <= steps; ++right)
        {
            const auto& end = profile[right];
            const float span = end.distance - start.distance;
            if (span > maximumBridgeSpan || (result.bridgeSpan > 0 && span >= result.bridgeSpan)) break;
            if (end.Wet() || end.CrossSloped()) continue;
            const float rise = end.Center().height - start.Center().height;
            if (std::abs(rise) > maximumRampGrade * span) continue;

            float lift = 0;
            bool crossesGap = false;
            for (int i = left; i <= right; ++i)
            {
                const auto& point = profile[i];
                const float deck = start.Center().height + rise * (point.distance - start.distance) / span;
                for (const auto& sample : point.section)
                {
                    const bool wet = sample.waterCoverage > 0;
                    const float minimum = wet ? (std::max)(sample.height, sample.waterHeight + bridgeClearance)
                        : sample.height;
                    lift = (std::max)(lift, minimum - deck);
                    crossesGap |= wet || deck - sample.height >= bridgeClearance;
                }
            }
            if (!crossesGap || !DryApproach(profile, left, -1, lift) || !DryApproach(profile, right, 1, lift)) continue;
            result.kind = CityConnectionKind::Bridge;
            result.bridgeFrom = start.position;
            result.bridgeTo = end.position;
            result.bridgeSpan = span;
            result.deckStartHeight = start.Center().height + lift;
            result.deckEndHeight = end.Center().height + lift;
            result.segments.clear();
            const auto approach = [&](int first, int last, int bank)
            {
                const auto liftAt = [&](int point)
                {
                    const float distance = std::abs(profile[point].distance - profile[bank].distance);
                    return lift * (std::max)(0.0f, 1 - distance / approachLength);
                };
                for (int i = first; i < last; ++i)
                {
                    const auto& a = profile[i];
                    const auto& b = profile[i + 1];
                    float rise = 0;
                    for (std::size_t lane = 0; lane < sectionSamples; ++lane)
                        rise = (std::max)(rise, std::abs(b.section[lane].height - a.section[lane].height
                            + liftAt(i + 1) - liftAt(i)));
                    const auto kind = rise > maximumRoadGrade * (b.distance - a.distance)
                        ? CityConnectionKind::Ramp : CityConnectionKind::Road;
                    result.segments.push_back({a.position, b.position, kind, liftAt(i), liftAt(i + 1), true});
                }
            };
            approach(0, left, left);
            result.segments.push_back({start.position, end.position, CityConnectionKind::Bridge});
            approach(right, steps, right);
        }
    }
    return result;
}

struct RoadEdge
{
    int target;
    float cost;
    CityConnectionKind kind;
};
struct BridgeEdge
{
    int from, to;
    float cost;
    CityConnection crossing;
};
using RoadGraph = std::vector<std::vector<RoadEdge>>;
constexpr std::array<std::pair<int, int>, 4> roadAxes{{{1, 0}, {0, 1}, {1, 1}, {-1, 1}}};

void AddGroundEdge(RoadGraph& roads, int from, int to, int dx, int dz, CityConnectionKind kind)
{
    if (kind != CityConnectionKind::Road && kind != CityConnectionKind::Ramp) return;
    const float length = kCityPlotMeters * (dx && dz ? std::sqrt(2.0f) : 1.0f);
    const float cost = length * (kind == CityConnectionKind::Ramp ? rampCostMultiplier : 1.0f);
    roads[from].push_back({to, cost, kind});
    roads[to].push_back({from, cost, kind});
}

constexpr float unreachable = (std::numeric_limits<float>::infinity)();
struct RoadPath
{
    float cost = unreachable;
    int previous = -1;
    CityConnectionKind kind = CityConnectionKind::Road;
};

std::vector<RoadPath> FindGroundPaths(const RoadGraph& roads, const std::vector<int>& entrances,
    const std::atomic_bool& cancel)
{
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> frontier;
    std::vector<RoadPath> paths(roads.size());
    for (const int entry : entrances)
    {
        paths[entry].cost = 0;
        frontier.emplace(0.0f, entry);
    }
    while (!frontier.empty() && !cancel.load())
    {
        const auto [cost, current] = frontier.top();
        frontier.pop();
        if (cost != paths[current].cost) continue;
        for (const auto& edge : roads[current])
        {
            const float nextCost = cost + edge.cost;
            if (nextCost >= paths[edge.target].cost) continue;
            paths[edge.target] = {nextCost, current, edge.kind};
            frontier.emplace(nextCost, edge.target);
        }
    }
    return paths;
}

constexpr int Neighbor(int node, int dx, int dz)
{
    const int x = node % plotWidth + dx, z = node / plotWidth + dz;
    return x >= 0 && x < plotWidth && z >= 0 && z < plotWidth ? z * plotWidth + x : -1;
}

void RoundRoadCorners(std::vector<CityRouteSegment>& segments, const TerrainSampler& sampleAt)
{
    if (segments.size() < 2) return;
    std::vector<CityRouteSegment> rounded;
    rounded.reserve(segments.size());
    auto incoming = segments.front();
    for (std::size_t i = 1; i < segments.size(); ++i)
    {
        auto outgoing = segments[i];
        const auto corner = incoming.to;
        const double ax = Difference(incoming.from.x, corner.x), az = Difference(incoming.from.z, corner.z);
        const double bx = Difference(outgoing.to.x, corner.x), bz = Difference(outgoing.to.z, corner.z);
        const auto a = std::hypot(ax, az), b = std::hypot(bx, bz);
        constexpr double turnTrim = 12;
        // Retain the checked straight geometry of bridge decks and approaches.
        if (incoming.kind != CityConnectionKind::Bridge && outgoing.kind != CityConnectionKind::Bridge
            && !incoming.bridgeApproach && !outgoing.bridgeApproach
            && a >= 2 * turnTrim && b >= 2 * turnTrim && std::abs(ax * bz - az * bx) > 1)
        {
            std::vector<CityRouteSegment> curve;
            WorldPosition start, previous;
            bool valid = true;
            constexpr int curveSteps = 6;
            for (int step = 0; step <= curveSteps; ++step)
            {
                const double t = static_cast<double>(step) / curveSteps;
                const double u = 1 - t;
                WorldPosition point;
                if (!TryMove(corner, std::llround(turnTrim * (ax / a * u * u + bx / b * t * t)),
                    std::llround(turnTrim * (az / a * u * u + bz / b * t * t)), point))
                {
                    valid = false;
                    break;
                }
                if (step == 0) start = point;
                else if (point.x != previous.x || point.z != previous.z)
                {
                    const auto kind = AssessConnection(previous, point, sampleAt, false).kind;
                    if (kind != CityConnectionKind::Road && kind != CityConnectionKind::Ramp)
                    {
                        valid = false;
                        break;
                    }
                    curve.push_back({previous, point, kind});
                }
                previous = point;
            }
            if (valid && !curve.empty())
            {
                incoming.to = start;
                outgoing.from = previous;
                rounded.push_back(incoming);
                rounded.insert(rounded.end(), curve.begin(), curve.end());
                incoming = outgoing;
                continue;
            }
        }
        rounded.push_back(incoming);
        incoming = outgoing;
    }
    rounded.push_back(incoming);
    segments = std::move(rounded);
}

bool RouteCitySites(CitySiteSurvey& survey, const std::vector<WorldPosition>& nodes,
    const std::vector<std::vector<int>>& entrances, const TerrainSampler& sampleAt, const std::atomic_bool& cancel)
{
    if (entrances.size() < 2) return true;
    constexpr int directions = static_cast<int>(roadAxes.size());
    RoadGraph roads(plotCount);
    std::vector<BridgeEdge> bridges;
    std::vector<std::array<CityConnectionKind, directions>> segments(plotCount);
    for (auto& segment : segments) segment.fill(CityConnectionKind::Unavailable);
    bool missingTerrain = false;
    const auto passable = [](CityConnectionKind kind)
    { return kind == CityConnectionKind::Road || kind == CityConnectionKind::Ramp; };
    for (int node = 0; node < plotCount; ++node)
    {
        if (cancel.load()) return false;
        for (int axis = 0; axis < directions; ++axis)
        {
            const auto [dx, dz] = roadAxes[axis];
            const int next = Neighbor(node, dx, dz);
            if (next < 0) continue;
            const auto kind = AssessConnection(nodes[node], nodes[next], sampleAt, false).kind;
            segments[node][axis] = kind;
            missingTerrain |= kind == CityConnectionKind::Unavailable;
            AddGroundEdge(roads, node, next, dx, dz, kind);
        }
    }
    for (int bank = 0; bank < plotCount; ++bank)
    {
        if (cancel.load()) return false;
        for (int axis = 0; axis < directions; ++axis)
        {
            const auto [dx, dz] = roadAxes[axis];
            const int start = Neighbor(bank, -dx, -dz);
            if (start < 0 || !passable(segments[start][axis])
                || segments[bank][axis] != CityConnectionKind::Blocked) continue;
            const float step = kCityPlotMeters * (dx && dz ? std::sqrt(2.0f) : 1.0f);
            for (int offset = 1; (offset - 1) * step <= maximumBridgeSpan; ++offset)
            {
                const int otherBank = Neighbor(bank, dx * offset, dz * offset);
                if (otherBank < 0 || segments[otherBank][axis] == CityConnectionKind::Unavailable) break;
                if (!passable(segments[otherBank][axis])) continue;
                const int end = Neighbor(otherBank, dx, dz);
                // Reserve a dry segment beyond each bank for the bridge approaches.
                auto crossing = AssessConnection(nodes[start], nodes[end], sampleAt, true);
                missingTerrain |= crossing.kind == CityConnectionKind::Unavailable;
                if (crossing.kind == CityConnectionKind::Bridge)
                {
                    const float length = step * (offset + 2);
                    const float cost = length + bridgeFixedCost + bridgeCostPerMeter * crossing.bridgeSpan;
                    bridges.push_back({start, end, cost, std::move(crossing)});
                }
            }
        }
    }

    std::vector<std::vector<RoadPath>> paths;
    for (const auto& gates : entrances)
    {
        paths.push_back(FindGroundPaths(roads, gates, cancel));
        if (cancel.load()) return false;
    }
    for (std::size_t from = 0; from < paths.size(); ++from)
        for (std::size_t to = from + 1; to < paths.size(); ++to)
        {
            if (cancel.load()) return false;
            int roadEnd = -1, bridgeStart = -1, bridgeEnd = -1;
            float groundCost = unreachable, bridgeCost = unreachable;
            const CityConnection* crossing = nullptr;
            for (const int end : entrances[to])
            {
                if (paths[from][end].cost >= groundCost) continue;
                groundCost = paths[from][end].cost;
                roadEnd = end;
            }
            for (const auto& bridge : bridges)
            {
                const auto consider = [&](int start, int end)
                {
                    const float cost = paths[from][start].cost + bridge.cost + paths[to][end].cost;
                    if (cost >= bridgeCost) return;
                    bridgeCost = cost;
                    crossing = &bridge.crossing;
                    bridgeStart = start;
                    bridgeEnd = end;
                };
                consider(bridge.from, bridge.to);
                consider(bridge.to, bridge.from);
            }
            CityConnection result;
            if (crossing && bridgeCost < groundCost)
            {
                result.kind = crossing->kind;
                result.bridgeFrom = crossing->bridgeFrom;
                result.bridgeTo = crossing->bridgeTo;
                result.bridgeSpan = crossing->bridgeSpan;
                result.deckStartHeight = crossing->deckStartHeight;
                result.deckEndHeight = crossing->deckEndHeight;
                result.segments = crossing->segments;
                if (bridgeStart != -1 && (nodes[bridgeStart].x != crossing->from.x
                    || nodes[bridgeStart].z != crossing->from.z))
                {
                    std::swap(result.bridgeFrom, result.bridgeTo);
                    std::swap(result.deckStartHeight, result.deckEndHeight);
                    std::reverse(result.segments.begin(), result.segments.end());
                    for (auto& segment : result.segments)
                    {
                        std::swap(segment.from, segment.to);
                        std::swap(segment.startLift, segment.endLift);
                    }
                }
            }
            else result.kind = missingTerrain ? CityConnectionKind::Unavailable : CityConnectionKind::Blocked;
            result.fromSite = from;
            result.toSite = to;
            if (roadEnd >= 0) result.groundRouteCost = groundCost;
            if (crossing) result.bridgeRouteCost = bridgeCost;

            const auto append = [&](int start, const std::vector<RoadPath>& path, bool forward)
            {
                std::vector<CityRouteSegment> segments;
                for (int node = start; path[node].previous >= 0; node = path[node].previous)
                {
                    const int previous = path[node].previous;
                    const auto kind = path[node].kind;
                    segments.push_back(forward ? CityRouteSegment{nodes[previous], nodes[node], kind}
                        : CityRouteSegment{nodes[node], nodes[previous], kind});
                    if (result.kind == CityConnectionKind::Road && kind == CityConnectionKind::Ramp)
                        result.kind = CityConnectionKind::Ramp;
                }
                if (forward) result.segments.insert(result.segments.begin(), segments.rbegin(), segments.rend());
                else result.segments.insert(result.segments.end(), segments.begin(), segments.end());
            };
            if (result.kind == CityConnectionKind::Bridge)
            {
                append(bridgeStart, paths[from], true);
                append(bridgeEnd, paths[to], false);
            }
            else if (roadEnd >= 0)
            {
                result.kind = CityConnectionKind::Road;
                append(roadEnd, paths[from], true);
            }
            if (!result.segments.empty())
            {
                RoundRoadCorners(result.segments, sampleAt);
                if (result.kind == CityConnectionKind::Road && std::any_of(result.segments.begin(), result.segments.end(),
                    [](const auto& segment) { return segment.kind == CityConnectionKind::Ramp; }))
                    result.kind = CityConnectionKind::Ramp;
                result.waypoints.push_back(result.segments.front().from);
                for (const auto& segment : result.segments) result.waypoints.push_back(segment.to);
                result.from = result.waypoints.front();
                result.to = result.waypoints.back();
            }
            survey.connections.push_back(std::move(result));
        }
    return true;
}

bool PlanInternalRoads(CitySiteSurvey& survey, WorldPosition origin, const std::vector<WorldPosition>& nodes,
    const std::vector<int>& owners, const TerrainSampler& sampleAt, const std::atomic_bool& cancel)
{
    if (survey.sites.empty()) return !cancel.load();
    RoadGraph roads(plotCount);
    for (int node = 0; node < plotCount; ++node)
    {
        if (cancel.load()) return false;
        const int owner = owners[node];
        if (owner < 0) continue;
        for (const auto& [dx, dz] : roadAxes)
        {
            const int next = Neighbor(node, dx, dz);
            if (next < 0 || owners[next] != owner) continue;
            if (dx && dz && (owners[Neighbor(node, dx, 0)] != owner || owners[Neighbor(node, 0, dz)] != owner)) continue;
            const auto kind = AssessConnection(nodes[node], nodes[next], sampleAt, false).kind;
            AddGroundEdge(roads, node, next, dx, dz, kind);
        }
    }
    const auto indexAt = [&](WorldPosition position)
    {
        const auto x = static_cast<int>(Difference(position.x, origin.x)) / kCityPlotMeters;
        const auto z = static_cast<int>(Difference(position.z, origin.z)) / kCityPlotMeters;
        return z * plotWidth + x;
    };
    std::vector<bool> externalNodes(plotCount);
    for (const auto& connection : survey.connections)
        for (const auto& segment : connection.segments)
        {
            if (segment.kind == CityConnectionKind::Bridge || segment.bridgeApproach) continue;
            for (const auto point : {segment.from, segment.to})
            {
                const auto index = indexAt(point);
                if (index >= 0 && index < plotCount && nodes[index].x == point.x && nodes[index].z == point.z)
                    externalNodes[index] = true;
            }
        }
    // Bridge approaches can begin at a gate. Use the selected gates even when the
    // adjoining external path has no unraised road segment inside this site.
    for (const auto& connection : survey.connections)
        if (!connection.segments.empty())
            for (const auto point : {connection.from, connection.to}) externalNodes[indexAt(point)] = true;

    constexpr float minimumBranchCost = 96, maximumBranchCost = 256;
    constexpr std::size_t maximumBranches = 16, plotsPerBranch = 24;
    for (std::size_t siteIndex = 0; siteIndex < survey.sites.size(); ++siteIndex)
    {
        auto& site = survey.sites[siteIndex];
        std::vector<int> junctions;
        for (const auto position : site.plots)
        {
            const int node = indexAt(position);
            if (externalNodes[node]) junctions.push_back(node);
        }
        const bool hasExternalRoad = !junctions.empty();
        if (!hasExternalRoad)
        {
            int start = -1;
            double distance = unreachable;
            for (const auto position : site.plots)
            {
                const int node = indexAt(position);
                if (roads[node].empty()) continue;
                const auto candidate = std::hypot(Difference(position.x, site.center.x), Difference(position.z, site.center.z));
                if (candidate >= distance) continue;
                start = node;
                distance = candidate;
            }
            if (start < 0) continue;
            junctions.push_back(start);
        }
        const auto budget = (std::min)(maximumBranches, (site.plots.size() + plotsPerBranch - 1) / plotsPerBranch);
        for (std::size_t branch = 0; branch < budget; ++branch)
        {
            const auto paths = FindGroundPaths(roads, junctions, cancel);
            if (cancel.load()) return false;
            int target = -1;
            float furthest = branch == 0 && !hasExternalRoad ? 0.0f : minimumBranchCost;
            for (const auto position : site.plots)
            {
                const int node = indexAt(position);
                const auto cost = paths[node].cost;
                if (cost <= furthest || cost == unreachable) continue;
                target = node;
                furthest = cost;
            }
            if (target < 0) break;
            while (paths[target].cost > maximumBranchCost) target = paths[target].previous;

            CityConnection road;
            road.fromSite = road.toSite = siteIndex;
            road.kind = CityConnectionKind::Road;
            road.to = nodes[target];
            road.groundRouteCost = paths[target].cost;
            int node = target;
            for (; paths[node].previous >= 0; node = paths[node].previous)
            {
                const auto& path = paths[node];
                road.segments.push_back({nodes[path.previous], nodes[node], path.kind});
                if (path.kind == CityConnectionKind::Ramp) road.kind = path.kind;
            }
            road.from = nodes[node];
            std::reverse(road.segments.begin(), road.segments.end());
            // Keep every graph junction on the centerline for later branches.
            site.internalRoads.push_back(std::move(road));
            for (node = target; paths[node].previous >= 0; node = paths[node].previous) junctions.push_back(node);
        }
    }
    return true;
}
}

CityConnection AssessCityConnection(WorldPosition from, WorldPosition to, const TerrainSampler& sampleAt)
{
    return AssessConnection(from, to, sampleAt, true);
}

std::vector<CityRoadStrip> BuildCityRoadStrips(const CityConnection& connection)
{
    std::vector<CityRoadStrip> strips;
    const auto& segments = connection.segments;
    const auto normal = [](const CityRouteSegment& segment)
    {
        const double x = Difference(segment.to.x, segment.from.x), z = Difference(segment.to.z, segment.from.z);
        const double length = std::hypot(x, z);
        return length > 0 ? GroundOffset{static_cast<float>(-z / length), static_cast<float>(x / length)} : GroundOffset{};
    };
    const auto joint = [](GroundOffset a, GroundOffset b)
    {
        const float x = a.x + b.x, z = a.z + b.z;
        const float length = std::hypot(x, z);
        return length > 0.001f ? GroundOffset{x / length, z / length} : a;
    };
    for (std::size_t i = 0; i < segments.size(); ++i)
    {
        const auto& segment = segments[i];
        const bool bridge = segment.kind == CityConnectionKind::Bridge;
        const auto side = normal(segment);
        if (side.x == 0 && side.z == 0) continue;
        const auto first = i ? joint(normal(segments[i - 1]), side) : side;
        const auto last = i + 1 < segments.size() ? joint(side, normal(segments[i + 1])) : side;
        const auto dx = Difference(segment.to.x, segment.from.x), dz = Difference(segment.to.z, segment.from.z);
        const int steps = bridge ? 1 : static_cast<int>(std::ceil(std::hypot(dx, dz) / profileStep));
        const auto crossSection = [&](int step, std::array<WorldPosition, 2>& edges)
        {
            const double t = static_cast<double>(step) / steps;
            const auto offset = step == 0 ? first : step == steps ? last : side;
            constexpr float halfWidth = kCityRoadWidth * 0.5f;
            const auto x = std::llround(dx * t), z = std::llround(dz * t);
            const auto acrossX = std::llround(offset.x * halfWidth), acrossZ = std::llround(offset.z * halfWidth);
            return TryMove(segment.from, x + acrossX, z + acrossZ, edges[0])
                && TryMove(segment.from, x - acrossX, z - acrossZ, edges[1]);
        };
        const float start = bridge ? connection.deckStartHeight : segment.startLift;
        const float end = bridge ? connection.deckEndHeight : segment.endLift;
        const auto height = [&](int point) { return start + (end - start) * point / steps; };
        std::array<WorldPosition, 2> a, b;
        if (!crossSection(0, a)) continue;
        for (int step = 1; step <= steps; ++step)
        {
            if (!crossSection(step, b)) break;
            strips.push_back({{a[0], b[0], b[1], a[1]}, {height(step - 1), height(step)}, segment.kind});
            a = b;
        }
    }
    return strips;
}

namespace
{
constexpr int lotCell = kCityLotCellMeters;
constexpr int cellsPerPlot = kCityPlotMeters / lotCell;
constexpr int lotGridWidth = plotWidth * cellsPerPlot;
constexpr int lotCellArea = lotCell * lotCell;

// Test each rendered triangle against the cell using separating axes.
bool OverlapsCell(const std::array<GroundOffset, 3>& triangle, int x, int z)
{
    const GroundOffset center{(x + 0.5f) * lotCell, (z + 0.5f) * lotCell};
    const auto overlaps = [&](float dx, float dz)
    {
        const float middle = center.x * dx + center.z * dz;
        const float extent = (std::abs(dx) + std::abs(dz)) * (lotCell * 0.5f);
        const auto projection = [&](GroundOffset point) { return point.x * dx + point.z * dz; };
        const auto [low, high] = std::minmax({projection(triangle[0]), projection(triangle[1]), projection(triangle[2])});
        return low < middle + extent && high > middle - extent;
    };
    const auto a = triangle[0], b = triangle[1], c = triangle[2];
    if ((b.x - a.x) * (c.z - a.z) == (b.z - a.z) * (c.x - a.x)) return false;
    return overlaps(1, 0) && overlaps(0, 1)
        && overlaps(a.z - b.z, b.x - a.x) && overlaps(b.z - c.z, c.x - b.x)
        && overlaps(c.z - a.z, a.x - c.x);
}

bool PlanBuildingLots(CitySiteSurvey& survey, WorldPosition origin, const std::vector<int>& plotOwners,
    const TerrainSampler& sampleAt, const std::atomic_bool& cancel)
{
    if (survey.sites.empty()) return !cancel.load();
    struct Cell { bool reserved = false, groundRoad = false, assigned = false; };
    std::vector<Cell> cells(lotGridWidth * lotGridWidth);
    const auto inside = [](int x, int z)
    { return x >= 0 && x < lotGridWidth && z >= 0 && z < lotGridWidth; };
    const auto at = [&](int x, int z) -> Cell& { return cells[z * lotGridWidth + x]; };
    const auto owner = [&](int x, int z) { return plotOwners[(z / cellsPerPlot) * plotWidth + x / cellsPerPlot]; };
    const auto reserveRoad = [&](const CityConnection& connection)
    {
        if (cancel.load()) return false;
        for (const auto& strip : BuildCityRoadStrips(connection))
        {
            std::array<GroundOffset, 4> points;
            int minX = lotGridWidth, minZ = lotGridWidth, maxX = -1, maxZ = -1;
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                const auto x = static_cast<int>(Difference(strip.corners[i].x, origin.x));
                const auto z = static_cast<int>(Difference(strip.corners[i].z, origin.z));
                points[i] = {static_cast<float>(x), static_cast<float>(z)};
                minX = (std::min)(minX, static_cast<int>(FloorDiv(x, lotCell)));
                minZ = (std::min)(minZ, static_cast<int>(FloorDiv(z, lotCell)));
                maxX = (std::max)(maxX, static_cast<int>(FloorDiv(x, lotCell)));
                maxZ = (std::max)(maxZ, static_cast<int>(FloorDiv(z, lotCell)));
            }
            for (int z = (std::max)(0, minZ); z <= (std::min)(lotGridWidth - 1, maxZ); ++z)
                for (int x = (std::max)(0, minX); x <= (std::min)(lotGridWidth - 1, maxX); ++x)
                    if (OverlapsCell({points[0], points[1], points[2]}, x, z)
                        || OverlapsCell({points[0], points[2], points[3]}, x, z))
                    {
                        at(x, z).reserved = true;
                        at(x, z).groundRoad |= strip.kind != CityConnectionKind::Bridge;
                    }
        }
        return true;
    };
    for (const auto& connection : survey.connections)
        if (!reserveRoad(connection)) return false;
    for (const auto& site : survey.sites)
        for (const auto& road : site.internalRoads)
            if (!reserveRoad(road)) return false;

    constexpr int minimum = 2, maximum = 4;
    constexpr std::array<std::pair<int, int>, 4> directions{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    for (int z = 0; z < lotGridWidth; ++z)
    {
        if (cancel.load()) return false;
        for (int x = 0; x < lotGridWidth; ++x)
        {
            const int siteIndex = owner(x, z);
            if (siteIndex < 0) continue;
            auto& site = survey.sites[siteIndex];
            if (at(x, z).reserved)
            {
                site.roadReservedArea += lotCellArea;
                continue;
            }
            if (at(x, z).assigned) continue;

            int bestWidth = 0, bestDepth = 0, bestX = 0, bestZ = 0;
            const auto buildable = [&](int px, int pz)
            { return inside(px, pz) && owner(px, pz) == siteIndex && !at(px, pz).reserved && !at(px, pz).assigned; };
            for (const auto& [dx, dz] : directions)
            {
                if (!inside(x - dx, z - dz) || !at(x - dx, z - dz).groundRoad) continue;
                const int alongX = std::abs(dz), alongZ = std::abs(dx);
                for (int width = minimum; width <= maximum; ++width)
                    for (int depth = minimum; depth <= maximum; ++depth)
                    {
                        if (width * depth <= bestWidth * bestDepth) continue;
                        bool valid = true;
                        float low = (std::numeric_limits<float>::max)(), high = std::numeric_limits<float>::lowest();
                        for (int w = 0; w < width && valid; ++w)
                        {
                            const int frontX = x + w * alongX, frontZ = z + w * alongZ;
                            if (!inside(frontX - dx, frontZ - dz) || !at(frontX - dx, frontZ - dz).groundRoad)
                            { valid = false; break; }
                            for (int d = 0; d < depth; ++d)
                            {
                                const int px = frontX + d * dx, pz = frontZ + d * dz;
                                WorldPosition point;
                                EnvironmentSample sample;
                                if (!buildable(px, pz)
                                    || !TryMove(origin, px * lotCell + lotCell / 2, pz * lotCell + lotCell / 2, point)
                                    || !sampleAt(point, sample) || !ValidSample(sample)
                                    || sample.waterCoverage > 0 || sample.slope > SiteConstraints{}.maximumSlope)
                                { valid = false; break; }
                                low = (std::min)(low, sample.height);
                                high = (std::max)(high, sample.height);
                            }
                        }
                        if (!valid || high - low > maximumPlotRelief) continue;
                        bestWidth = width; bestDepth = depth; bestX = dx; bestZ = dz;
                    }
            }
            if (!bestWidth) continue;
            const int farX = x + (bestWidth - 1) * std::abs(bestZ) + (bestDepth - 1) * bestX;
            const int farZ = z + (bestWidth - 1) * std::abs(bestX) + (bestDepth - 1) * bestZ;
            const int minX = (std::min)(x, farX), minZ = (std::min)(z, farZ);
            const int maxX = (std::max)(x, farX), maxZ = (std::max)(z, farZ);
            CityBuildingLot lot;
            if (!TryMove(origin, minX * lotCell, minZ * lotCell, lot.minimum)
                || !TryMove(origin, (maxX + 1) * lotCell, (maxZ + 1) * lotCell, lot.maximum)) continue;
            lot.frontageMeters = bestWidth * lotCell;
            for (int pz = minZ; pz <= maxZ; ++pz)
                for (int px = minX; px <= maxX; ++px) at(px, pz).assigned = true;
            site.lotArea += bestWidth * bestDepth * lotCellArea;
            site.lots.push_back(lot);
        }
    }
    return true;
}
}

CitySiteSurvey SurveyCitySites(WorldPosition center, const TerrainSampler& sampleAt, const std::atomic_bool& cancel)
{
    constexpr int halfWidth = plotWidth * kCityPlotMeters / 2;
    constexpr SiteConstraints constraints{0.15f, maximumPlotRelief, 0};
    static_assert(kCityPlotMeters == 2 * kTerraceCellMeters);
    struct Plot
    {
        WorldPosition position;
        std::array<float, 4> heights{};
        bool eligible = false;
    };
    std::vector<Plot> plots(plotCount);
    WorldPosition origin;
    if (!TryMove(center, -halfWidth - FloorMod(center.x, kCityPlotMeters),
        -halfWidth - FloorMod(center.z, kCityPlotMeters), origin)) return {};
    for (int i = 0; i < plotCount; ++i)
    {
        if (cancel.load()) return {CitySurveyStatus::Canceled, {}, {}};
        auto& plot = plots[i];
        if (!TryMove(origin, (i % plotWidth) * kCityPlotMeters + kCityPlotMeters / 2,
            (i / plotWidth) * kCityPlotMeters + kCityPlotMeters / 2, plot.position)) return {};
        GroundProfile profile;
        profile.minimumHeight = (std::numeric_limits<float>::max)();
        profile.maximumHeight = std::numeric_limits<float>::lowest();
        std::size_t corner = 0;
        constexpr int offset = static_cast<int>(kTerraceCellMeters / 2);
        for (int dz : {-offset, offset}) for (int dx : {-offset, offset})
        {
            WorldPosition point;
            EnvironmentSample sample;
            if (!TryMove(plot.position, dx, dz, point) || !sampleAt(point, sample) || !ValidSample(sample)) return {};
            profile.minimumHeight = (std::min)(profile.minimumHeight, sample.height);
            profile.maximumHeight = (std::max)(profile.maximumHeight, sample.height);
            profile.maximumSlope = (std::max)(profile.maximumSlope, sample.slope);
            profile.waterFraction += sample.waterCoverage / 4;
            plot.heights[corner++] = sample.height;
        }
        plot.eligible = AssessSite(profile, constraints).Suitable();
    }

    std::vector<std::vector<int>> regions;
    std::vector<bool> visited(plotCount);
    for (int i = 0; i < plotCount; ++i)
    {
        if (cancel.load()) return {CitySurveyStatus::Canceled, {}, {}};
        if (visited[i] || !plots[i].eligible) continue;
        std::vector<int> region{i};
        visited[i] = true;
        bool hasBlock = false;
        const auto connects = [&](int from, int to)
        {
            if (!plots[from].eligible || !plots[to].eligible) return false;
            const auto& first = plots[(std::min)(from, to)].heights;
            const auto& second = plots[(std::max)(from, to)].heights;
            if (std::abs(to - from) == 1)
                return std::abs(first[1] - second[0]) <= maximumPlotRelief
                    && std::abs(first[3] - second[2]) <= maximumPlotRelief;
            return std::abs(first[2] - second[0]) <= maximumPlotRelief
                && std::abs(first[3] - second[1]) <= maximumPlotRelief;
        };
        for (std::size_t next = 0; next < region.size(); ++next)
        {
            const int cell = region[next], x = cell % plotWidth, z = cell / plotWidth;
            const auto visit = [&](int neighbour)
            {
                if (!visited[neighbour] && connects(cell, neighbour))
                {
                    visited[neighbour] = true;
                    region.push_back(neighbour);
                }
            };
            if (x > 0) visit(cell - 1);
            if (x + 1 < plotWidth) visit(cell + 1);
            if (z > 0) visit(cell - plotWidth);
            if (z + 1 < plotWidth) visit(cell + plotWidth);
            if (x + 1 < plotWidth && z + 1 < plotWidth)
            {
                const int east = cell + 1, south = cell + plotWidth, corner = south + 1;
                hasBlock |= connects(cell, east) && connects(cell, south)
                    && connects(east, corner) && connects(south, corner);
            }
        }
        if (hasBlock && region.size() >= minimumSitePlots) regions.push_back(std::move(region));
    }
    std::stable_sort(regions.begin(), regions.end(),
        [](const auto& a, const auto& b) { return a.size() > b.size(); });
    if (regions.size() > maximumSites) regions.resize(maximumSites);

    CitySiteSurvey result;
    result.status = CitySurveyStatus::Ready;
    std::vector<int> owners(plotCount, -1);
    for (int site = 0; site < static_cast<int>(regions.size()); ++site)
        for (const int plot : regions[site]) owners[plot] = site;
    std::vector<std::vector<int>> entrances;
    entrances.reserve(regions.size());
    for (const auto& region : regions)
    {
        CitySite site;
        auto& gates = entrances.emplace_back();
        site.plots.reserve(region.size());
        int sumX = 0, sumZ = 0;
        for (const int cell : region)
        {
            sumX += cell % plotWidth;
            sumZ += cell / plotWidth;
            site.plots.push_back(plots[cell].position);
            for (const auto& direction : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}})
            {
                const int neighbour = Neighbor(cell, direction.first, direction.second);
                if (neighbour < 0 || owners[neighbour] == owners[cell]) continue;
                gates.push_back(cell);
                site.entrances.push_back(plots[cell].position);
                break;
            }
        }
        const double x = static_cast<double>(sumX) / region.size(), z = static_cast<double>(sumZ) / region.size();
        const auto distanceSquared = [&](int cell)
        {
            const double dx = cell % plotWidth - x, dz = cell / plotWidth - z;
            return dx * dx + dz * dz;
        };
        const auto closest = std::min_element(region.begin(), region.end(),
            [&](int a, int b) { return distanceSquared(a) < distanceSquared(b); });
        site.center = plots[*closest].position;
        result.sites.push_back(std::move(site));
    }
    std::vector<WorldPosition> nodes;
    nodes.reserve(plots.size());
    for (const auto& plot : plots) nodes.push_back(plot.position);
    if (!RouteCitySites(result, nodes, entrances, sampleAt, cancel)) return {CitySurveyStatus::Canceled, {}, {}};
    if (!PlanInternalRoads(result, origin, nodes, owners, sampleAt, cancel)) return {CitySurveyStatus::Canceled, {}, {}};
    if (!PlanBuildingLots(result, origin, owners, sampleAt, cancel)) return {CitySurveyStatus::Canceled, {}, {}};
    return result;
}
}
