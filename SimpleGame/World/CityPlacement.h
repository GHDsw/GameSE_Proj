#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

#include "Terrain.h"

namespace world
{
enum class SettlementType : std::uint8_t
{
    Outpost,
    Village,
    Town,
    City,
    MajorCity,
    MegaCity
};

enum class IndustryType : std::uint8_t
{
    Extraction,
    Agriculture,
    Manufacturing,
    Logistics,
    Military,
    Medical,
    Electronics,
    Services
};

struct CityScore
{
    float flatness = 0.0f;
    float waterAccess = 0.0f;
    float resourceAccess = 0.0f;
    float transportPotential = 0.0f;
    float mountainPenalty = 0.0f;
    float hazardPenalty = 0.0f;
    float total = 0.0f;
    bool viable = false;
};

struct CityProfile
{
    float density = 0.0f;
    float wealth = 0.0f;
    float corporateControl = 0.0f;
    float crime = 0.0f;
    float pollution = 0.0f;
    float industrialization = 0.0f;
    float verticality = 0.0f;
    float roadRegularity = 0.0f;
    IndustryType primaryIndustry = IndustryType::Services;
};

struct CityAnchor
{
    std::uint64_t id = 0;
    GridCoordinate candidateCell;
    WorldPosition position;
    SettlementType type = SettlementType::Outpost;
    float influenceRadiusMeters = 0.0f;
    float populationPotential = 0.0f;
    CityScore site;
    CityProfile profile;
};

constexpr std::int64_t kCityCandidateCellSize = 32768;
constexpr std::int64_t kCityCandidateMargin = 4096;
constexpr std::uint32_t kCityPlacementGeneratorVersion = 2;

struct CityPlacementParameters
{
    std::int64_t minimumSpacingMeters = 48000;
    float minimumSiteScore = 0.50f;
    float flatnessWeight = 0.28f;
    float waterWeight = 0.22f;
    float resourcesWeight = 0.20f;
    float transportWeight = 0.30f;
    float mountainPenaltyWeight = 0.20f;
    float hazardPenaltyWeight = 0.12f;
    float maximumSiteSlope = 0.12f;
    float maximumSiteHeightMeters = 900.0f;
};

class CityGenerator
{
public:
    explicit CityGenerator(const TerrainGenerator& terrain,
        std::uint64_t worldSeed = kWorldSeed,
        std::uint32_t version = kCityPlacementGeneratorVersion,
        CityPlacementParameters parameters = {})
        : terrain_(terrain), worldSeed_(worldSeed), version_(version),
          parameters_(parameters) {}

    CityScore EvaluateSite(WorldPosition position) const;
    bool TryGenerateMacroRegion(GridCoordinate coordinate,
        std::vector<CityAnchor>& output) const;
    std::int64_t MinimumSpacingMeters() const
    {
        return parameters_.minimumSpacingMeters;
    }

private:
    using RegionKey = std::pair<std::int64_t, std::int64_t>;
    struct CachedRegion
    {
        std::vector<CityAnchor> cities;
        std::list<RegionKey>::iterator recent;
    };
    // Transport generation repeatedly probes overlapping neighborhoods.
    // The cache is bounded and never participates in placement decisions.
    static constexpr std::size_t kMaximumCachedRegions = 1024;

    struct Candidate
    {
        GridCoordinate cell;
        WorldPosition position;
        std::uint64_t id = 0;
        float priority = 0.0f;
        CityScore score;
    };
    struct CachedCandidate
    {
        Candidate candidate;
        bool valid = false;
    };
    // Share immutable site probes across overlapping minimum-distance checks.
    static constexpr std::size_t kMaximumCachedCandidates = 8192;
    static_assert(sizeof(CachedCandidate) * kMaximumCachedCandidates <= 1024 * 1024,
        "Candidate probe storage must remain within one MiB per generator.");

    bool TryCandidate(GridCoordinate cell, Candidate& output) const;
    bool TryBuildCandidate(GridCoordinate cell, Candidate& output) const;
    bool IsSelected(const Candidate& candidate) const;
    CityAnchor BuildCity(const Candidate& candidate) const;

    const TerrainGenerator& terrain_;
    std::uint64_t worldSeed_;
    std::uint32_t version_;
    CityPlacementParameters parameters_;
    mutable std::mutex cacheMutex_;
    mutable std::list<RegionKey> recentRegions_;
    mutable std::map<RegionKey, CachedRegion> cachedRegions_;
    // Fixed hash slots avoid allocation and debug-iterator list bookkeeping.
    // A collision evicts only a memoized probe, never a placement decision.
    mutable std::vector<CachedCandidate> cachedCandidates_ =
        std::vector<CachedCandidate>(kMaximumCachedCandidates);
};
}
