#pragma once
#include <map>
#include "WorldSeed.h"

namespace world
{
constexpr std::uint32_t kContinentVersion = 2;
constexpr std::int64_t kContinentSlotMeters = 524288;
constexpr std::int64_t kContinentAnalysisRadius = 245760;

struct ContinentDescriptor
{
    GridCoordinate slot{};
    std::uint64_t id = 0;
    bool present = false;
    std::int64_t offsetX = 0, offsetZ = 0;
    double radiusX = 0, radiusZ = 0, rotation = 0;
    double sizeScale = 1;
    double phase[3]{};
    int islands = 0;
    bool TryCenter(WorldPosition& output) const;
};
struct ContinentSample
{
    std::uint64_t continentId = 0;
    bool land = false;
    double height = 0; // Relative to sea level; includes broad relief, not local detail.
    double coastDistance = 0; // Signed approximate distance; positive on land. Not exact SDF.
    double inland = 0, mountain = 0;
};

// Bounded influence: one candidate group owns a slot; an actual ocean collar separates groups.
// No camera inputs, no mutable terrain. Each worker owns its sampler/cache.
class ContinentField
{
public:
    explicit ContinentField(std::uint64_t seed = kWorldSeed) : seed_(seed) {}
    ContinentDescriptor Describe(GridCoordinate slot) const;
    ContinentSample Sample(WorldPosition point) const;
    static GridCoordinate Owner(WorldPosition point);
private:
    std::uint64_t seed_;
    mutable std::map<std::pair<std::int64_t, std::int64_t>, ContinentDescriptor> descriptors_;
};
}
