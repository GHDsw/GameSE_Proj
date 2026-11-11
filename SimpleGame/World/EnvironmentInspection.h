#pragma once

#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>
#include "Environment.h"

namespace world
{
struct SiteConstraints
{
    float maximumSlope = 0.15f;
    float maximumHeightDifference = 3.0f;
    float maximumWaterFraction = 0.02f;
};
struct SiteAssessment
{
    bool valid = false, slopeLimited = false, reliefLimited = false, waterLimited = false;
    float score = 0;
    bool Suitable() const { return valid && !slopeLimited && !reliefLimited && !waterLimited; }
};
inline SiteAssessment AssessSite(const GroundProfile& profile, SiteConstraints constraints = {})
{
    SiteAssessment result;
    if (!std::isfinite(profile.minimumHeight) || !std::isfinite(profile.maximumHeight)
        || !std::isfinite(profile.maximumSlope) || profile.maximumSlope < 0
        || profile.maximumHeight < profile.minimumHeight || !std::isfinite(profile.waterFraction)
        || profile.waterFraction < 0 || profile.waterFraction > 1
        || !std::isfinite(constraints.maximumSlope) || constraints.maximumSlope <= 0
        || !std::isfinite(constraints.maximumHeightDifference) || constraints.maximumHeightDifference <= 0
        || !std::isfinite(constraints.maximumWaterFraction) || constraints.maximumWaterFraction < 0
        || constraints.maximumWaterFraction > 1) return result;
    result.valid = true;
    result.slopeLimited = profile.maximumSlope > constraints.maximumSlope;
    result.reliefLimited = profile.maximumHeight - profile.minimumHeight > constraints.maximumHeightDifference;
    result.waterLimited = profile.waterFraction > constraints.maximumWaterFraction;
    const float slope = (std::max)(0.0f, 1 - profile.maximumSlope / constraints.maximumSlope);
    const float relief = (std::max)(0.0f, 1 - (profile.maximumHeight - profile.minimumHeight) / constraints.maximumHeightDifference);
    result.score = slope * relief * (1 - profile.waterFraction);
    return result;
}
inline float PointSuitability(const EnvironmentSample& sample)
{
    // Point hint only. A footprint still needs a size-dependent profile check.
    if (!std::isfinite(sample.slope) || sample.slope < 0 || !std::isfinite(sample.waterCoverage)
        || sample.waterCoverage < 0 || sample.waterCoverage > 1) return 0;
    return (std::max)(0.0f, (std::min)(1.0f, 1 - sample.slope / SiteConstraints{}.maximumSlope))
        * (1 - sample.waterCoverage);
}
enum class InspectionKind { LowSlope, Steep, Water, Rock };
struct EnvironmentStop
{
    InspectionKind kind = InspectionKind::LowSlope;
    WorldPosition position;
    EnvironmentSample sample;
};
struct EnvironmentSurvey
{
    std::uint64_t seed = 0;
    WorldPosition center;
    std::vector<EnvironmentStop> stops;
    GroundProfile footprint;
    bool profileValid = false, canceled = false, profileOnly = false;
    std::size_t samples = 0;
};
template<class Sample>
EnvironmentSurvey SurveyEnvironmentSamples(std::uint64_t seed, WorldPosition center,
    bool profileOnly, const std::shared_ptr<std::atomic_bool>& cancel, Sample sampleAt)
{
    EnvironmentSurvey result;
    result.seed = seed; result.center = center; result.profileOnly = profileOnly;
    if (cancel->load()) { result.canceled = true; return result; }
    result.profileValid = true;
    auto& profile = result.footprint;
    profile.minimumHeight = (std::numeric_limits<float>::max)();
    profile.maximumHeight = std::numeric_limits<float>::lowest();
    for (int z = -2; z <= 2 && result.profileValid; ++z) for (int x = -2; x <= 2; ++x)
    {
        WorldPosition point;
        EnvironmentSample sample;
        if (!TryMove(center, x * 8, z * 8, point) || !sampleAt(point, sample))
        {
            result.profileValid = false;
            break;
        }
        profile.minimumHeight = (std::min)(profile.minimumHeight, sample.height);
        profile.maximumHeight = (std::max)(profile.maximumHeight, sample.height);
        profile.maximumSlope = (std::max)(profile.maximumSlope, sample.slope);
        profile.waterFraction += sample.waterCoverage / 25;
    }
    profile.waterFraction = (std::min)(1.0f, profile.waterFraction);
    if (profileOnly) return result;
    std::array<bool, 4> found{};
    std::array<float, 4> scores{};
    std::array<EnvironmentStop, 4> best{};
    constexpr int radius = 8;
    constexpr std::int64_t spacing = 256;
    for (int z = -radius; z <= radius; ++z) for (int x = -radius; x <= radius; ++x)
    {
        if (cancel->load()) { result.canceled = true; return result; }
        WorldPosition position;
        if (!TryMove(center, x * spacing, z * spacing, position)) continue;
        EnvironmentSample sample;
        if (!sampleAt(position, sample)) continue;
        ++result.samples;
        const std::array<bool, 4> eligible{
            sample.slope < 0.10f && sample.waterCoverage < 0.01f,
            sample.slope > 0.20f && sample.waterCoverage < 0.01f,
            sample.waterCoverage > 0.25f,
            sample.rock > 0.45f && sample.waterCoverage < 0.01f
        };
        const float distancePenalty = static_cast<float>(x * x + z * z) / (2 * radius * radius) * 0.05f;
        const std::array<float, 4> quality{ PointSuitability(sample), sample.slope,
            sample.waterCoverage + sample.riverInfluence * 0.1f, sample.rock };
        for (int kind = 0; kind < 4; ++kind)
        {
            const float score = quality[kind] - distancePenalty;
            if (eligible[kind] && (!found[kind] || score > scores[kind]))
            {
                found[kind] = true; scores[kind] = score;
                best[kind] = { static_cast<InspectionKind>(kind), position, sample };
            }
        }
    }
    for (int kind = 0; kind < 4; ++kind) if (found[kind]) result.stops.push_back(best[kind]);
    return result;
}
inline EnvironmentSurvey SurveyEnvironment(std::uint64_t seed, WorldPosition center,
    bool profileOnly, const std::shared_ptr<std::atomic_bool>& cancel)
{
    EnvironmentGenerator generator(seed);
    return SurveyEnvironmentSamples(seed, center, profileOnly, cancel, [&](WorldPosition point, EnvironmentSample& sample)
    {
        sample = generator.Sample(point);
        return true;
    });
}
}
