#include <cstdint>
#include <cstring>
#include <future>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <vector>

#include "../SimpleGame/World/CityPlacement.h"

namespace
{
int failures = 0;

void Check(bool condition, const char* description)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}

std::uint32_t Bits(float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::uint64_t Fingerprint(const world::CityScore& score)
{
    std::uint64_t hash = score.viable ? 1 : 0;
    for (float value : { score.flatness, score.waterAccess,
        score.resourceAccess, score.transportPotential, score.mountainPenalty,
        score.hazardPenalty, score.total })
        hash = world::Mix64(hash ^ Bits(value));
    return hash;
}

std::uint64_t Fingerprint(const world::CityAnchor& city)
{
    std::uint64_t hash = city.id;
    hash = world::Mix64(hash ^ static_cast<std::uint64_t>(city.candidateCell.x));
    hash = world::Mix64(hash ^ static_cast<std::uint64_t>(city.candidateCell.z));
    hash = world::Mix64(hash ^ static_cast<std::uint64_t>(city.position.x));
    hash = world::Mix64(hash ^ static_cast<std::uint64_t>(city.position.z));
    hash = world::Mix64(hash ^ static_cast<std::uint64_t>(city.type));
    hash = world::Mix64(hash ^ Fingerprint(city.site));
    for (float value : {
        city.influenceRadiusMeters, city.populationPotential,
        city.profile.density, city.profile.wealth,
        city.profile.corporateControl, city.profile.crime,
        city.profile.pollution, city.profile.industrialization,
        city.profile.verticality, city.profile.roadRegularity })
        hash = world::Mix64(hash ^ Bits(value));
    return world::Mix64(hash
        ^ static_cast<std::uint64_t>(city.profile.primaryIndustry));
}

std::uint64_t Fingerprint(const std::vector<world::CityAnchor>& cities)
{
    std::uint64_t hash = 0;
    for (const world::CityAnchor& city : cities)
        hash = world::Mix64(hash ^ Fingerprint(city));
    return hash;
}

std::uint64_t Difference(std::int64_t first, std::int64_t second)
{
    return first >= second
        ? static_cast<std::uint64_t>(first) - static_cast<std::uint64_t>(second)
        : static_cast<std::uint64_t>(second) - static_cast<std::uint64_t>(first);
}

void TestCandidateCache()
{
    // Full-city snapshots captured from a6659f9 before probe memoization.
    const std::uint64_t seeds[] = { world::kWorldSeed, 42, 123456789, 987654321 };
    const std::uint64_t expected[] = { 17710584268210673742ULL,
        6115602418798983478ULL, 6608085722491864364ULL, 8574554668483016453ULL };
    for (std::size_t trial = 0; trial < 4; ++trial)
    {
        const auto seed = seeds[trial];
        const world::TerrainGenerator terrain(seed, 1);
        const world::CityGenerator generator(terrain, seed, 1);
        std::uint64_t hash = 0;
        for (int z = -8; z < 8; ++z)
        {
            for (int x = -8; x < 8; ++x)
            {
                std::vector<world::CityAnchor> cities;
                Check(generator.TryGenerateMacroRegion({ x, z }, cities),
                    "candidate-cache snapshot generation succeeds");
                hash = world::Mix64(hash ^ Fingerprint(cities));
            }
        }
        Check(hash == expected[trial],
            "candidate memoization preserves pre-optimization full-city snapshots");
    }
    const world::TerrainGenerator terrain;
    const world::CityGenerator generator(terrain);
    std::vector<world::CityAnchor> original;
    Check(generator.TryGenerateMacroRegion({ 0, 0 }, original),
        "cache-eviction fixture generates");
    // 9,216 distinct owned candidate cells exceed the 8,192-entry candidate
    // budget, while 2,304 regions also exceed the 1,024-entry region budget.
    for (int z = 0; z < 48; ++z)
    {
        for (int x = 0; x < 48; ++x)
        {
            std::vector<world::CityAnchor> cities;
            Check(generator.TryGenerateMacroRegion({ x, z }, cities),
                "long-distance cache eviction generation succeeds");
        }
    }
    std::vector<world::CityAnchor> returned;
    Check(generator.TryGenerateMacroRegion({ 0, 0 }, returned)
        && Fingerprint(returned) == Fingerprint(original),
        "evicted candidates and regions regenerate identical full city data");
}

void TestCityPlacement()
{
    const world::TerrainGenerator terrain;
    const world::CityGenerator generator(terrain);
    std::map<std::pair<std::int64_t, std::int64_t>, std::uint64_t> snapshots;
    std::vector<world::CityAnchor> all;
    std::set<std::uint64_t> ids;
    std::set<std::pair<std::int64_t, std::int64_t>> cells;

    for (std::int64_t z = -2; z <= 2; ++z)
    {
        for (std::int64_t x = -2; x <= 2; ++x)
        {
            std::vector<world::CityAnchor> cities;
            Check(generator.TryGenerateMacroRegion({ x, z }, cities),
                "macro region generates city anchors");
            snapshots[{ x, z }] = Fingerprint(cities);
            for (const world::CityAnchor& city : cities)
            {
                const world::GridCoordinate owner =
                    world::GridAt(city.position, world::kMacroRegionSize);
                Check(owner.x == x && owner.z == z,
                    "anchor belongs to exactly one macro region");
                Check(ids.insert(city.id).second, "stable city ID is unique");
                Check(cells.insert({ city.candidateCell.x,
                    city.candidateCell.z }).second,
                    "candidate cell is emitted once");
                Check(Fingerprint(generator.EvaluateSite(city.position))
                    == Fingerprint(city.site), "site rationale can be reproduced");
                Check(city.site.viable && city.site.total >= 0.50f,
                    "selected city has an eligible site");
                Check(city.influenceRadiusMeters > 0.0f,
                    "influence radius is positive");
                Check(city.profile.density >= 0.0f
                    && city.profile.density <= 1.0f,
                    "profile density is normalized");
                all.push_back(city);
            }
        }
    }
    Check(!all.empty(), "sample region contains settlements");

    const std::uint64_t minimum = static_cast<std::uint64_t>(
        generator.MinimumSpacingMeters());
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        for (std::size_t j = i + 1; j < all.size(); ++j)
        {
            const std::uint64_t dx = Difference(
                all[i].position.x, all[j].position.x);
            const std::uint64_t dz = Difference(
                all[i].position.z, all[j].position.z);
            if (dx >= minimum || dz >= minimum)
                continue;
            Check(dx * dx + dz * dz >= minimum * minimum,
                "all city anchors respect minimum separation");
        }
    }

    for (std::int64_t z = 2; z >= -2; --z)
    {
        for (std::int64_t x = 2; x >= -2; --x)
        {
            std::vector<world::CityAnchor> cities;
            Check(generator.TryGenerateMacroRegion({ x, z }, cities),
                "reverse-order generation succeeds");
            Check(snapshots[{ x, z }] == Fingerprint(cities),
                "generation order leaves full city data unchanged");
        }
    }
    const world::CityGenerator fresh(terrain);
    std::vector<world::CityAnchor> uncached;
    Check(fresh.TryGenerateMacroRegion({ -1, 1 }, uncached)
        && snapshots[{ -1, 1 }] == Fingerprint(uncached),
        "cached city anchors match a fresh generator");

    const auto worker = [&generator]()
    {
        std::vector<world::CityAnchor> cities;
        return generator.TryGenerateMacroRegion({ 7, 7 }, cities)
            ? Fingerprint(cities) : 0ULL;
    };
    auto first = std::async(std::launch::async, worker);
    auto second = std::async(std::launch::async, worker);
    const std::uint64_t firstResult = first.get();
    const std::uint64_t secondResult = second.get();
    std::vector<world::CityAnchor> freshConcurrent;
    Check(fresh.TryGenerateMacroRegion({ 7, 7 }, freshConcurrent)
        && firstResult == secondResult
        && firstResult == Fingerprint(freshConcurrent),
        "parallel cache misses match an uncached city result");

    std::vector<world::CityAnchor> unchanged(1);
    unchanged[0].id = 123;
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    Check(!generator.TryGenerateMacroRegion({ maximum, maximum }, unchanged),
        "invalid extreme macro coordinate is rejected");
    Check(unchanged.size() == 1 && unchanged[0].id == 123,
        "failed generation leaves output untouched");
}
}

int main()
{
    TestCityPlacement();
    TestCandidateCache();
    if (failures == 0)
        std::cout << "City placement tests passed.\n";
    return failures == 0 ? 0 : 1;
}
