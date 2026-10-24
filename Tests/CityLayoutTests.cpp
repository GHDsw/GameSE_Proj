#include <algorithm>
#include <future>
#include <iostream>
#include <limits>

#include "../SimpleGame/World/CityLayout.h"

namespace
{
int failures = 0;
void Check(bool value, const char* message)
{ if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }

std::uint64_t Fingerprint(const world::CityLayout& layout)
{
    std::uint64_t hash = layout.anchor.id;
    const auto add = [&hash](std::uint64_t value) { hash = world::Mix64(hash ^ value); };
    for (const auto& cell : layout.cells)
    { add(cell.id); add(cell.position.x); add(cell.position.z); add(cell.district); }
    for (const auto& district : layout.districts)
    {
        add(district.id); add(static_cast<std::uint64_t>(district.type));
        add(district.seedCell.x); add(district.seedCell.z); add(district.center); add(district.cellCount);
        for (const float value : { district.density, district.wealth, district.crime,
            district.pollution, district.pedestrianDemand, district.vehicleDemand })
            add(static_cast<std::uint64_t>(value * 1000000.0f));
    }
    for (const auto& ring : layout.boundary)
    { add(ring.size()); for (const auto point : ring) { add(point.x); add(point.z); } }
    for (const auto& center : layout.centers)
    { add(center.id); add(static_cast<std::uint64_t>(center.type)); add(center.position.x); add(center.position.z); }
    for (const auto& node : layout.roadNodes) { add(node.id); add(node.position.x); add(node.position.z); }
    for (const auto& edge : layout.roads) { add(edge.id); add(edge.a); add(edge.b); }
    for (const auto& gate : layout.gateways) { add(gate.id); add(gate.roadNode); add(gate.transportLink); }
    return hash;
}

void TestLayout()
{
    world::CityAnchor city;
    city.id = 101;
    city.position = { -120000, 70000 };
    city.type = world::SettlementType::City;
    city.profile.wealth = 0.8f;
    city.profile.industrialization = 0.7f;
    world::TransportNetwork network;
    world::TransportLink first;
    first.id = 201; first.settlementA = city.id; first.settlementB = 102;
    first.route = { city.position, { city.position.x + 30000, city.position.z } };
    world::TransportLink second;
    second.id = 202; second.settlementA = 100; second.settlementB = city.id;
    second.route = { { city.position.x, city.position.z - 30000 }, city.position };
    network.links = { first, second };
    const auto terrain = [city](world::WorldPosition position)
    {
        world::TerrainSample sample;
        // A distant water barrier bends the footprint instead of admitting
        // water cells into the city. This source has no OpenGL dependency.
        sample.ocean = position.x < city.position.x - 2048;
        sample.resources = 0.6f;
        return sample;
    };
    const world::CityLayoutGenerator generator(terrain);
    world::CityLayout layout;
    const bool generated = generator.TryGenerate(city, network, layout);
    Check(generated, "city layout generates");
    if (!generated) return;
    Check(world::AuditCityLayout(layout).empty(), "boundary, graph and centers are valid");
    Check(layout.gateways.size() == 2 && layout.centers.size() == 4,
        "major centers and both oriented transport gateways exist");
    for (const auto& cell : layout.cells)
        Check(!terrain(cell.position).ocean, "city growth excludes water");
    Check(layout.districts.size() > layout.centers.size(), "neighborhoods supplement urban centers");
    std::uint32_t districtCells = 0;
    bool corporate = false, government = false, rich = false, poor = false;
    for (const auto& district : layout.districts)
    {
        districtCells += district.cellCount;
        corporate |= district.type == world::DistrictType::Corporate && district.wealth >= 0.75f;
        government |= district.type == world::DistrictType::Government;
        rich |= district.type == world::DistrictType::ResidentialHigh && district.wealth >= 0.75f;
        poor |= district.type == world::DistrictType::ResidentialLow && district.wealth <= 0.4f;
    }
    Check(districtCells == layout.cells.size(), "districts partition the whole city");
    Check(corporate && government && rich && poor, "city has corporate, civic, rich and poor districts");
    const auto hash = Fingerprint(layout);
    std::reverse(network.links.begin(), network.links.end());
    world::CityLayout repeated;
    Check(generator.TryGenerate(city, network, repeated) && Fingerprint(repeated) == hash,
        "incoming link order does not affect the city");
    const auto worker = [&]()
    { world::CityLayout result; return generator.TryGenerate(city, network, result) ? Fingerprint(result) : 0; };
    auto a = std::async(std::launch::async, worker), b = std::async(std::launch::async, worker);
    Check(a.get() == hash && b.get() == hash, "parallel city generation is deterministic");
    auto broken = layout;
    broken.boundary.front().front().x += 1;
    Check(!world::AuditCityLayout(broken).empty(), "broken boundary is detected");
    broken = layout; broken.roads.clear();
    Check(!world::AuditCityLayout(broken).empty(), "unreachable centers and gateways are detected");
    broken = layout; broken.cells.push_back(broken.cells.front());
    Check(!world::AuditCityLayout(broken).empty(), "duplicate city cells are detected");
    broken = layout; broken.cells.front().district = 0;
    Check(!world::AuditCityLayout(broken).empty(), "unassigned district cell is detected");
    broken = layout; ++broken.districts.front().cellCount;
    Check(!world::AuditCityLayout(broken).empty(), "incorrect district size is detected");
    broken = layout; broken.districts.front().seedCell = { 48, 48 };
    Check(!world::AuditCityLayout(broken).empty(), "exterior district seed is detected");
    broken = layout; broken.districts.push_back(broken.districts.front());
    Check(!world::AuditCityLayout(broken).empty(), "duplicate district is detected");
    broken = layout; broken.districts.front().wealth = std::numeric_limits<float>::quiet_NaN();
    Check(!world::AuditCityLayout(broken).empty(), "non-finite district profile is detected");
    const world::CityLayoutGenerator ocean([](world::WorldPosition)
        { world::TerrainSample s; s.ocean = true; return s; });
    Check(!ocean.TryGenerate(city, network, repeated) && Fingerprint(repeated) == hash,
        "failed generation preserves the previous layout");
    const world::CityLayoutGenerator shifted(terrain, world::kWorldSeed + 1);
    Check(shifted.TryGenerate(city, network, repeated) && Fingerprint(repeated) != hash,
        "different layout seed changes the city without moving its anchor");
    city.position = { (std::numeric_limits<std::int64_t>::max)(), 0 };
    Check(!generator.TryGenerate(city, {}, repeated), "unrepresentable boundary is rejected");
}

void TestRepresentative()
{
    const world::TerrainGenerator terrain;
    const world::CityGenerator cities(terrain);
    const world::TransportGenerator transport(terrain, cities);
    std::vector<world::CityAnchor> anchors;
    const int span = world::TransportParameters{}.planningRegionMacroRegions;
    for (int z = 0; z < span; ++z)
        for (int x = 0; x < span; ++x)
        {
            std::vector<world::CityAnchor> region;
            Check(cities.TryGenerateMacroRegion({ x, z }, region), "representative cities load");
            for (const auto& city : region)
            {
                const auto sample = terrain.Sample(city.position);
                if (!sample.ocean && !sample.river) anchors.push_back(city);
            }
        }
    const auto* city = world::SelectRegionalRepresentative(anchors);
    Check(city != nullptr, "land representative exists");
    if (!city) return;
    world::TransportNetwork network;
    world::CityLayout layout;
    Check(transport.TryGenerateMacroRegion(world::GridAt(city->position, world::kMacroRegionSize), network)
        && world::CityLayoutGenerator(terrain).TryGenerate(*city, network, layout),
        "actual representative uses Phase 4 roads as city input");
    const auto issues = world::AuditCityLayout(layout);
    Check(issues.empty(), "actual representative passes footprint and road audits");
    for (const auto& issue : issues) std::cerr << issue << '\n';
}

void TestSettlementScales()
{
    world::CityAnchor city;
    city.id = 501;
    const world::CityLayoutGenerator generator([](world::WorldPosition)
        { return world::TerrainSample{}; });
    for (int grade = 0; grade <= static_cast<int>(world::SettlementType::MegaCity); ++grade)
    {
        city.type = static_cast<world::SettlementType>(grade);
        world::CityLayout layout;
        Check(generator.TryGenerate(city, {}, layout) && world::AuditCityLayout(layout).empty(),
            "each settlement grade has a complete connected district partition");
    }
    const world::CityLayoutGenerator island([](world::WorldPosition p)
    {
        world::TerrainSample sample;
        sample.ocean = p.x < -256 || p.x > 256 || p.z < -256 || p.z > 256;
        return sample;
    });
    world::CityLayout small;
    Check(island.TryGenerate(city, {}, small) && small.growthLimited
        && world::AuditCityLayout(small).empty(), "terrain-limited city permits fewer district types");
    const auto hash = Fingerprint(small);
    city.profile.wealth = std::numeric_limits<float>::quiet_NaN();
    Check(!generator.TryGenerate(city, {}, small) && Fingerprint(small) == hash,
        "non-finite city profile fails without replacing the prior layout");
}
}

int main()
{
    TestLayout();
    TestSettlementScales();
    TestRepresentative();
    if (failures == 0) std::cout << "City layout tests passed.\n";
    return failures == 0 ? 0 : 1;
}
