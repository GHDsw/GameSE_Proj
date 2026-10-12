#pragma once

#include "WorldCoordinates.h"

namespace world
{
enum class SeedCategory : std::uint64_t
{
    Terrain = 1,
    CitySiting = 2,
    Transport = 3,
    CityLayout = 4,
    Wasteland = 5,
    Interior = 6,
    Debug = 7,
    Climate = 8,
    Moisture = 9,
    Resources = 10,
    Hazard = 11,
    HumanEnvironment = 12,
    Hydrology = 13
};

inline std::uint64_t Mix64(std::uint64_t value)
{
    value += 0x9E3779B97F4A7C15ULL;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
    return value ^ (value >> 31);
}

inline std::uint64_t DeriveSeed(std::uint64_t worldSeed, SeedCategory category,
    GridCoordinate coordinate, std::uint32_t generatorVersion = kGeneratorVersion)
{
    std::uint64_t hash = Mix64(worldSeed);
    hash = Mix64(hash ^ static_cast<std::uint64_t>(generatorVersion));
    hash = Mix64(hash ^ static_cast<std::uint64_t>(category));
    hash = Mix64(hash ^ static_cast<std::uint64_t>(coordinate.x));
    return Mix64(hash ^ static_cast<std::uint64_t>(coordinate.z));
}

inline std::uint64_t StableId(std::uint64_t worldSeed, SeedCategory category,
    GridCoordinate coordinate, std::uint64_t featureKey,
    std::uint32_t generatorVersion = kGeneratorVersion)
{
    return Mix64(DeriveSeed(worldSeed, category, coordinate, generatorVersion)
        ^ Mix64(featureKey));
}

class DeterministicRandom
{
public:
    explicit DeterministicRandom(std::uint64_t seed) : state_(seed) {}

    std::uint64_t Next()
    {
        state_ += 0x9E3779B97F4A7C15ULL;
        std::uint64_t value = state_;
        value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ULL;
        value = (value ^ (value >> 27)) * 0x94D049BB133111EBULL;
        return value ^ (value >> 31);
    }

    std::uint64_t Bounded(std::uint64_t upperExclusive)
    {
        if (upperExclusive == 0)
            return 0;
        const std::uint64_t rejectionThreshold = (0ULL - upperExclusive) % upperExclusive;
        for (;;)
        {
            const std::uint64_t value = Next();
            if (value >= rejectionThreshold)
                return value % upperExclusive;
        }
    }

private:
    std::uint64_t state_;
};
}
