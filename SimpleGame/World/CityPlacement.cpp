#include "CityPlacement.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace world
{
namespace
{
constexpr std::int64_t kSiteSlopeProbeMeters = 2048;
constexpr int kCandidateCellsPerMacro = static_cast<int>(
    kMacroRegionSize / kCityCandidateCellSize);
static_assert(kMacroRegionSize % kCityCandidateCellSize == 0,
    "City candidate cells must partition each macro region.");

float Clamp01(float value)
{
    return (std::max)(0.0f, (std::min)(1.0f, value));
}

bool TryScale(std::int64_t value, std::int64_t scale, std::int64_t& output)
{
    if (value > (std::numeric_limits<std::int64_t>::max)() / scale
        || value < (std::numeric_limits<std::int64_t>::min)() / scale)
        return false;
    output = value * scale;
    return true;
}

std::uint64_t DistanceMagnitude(std::int64_t first, std::int64_t second)
{
    return first >= second
        ? static_cast<std::uint64_t>(first) - static_cast<std::uint64_t>(second)
        : static_cast<std::uint64_t>(second) - static_cast<std::uint64_t>(first);
}

float UnitRandom(DeterministicRandom& random)
{
    return static_cast<float>(random.Bounded(1000000)) / 999999.0f;
}
}

CityScore CityGenerator::EvaluateSite(WorldPosition position) const
{
    CityScore score;
    const TerrainSample center = terrain_.Sample(position);
    if (center.ocean)
        return score;
    if (center.terraced)
    {
        TerrainSurface local;
        if (!terrain_.TrySurface(position, local) || local.underwater || local.cliffNearby) return score;
    }

    constexpr std::int64_t offsets[4][2] = {
        { kSiteSlopeProbeMeters, 0 }, { -kSiteSlopeProbeMeters, 0 },
        { 0, kSiteSlopeProbeMeters }, { 0, -kSiteSlopeProbeMeters }
    };
    float greatestHeightChange = 0.0f;
    int connectedLand = 0;
    for (const auto& offset : offsets)
    {
        WorldPosition neighborPosition;
        if (!TryMove(position, offset[0], offset[1], neighborPosition))
            return score;
        const TerrainSample neighbor = terrain_.Sample(neighborPosition);
        greatestHeightChange = (std::max)(greatestHeightChange,
            std::fabs(neighbor.elevationMeters - center.elevationMeters));
        if (!neighbor.ocean)
            ++connectedLand;
    }

    const float slope = greatestHeightChange / kSiteSlopeProbeMeters;
    score.flatness = Clamp01(1.0f - slope / parameters_.maximumSiteSlope);
    score.waterAccess = center.waterProximity;
    score.resourceAccess = center.resources;
    score.transportPotential = Clamp01(0.55f * score.flatness
        + 0.45f * static_cast<float>(connectedLand) / 4.0f);
    score.mountainPenalty = Clamp01(
        (center.elevationMeters - 500.0f) / 700.0f
        + (center.biome == BiomeType::Mountain ? 0.25f : 0.0f));
    score.hazardPenalty = center.hazard;
    score.total = Clamp01(parameters_.flatnessWeight * score.flatness
        + parameters_.waterWeight * score.waterAccess
        + parameters_.resourcesWeight * score.resourceAccess
        + parameters_.transportWeight * score.transportPotential
        - parameters_.mountainPenaltyWeight * score.mountainPenalty
        - parameters_.hazardPenaltyWeight * score.hazardPenalty);
    score.viable = center.elevationMeters < parameters_.maximumSiteHeightMeters
        && score.flatness > 0.20f && center.hazard < 0.88f;
    return score;
}

bool CityGenerator::TryCandidate(GridCoordinate cell, Candidate& output) const
{
    const auto index = static_cast<std::size_t>(Mix64(
        static_cast<std::uint64_t>(cell.x)
        ^ Mix64(static_cast<std::uint64_t>(cell.z))) % kMaximumCachedCandidates);
    {
        std::lock_guard<std::mutex> lock(cacheMutex_);
        const auto& cached = cachedCandidates_[index];
        if (cached.valid && cached.candidate.cell.x == cell.x
            && cached.candidate.cell.z == cell.z)
        {
            output = cached.candidate;
            return true;
        }
    }
    Candidate candidate;
    if (!TryBuildCandidate(cell, candidate))
        return false;
    // Expensive terrain sampling stays outside the lock. Concurrent misses
    // may compute the same immutable value; only completed values are cached.
    {
        std::lock_guard<std::mutex> lock(cacheMutex_);
        cachedCandidates_[index] = CachedCandidate{ candidate, true };
    }
    output = candidate;
    return true;
}

bool CityGenerator::TryBuildCandidate(GridCoordinate cell, Candidate& output) const
{
    WorldPosition cellOrigin;
    if (!TryScale(cell.x, kCityCandidateCellSize, cellOrigin.x)
        || !TryScale(cell.z, kCityCandidateCellSize, cellOrigin.z))
        return false;

    DeterministicRandom random(DeriveSeed(worldSeed_, SeedCategory::CitySiting,
        cell, version_));
    constexpr std::uint64_t kJitterRange = static_cast<std::uint64_t>(
        kCityCandidateCellSize - 2 * kCityCandidateMargin);
    const std::int64_t offsetX = kCityCandidateMargin
        + static_cast<std::int64_t>(random.Bounded(kJitterRange));
    const std::int64_t offsetZ = kCityCandidateMargin
        + static_cast<std::int64_t>(random.Bounded(kJitterRange));

    Candidate candidate;
    candidate.cell = cell;
    if (!TryAdd(cellOrigin.x, offsetX, candidate.position.x)
        || !TryAdd(cellOrigin.z, offsetZ, candidate.position.z))
        return false;
    candidate.id = StableId(worldSeed_, SeedCategory::CitySiting,
        cell, 1, version_);
    candidate.score = EvaluateSite(candidate.position);
    candidate.priority = candidate.score.total + 0.015f * UnitRandom(random);
    output = candidate;
    return true;
}

bool CityGenerator::IsSelected(const Candidate& candidate) const
{
    if (!candidate.score.viable
        || candidate.score.total < parameters_.minimumSiteScore)
        return false;

    const std::int64_t radius =
        (parameters_.minimumSpacingMeters + kCityCandidateCellSize
            - 2 * kCityCandidateMargin) / kCityCandidateCellSize;
    const std::uint64_t minimum = static_cast<std::uint64_t>(
        parameters_.minimumSpacingMeters);
    const std::uint64_t minimumSquared = minimum * minimum;
    for (std::int64_t dz = -radius; dz <= radius; ++dz)
    {
        for (std::int64_t dx = -radius; dx <= radius; ++dx)
        {
            if (dx == 0 && dz == 0)
                continue;
            GridCoordinate neighborCell;
            if (!TryAdd(candidate.cell.x, dx, neighborCell.x)
                || !TryAdd(candidate.cell.z, dz, neighborCell.z))
                continue;

            Candidate neighbor;
            if (!TryCandidate(neighborCell, neighbor)
                || !neighbor.score.viable
                || neighbor.score.total < parameters_.minimumSiteScore)
                continue;

            const std::uint64_t distanceX = DistanceMagnitude(
                candidate.position.x, neighbor.position.x);
            const std::uint64_t distanceZ = DistanceMagnitude(
                candidate.position.z, neighbor.position.z);
            if (distanceX >= minimum || distanceZ >= minimum)
                continue;
            if (distanceX * distanceX + distanceZ * distanceZ >= minimumSquared)
                continue;
            if (neighbor.priority > candidate.priority
                || (neighbor.priority == candidate.priority
                    && neighbor.id < candidate.id))
                return false;
        }
    }
    return true;
}

CityAnchor CityGenerator::BuildCity(const Candidate& candidate) const
{
    CityAnchor city;
    city.id = candidate.id;
    city.candidateCell = candidate.cell;
    city.position = candidate.position;
    city.site = candidate.score;

    DeterministicRandom random(StableId(worldSeed_, SeedCategory::CitySiting,
        candidate.cell, 2, version_));
    const float corporateInvestment = UnitRandom(random);
    const float historicalGrowth = UnitRandom(random);
    const TerrainSample terrain = terrain_.Sample(city.position);
    city.populationPotential = Clamp01(
        0.42f * city.site.total + 0.19f * city.site.resourceAccess
        + 0.15f * city.site.waterAccess
        + 0.13f * corporateInvestment + 0.11f * historicalGrowth);

    if (city.populationPotential >= 0.74f)
        city.type = SettlementType::MegaCity;
    else if (city.populationPotential >= 0.66f)
        city.type = SettlementType::MajorCity;
    else if (city.populationPotential >= 0.58f)
        city.type = SettlementType::City;
    else if (city.populationPotential >= 0.50f)
        city.type = SettlementType::Town;
    else if (city.populationPotential >= 0.42f)
        city.type = SettlementType::Village;
    else
        city.type = SettlementType::Outpost;
    city.influenceRadiusMeters = 1500.0f
        + static_cast<float>(city.type) * 2200.0f;

    CityProfile& profile = city.profile;
    profile.density = Clamp01(0.12f + 0.87f * city.populationPotential);
    profile.wealth = Clamp01(0.18f + 0.43f * city.site.total
        + 0.27f * corporateInvestment - 0.15f * city.site.hazardPenalty);
    profile.corporateControl = Clamp01(0.13f + 0.54f * corporateInvestment
        + 0.19f * city.site.total);
    profile.crime = Clamp01(0.62f - 0.45f * profile.wealth
        + 0.17f * city.site.hazardPenalty);
    profile.pollution = Clamp01(0.16f + 0.38f * terrain.humanImpact
        + 0.32f * city.site.hazardPenalty);
    profile.industrialization = Clamp01(0.16f
        + 0.48f * city.site.resourceAccess + 0.19f * terrain.humanImpact);
    profile.verticality = Clamp01(profile.density
        * (0.33f + 0.60f * profile.corporateControl));
    profile.roadRegularity = Clamp01(0.31f + 0.36f * city.site.flatness
        + 0.25f * profile.corporateControl);

    if (city.site.resourceAccess > 0.72f)
        profile.primaryIndustry = IndustryType::Extraction;
    else if (terrain.moisture > 0.69f && city.site.flatness > 0.75f)
        profile.primaryIndustry = IndustryType::Agriculture;
    else
    {
        constexpr IndustryType alternatives[] = {
            IndustryType::Manufacturing, IndustryType::Logistics,
            IndustryType::Military, IndustryType::Medical,
            IndustryType::Electronics, IndustryType::Services
        };
        profile.primaryIndustry = alternatives[random.Bounded(6)];
    }
    return city;
}

bool CityGenerator::TryGenerateMacroRegion(GridCoordinate coordinate,
    std::vector<CityAnchor>& output) const
{
    const RegionKey key = { coordinate.x, coordinate.z };
    {
        std::lock_guard<std::mutex> lock(cacheMutex_);
        const auto found = cachedRegions_.find(key);
        if (found != cachedRegions_.end())
        {
            recentRegions_.splice(recentRegions_.begin(), recentRegions_,
                found->second.recent);
            output = found->second.cities;
            return true;
        }
    }
    WorldPosition origin;
    WorldPosition lastPosition;
    if (!TryScale(coordinate.x, kMacroRegionSize, origin.x)
        || !TryScale(coordinate.z, kMacroRegionSize, origin.z)
        || !TryAdd(origin.x, kMacroRegionSize - 1, lastPosition.x)
        || !TryAdd(origin.z, kMacroRegionSize - 1, lastPosition.z))
        return false;

    GridCoordinate firstCell;
    if (!TryScale(coordinate.x, kCandidateCellsPerMacro, firstCell.x)
        || !TryScale(coordinate.z, kCandidateCellsPerMacro, firstCell.z))
        return false;

    std::vector<CityAnchor> generated;
    for (int z = 0; z < kCandidateCellsPerMacro; ++z)
    {
        for (int x = 0; x < kCandidateCellsPerMacro; ++x)
        {
            GridCoordinate cell;
            if (!TryAdd(firstCell.x, x, cell.x)
                || !TryAdd(firstCell.z, z, cell.z))
                return false;
            Candidate candidate;
            if (!TryCandidate(cell, candidate))
                return false;
            if (IsSelected(candidate))
                generated.push_back(BuildCity(candidate));
        }
    }
    {
        std::lock_guard<std::mutex> lock(cacheMutex_);
        const auto found = cachedRegions_.find(key);
        if (found != cachedRegions_.end())
        {
            recentRegions_.splice(recentRegions_.begin(), recentRegions_,
                found->second.recent);
            output = found->second.cities;
            return true;
        }
        recentRegions_.push_front(key);
        CachedRegion cached;
        cached.cities = generated;
        cached.recent = recentRegions_.begin();
        cachedRegions_.emplace(key, std::move(cached));
        if (cachedRegions_.size() > kMaximumCachedRegions)
        {
            cachedRegions_.erase(recentRegions_.back());
            recentRegions_.pop_back();
        }
    }
    output = std::move(generated);
    return true;
}
}
