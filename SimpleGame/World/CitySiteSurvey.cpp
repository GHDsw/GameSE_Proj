#include "CitySiteSurvey.h"
#include "EnvironmentInspection.h"
#include "TerrainPresentation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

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
constexpr int profileStep = 8;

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
    EnvironmentSample sample;
    float distance = 0;
};

bool DryApproach(const std::vector<ProfilePoint>& profile, int bank, int direction, float deckLift)
{
    const auto height = [&](int index)
    {
        const float distance = std::abs(profile[index].distance - profile[bank].distance);
        return profile[index].sample.height + deckLift * (std::max)(0.0f, 1 - distance / approachLength);
    };
    for (int index = bank; index >= 0 && index < static_cast<int>(profile.size()); index += direction)
    {
        const auto& point = profile[index];
        if (point.sample.waterCoverage > 0) return false;
        if (index != bank)
        {
            const auto& previous = profile[index - direction];
            if (std::abs(height(index) - height(index - direction))
                > maximumRampGrade * std::abs(point.distance - previous.distance)) return false;
        }
        if (std::abs(point.distance - profile[bank].distance) >= approachLength) return true;
    }
    return false;
}
}

CityConnection AssessCityConnection(WorldPosition from, WorldPosition to, const TerrainSampler& sampleAt)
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
        if (!TryMove(from, std::llround(dx * t), std::llround(dz * t), point.position)
            || !sampleAt(point.position, point.sample) || !ValidSample(point.sample)) return result;
        point.distance = static_cast<float>(length * t);
        if (point.sample.waterCoverage > 0)
        {
            firstObstacle = (std::min)(firstObstacle, i);
            lastObstacle = i;
        }
        if (!profile.empty())
        {
            const float grade = std::abs(point.sample.height - profile.back().sample.height)
                / (point.distance - profile.back().distance);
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
    for (int left = firstObstacle; left >= 0; --left)
    {
        const auto& start = profile[left];
        if (profile[lastObstacle].distance - start.distance > maximumBridgeSpan) break;
        if (start.sample.waterCoverage > 0) continue;
        for (int right = (std::max)(lastObstacle, left + 1); right <= steps; ++right)
        {
            const auto& end = profile[right];
            const float span = end.distance - start.distance;
            if (span > maximumBridgeSpan || (result.bridgeSpan > 0 && span >= result.bridgeSpan)) break;
            if (end.sample.waterCoverage > 0) continue;
            const float rise = end.sample.height - start.sample.height;
            if (std::abs(rise) > maximumRampGrade * span) continue;

            float lift = 0;
            bool crossesGap = false;
            for (int i = left + 1; i < right; ++i)
            {
                const auto& point = profile[i];
                const float deck = start.sample.height + rise * (point.distance - start.distance) / span;
                const bool wet = point.sample.waterCoverage > 0;
                const float minimum = wet ? (std::max)(point.sample.height, point.sample.waterHeight + bridgeClearance)
                    : point.sample.height;
                lift = (std::max)(lift, minimum - deck);
                crossesGap |= wet || deck - point.sample.height >= bridgeClearance;
            }
            if (!crossesGap || !DryApproach(profile, left, -1, lift) || !DryApproach(profile, right, 1, lift)) continue;
            result.kind = CityConnectionKind::Bridge;
            result.bridgeFrom = start.position;
            result.bridgeTo = end.position;
            result.bridgeSpan = span;
            result.deckStartHeight = start.sample.height + lift;
            result.deckEndHeight = end.sample.height + lift;
        }
    }
    return result;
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
    for (const auto& region : regions)
    {
        CitySite site;
        site.plots.reserve(region.size());
        int sumX = 0, sumZ = 0;
        for (const int cell : region)
        {
            sumX += cell % plotWidth;
            sumZ += cell / plotWidth;
            site.plots.push_back(plots[cell].position);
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
    // Start inside each site so that the profile includes its approaches to a crossing.
    for (std::size_t i = 0; i < result.sites.size(); ++i)
        for (std::size_t j = i + 1; j < result.sites.size(); ++j)
        {
            if (cancel.load()) return {CitySurveyStatus::Canceled, {}, {}};
            auto connection = AssessCityConnection(result.sites[i].center, result.sites[j].center, sampleAt);
            connection.fromSite = i;
            connection.toSite = j;
            result.connections.push_back(connection);
        }
    return result;
}
}
