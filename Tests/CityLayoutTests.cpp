#include <algorithm>
#include <cmath>
#include <future>
#include <iostream>
#include <limits>

#include "../SimpleGame/World/CityLayout.h"
#include "../SimpleGame/World/CityStreets.h"
#include "../SimpleGame/World/CityLots.h"
#include "../SimpleGame/World/CityBuildings.h"
#include "../SimpleGame/World/CityPublicSpaces.h"
#include "../SimpleGame/World/CityDiagnostics.h"
#include "../SimpleGame/World/CityDistrictCores.h"
#include "../SimpleGame/World/CityViewMode.h"
#include "../SimpleGame/World/CityInspection.h"
#include "../SimpleGame/World/CityDesignRules.h"

namespace
{
int failures = 0;
void Check(bool value, const char* message)
{ if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }

std::uint64_t Fingerprint(const world::CityLayout& layout);

void TestInspection()
{
    world::CityLayout layout;
    const auto add = [&](std::uint64_t id, std::uint64_t district, world::BuildingUse use, bool headquarters)
    {
        world::CityLot lot;
        lot.id = id + 1000; lot.district = district;
        lot.roadAccess = { -10000 + static_cast<std::int64_t>(id), 700000 };
        layout.lots.push_back(lot);
        world::CityBuilding b;
        b.id = id; b.lot = lot.id; b.district = district; b.use = use; b.headquarters = headquarters;
        b.entrance = { lot.roadAccess.x, 700010 };
        layout.buildings.push_back(b);
    };
    add(10, 1, world::BuildingUse::OfficeTower, true);
    add(11, 1, world::BuildingUse::ContractOffice, false);
    add(12, 2, world::BuildingUse::Clinic, false);
    add(20, 1, world::BuildingUse::Retail, false);
    add(19, 1, world::BuildingUse::Retail, false);
    add(21, 2, world::BuildingUse::Retail, false);
    add(22, 2, world::BuildingUse::Apartment, false);
    for (const auto type : { world::PublicSpaceType::Park, world::PublicSpaceType::Plaza })
    {
        world::CityPublicSpace space;
        space.id = type == world::PublicSpaceType::Park ? 100 : 101;
        space.district = 2; space.type = type;
        space.roadAccess = { -50000, 30000 }; space.entrance = { -49990, 30000 };
        layout.publicSpaces.push_back(space);
    }
    const auto hash = Fingerprint(layout);
    const auto targets = world::CityInspectionTargets(layout);
    Check(targets.size() == 7 && Fingerprint(layout) == hash,
        "inspection covers landmarks and one shop per district without changing generation");
    Check(!targets.empty() && targets.front().kind == world::CityInspectionKind::Headquarters
        && targets.front().position.x == layout.lots.front().roadAccess.x
        && targets.front().position.z == layout.lots.front().roadAccess.z,
        "inspection starts at the headquarters actual road access");
    Check(std::any_of(targets.begin(), targets.end(), [](const world::CityInspectionTarget& target)
        { return target.id == 19; }) && std::none_of(targets.begin(), targets.end(),
        [](const world::CityInspectionTarget& target) { return target.id == 20 || target.id == 22; }),
        "retail uses smallest stable ID per district and ordinary housing is excluded");
    std::reverse(layout.lots.begin(), layout.lots.end());
    std::reverse(layout.buildings.begin(), layout.buildings.end());
    std::reverse(layout.publicSpaces.begin(), layout.publicSpaces.end());
    const auto reordered = world::CityInspectionTargets(layout);
    Check(reordered.size() == targets.size() && std::equal(targets.begin(), targets.end(), reordered.begin(),
        [](const world::CityInspectionTarget& a, const world::CityInspectionTarget& b)
        { return a.id == b.id && a.district == b.district && a.kind == b.kind
            && a.position.x == b.position.x && a.position.z == b.position.z
            && a.entrance.x == b.entrance.x && a.entrance.z == b.entrance.z; }),
        "itinerary order and access points ignore input order");
    Check(world::CityInspectionTargets({}).empty()
        && world::NextCityInspectionIndex(0, 0, true) == 0
        && world::NextCityInspectionIndex(7, 7, false) == 0
        && world::NextCityInspectionIndex(7, 7, true) == 6
        && world::NextCityInspectionIndex(7, 6, false) == 0
        && world::NextCityInspectionIndex(7, 0, true) == 6
        && world::NextCityInspectionIndex(1, 0, false) == 0,
        "facility navigation handles first selection, wrapping, empty and single lists");
    layout.lots.clear(); layout.publicSpaces.clear();
    Check(world::CityInspectionTargets(layout).empty(), "orphan buildings are not inspection destinations");
}

void TestCityDesignRules()
{
    world::CityAnchor corporate;
    corporate.id = 6001; corporate.position = { -80000, -60000 };
    corporate.type = world::SettlementType::MegaCity;
    corporate.profile.density = 0.95f; corporate.profile.wealth = 0.9f;
    corporate.profile.corporateControl = 0.95f; corporate.profile.verticality = 0.95f;
    corporate.profile.roadRegularity = 0.9f; corporate.profile.crime = 0.15f;
    corporate.profile.pollution = 0.1f; corporate.profile.primaryIndustry = world::IndustryType::Electronics;
    auto industrial = corporate;
    industrial.id = 6002; industrial.profile.wealth = 0.2f; industrial.profile.density = 0.55f;
    industrial.profile.industrialization = 0.95f; industrial.profile.pollution = 0.9f;
    industrial.profile.crime = 0.8f; industrial.profile.corporateControl = 0.3f;
    industrial.profile.verticality = 0.15f; industrial.profile.roadRegularity = 0.35f;
    industrial.profile.primaryIndustry = world::IndustryType::Manufacturing;
    world::CityAnchor town;
    town.id = 6003; town.position = corporate.position; town.type = world::SettlementType::Town;
    town.profile.density = 0.2f; town.profile.wealth = 0.4f; town.profile.verticality = 0.1f;
    const auto corporateRoles = world::CityCenterRoles(corporate);
    const auto industrialRoles = world::CityCenterRoles(industrial);
    const auto hasRole = [](const std::vector<world::UrbanCenterType>& roles, world::UrbanCenterType role)
    { return std::find(roles.begin(), roles.end(), role) != roles.end(); };
    Check(corporateRoles.size() >= 2 && corporateRoles.front() == world::UrbanCenterType::Downtown
        && corporateRoles[1] == world::UrbanCenterType::CorporateCenter
        && !hasRole(corporateRoles, world::UrbanCenterType::IndustrialCenter)
        && !hasRole(corporateRoles, world::UrbanCenterType::OldTown)
        && hasRole(industrialRoles, world::UrbanCenterType::IndustrialCenter)
        && hasRole(industrialRoles, world::UrbanCenterType::OldTown),
        "equal-grade profiles request different functional centers with corporate land reserved early");
    Check(world::CityDistrictGrowthWeight(world::DistrictType::Corporate, corporate.profile)
            > world::CityDistrictGrowthWeight(world::DistrictType::Corporate, industrial.profile)
        && world::CityDistrictGrowthWeight(world::DistrictType::Industrial, industrial.profile)
            > world::CityDistrictGrowthWeight(world::DistrictType::Industrial, corporate.profile)
        && world::CityDistrictGrowthWeight(world::DistrictType::Slum, industrial.profile)
            > world::CityDistrictGrowthWeight(world::DistrictType::Slum, corporate.profile),
        "profile influence changes territorial expansion speeds, not density alone");
    for (int grade = 0; grade <= static_cast<int>(world::SettlementType::MegaCity); ++grade)
        for (const float endpoint : { 0.0f, 1.0f })
        {
            auto boundary = town; boundary.type = static_cast<world::SettlementType>(grade);
            auto& p = boundary.profile;
            p.density = p.wealth = p.corporateControl = p.crime = p.pollution
                = p.industrialization = p.verticality = p.roadRegularity = endpoint;
            auto roles = world::CityCenterRoles(boundary);
            Check(!roles.empty() && roles.front() == world::UrbanCenterType::Downtown
                && roles.size() <= static_cast<std::size_t>((std::min)(6, 1 + grade))
                && roles == world::CityCenterRoles(boundary), "center requests obey grade budgets and are deterministic");
            std::sort(roles.begin(), roles.end());
            Check(std::adjacent_find(roles.begin(), roles.end()) == roles.end(), "no duplicate center roles are requested");
            for (int type = 0; type <= static_cast<int>(world::DistrictType::Government); ++type)
            {
                const double weight = world::CityDistrictGrowthWeight(static_cast<world::DistrictType>(type), p);
                Check(std::isfinite(weight) && weight > 0.0, "district growth stays finite and positive at profile endpoints");
            }
        }
    auto productionTown = town;
    productionTown.profile.primaryIndustry = world::IndustryType::Manufacturing;
    Check(hasRole(world::CityCenterRoles(productionTown), world::UrbanCenterType::IndustrialCenter),
        "primary production can request an industrial center below the industrialization threshold");
    Check(!world::WantsCityNeighborhood(world::DistrictType::Slum, corporate)
        && world::WantsCityNeighborhood(world::DistrictType::Slum, industrial),
        "crime, pollution and wealth affect neighborhood composition");
    auto outpost = town; outpost.type = world::SettlementType::Outpost;
    Check(!world::WantsCityNeighborhood(world::DistrictType::Government, outpost)
        && world::WantsCityNeighborhood(world::DistrictType::ResidentialLow, outpost),
        "small outposts need housing without every metropolitan district");
    Check(world::CityBlockSpan(world::DistrictType::Downtown, corporate)
            < world::CityBlockSpan(world::DistrictType::Downtown, town)
        && world::CityBlockSpan(world::DistrictType::Industrial, industrial) == 3,
        "grade and density alter block scale while freight land retains large blocks");
    Check(world::CityDistrictDensity(world::DistrictType::Downtown, corporate.profile)
        > world::CityDistrictDensity(world::DistrictType::Downtown, town.profile),
        "district density is not overwritten by a fixed metropolis constant");
    Check(world::CityBuildingFloorLimit(world::BuildingUse::OfficeTower, town.type) == 6
        && world::CityBuildingFloorLimit(world::BuildingUse::OfficeTower, corporate.type) == 32,
        "small-town office heights differ structurally from metropolitan towers");
    int corporateOffices = 0, industrialOffices = 0, factories = 0;
    for (std::uint64_t roll = 0; roll < 100; ++roll)
    {
        corporateOffices += world::CityDefaultBuildingUse(world::DistrictType::Commercial,
            corporate.profile, roll) == world::BuildingUse::OfficeTower;
        industrialOffices += world::CityDefaultBuildingUse(world::DistrictType::Commercial,
            industrial.profile, roll) == world::BuildingUse::OfficeTower;
        factories += world::CityDefaultBuildingUse(world::DistrictType::Industrial,
            industrial.profile, roll) == world::BuildingUse::Factory;
    }
    Check(corporateOffices > industrialOffices && factories > 50,
        "corporate control and industrialization affect use distributions, not just colors");
    std::vector<world::CityAnchor> anchors = { town, industrial, corporate };
    const auto* selectedCorporate = world::SelectCitySample(anchors, world::CitySampleKind::Corporate);
    const auto* selectedIndustrial = world::SelectCitySample(anchors, world::CitySampleKind::Industrial);
    const auto* selectedTown = world::SelectCitySample(anchors, world::CitySampleKind::SmallTown);
    Check(selectedCorporate && selectedCorporate->id == corporate.id
        && selectedIndustrial && selectedIndustrial->id == industrial.id
        && selectedTown && selectedTown->id == town.id,
        "comparison selects existing anchors with their real profiles and grades");
    std::reverse(anchors.begin(), anchors.end());
    selectedCorporate = world::SelectCitySample(anchors, world::CitySampleKind::Corporate);
    Check(selectedCorporate && selectedCorporate->id == corporate.id
        && world::SelectCitySample({}, world::CitySampleKind::SmallTown) == nullptr,
        "sample selection ignores input order and handles absent categories");
    auto tied = corporate; tied.id = corporate.id - 1;
    const std::vector<world::CityAnchor> ties = { corporate, tied };
    const auto* tieResult = world::SelectCitySample(ties, world::CitySampleKind::Corporate);
    Check(tieResult && tieResult->id == tied.id
        && world::NextCitySample(world::CitySampleKind::Corporate) == world::CitySampleKind::Industrial
        && world::NextCitySample(world::CitySampleKind::Industrial) == world::CitySampleKind::SmallTown
        && world::NextCitySample(world::CitySampleKind::SmallTown) == world::CitySampleKind::Corporate,
        "ties use stable IDs and comparison categories cycle without changing city data");
    auto invalid = corporate;
    invalid.profile.corporateControl = std::numeric_limits<float>::quiet_NaN();
    Check(!world::ValidCityDesignProfile(invalid.profile)
        && world::CityCenterRoles(invalid).empty()
        && world::SelectCitySample({ invalid }, world::CitySampleKind::Corporate) == nullptr,
        "invalid profile fields cannot silently drive sample selection");
    const world::CityLayoutGenerator generator([](world::WorldPosition) { return world::TerrainSample{}; });
    std::size_t metropolitanCells = 0, metropolitanDistricts = 0;
    for (const auto& anchor : { corporate, industrial, town })
    {
        world::CityLayout layout;
        const bool generated = generator.TryGenerate(anchor, {}, layout);
        Check(generated, "controlled Phase 6 comparison city generates");
        if (!generated) continue;
        Check(world::AuditCityLayout(layout).empty(), "profile variants preserve complete city invariants");
        const auto requested = world::CityCenterRoles(anchor);
        Check(layout.centers.size() <= requested.size(), "terrain cannot introduce an unrequested center role");
        for (const auto& center : layout.centers)
            Check(hasRole(requested, center.type), "realized center roles come from the profile plan");
        const auto summary = world::SummarizeCity(layout, world::AnalyzeCity(layout));
        std::size_t classifiedCells = summary.unknownDistrictCells;
        for (const auto count : summary.districtCells) classifiedCells += count;
        Check(classifiedCells == layout.cells.size() && summary.unknownDistrictCells == 0,
            "profile-driven districts cover the full city in area comparisons");
        if (anchor.id == corporate.id)
        { metropolitanCells = layout.cells.size(); metropolitanDistricts = layout.districts.size(); }
        if (anchor.id == town.id)
        {
            Check(layout.cells.size() < metropolitanCells && layout.districts.size() < metropolitanDistricts,
                "small town has less land and fewer functional districts");
            for (const auto& b : layout.buildings)
                Check(!b.headquarters && b.floors <= world::CityBuildingFloorLimit(b.use, anchor.type),
                    "small-town generated buildings respect their grade height limits");
        }
        world::CityLayout repeated;
        Check(generator.TryGenerate(anchor, {}, repeated) && Fingerprint(repeated) == Fingerprint(layout),
            "each design profile remains deterministic");
        std::cout << "Phase6 sample " << anchor.id << " | cells " << layout.cells.size()
            << " | centers " << layout.centers.size()
            << " | districts " << layout.districts.size() << " | blocks " << layout.blocks.size()
            << " | buildings " << layout.buildings.size() << '\n';
    }
}

void TestViewModes()
{
    const auto buildings = world::LayersForCityView(world::CityViewMode::Buildings);
    const auto parcels = world::LayersForCityView(world::CityViewMode::Parcels);
    const auto roads = world::LayersForCityView(world::CityViewMode::DistrictsAndRoads);
    Check(buildings.buildings && buildings.publicSpaces && !buildings.parcels,
        "normal building view never submits parcel debug layers");
    Check(parcels.parcels && parcels.publicSpaces && !parcels.buildings,
        "parcel inspection excludes occluding buildings");
    Check(!roads.parcels && !roads.buildings && !roads.publicSpaces,
        "district and road inspection excludes lot and vertical content");
    auto mode = world::CityViewMode::Buildings;
    mode = world::NextCityViewMode(mode);
    Check(mode == world::CityViewMode::Parcels, "F3 proceeds from buildings to parcels");
    mode = world::NextCityViewMode(mode);
    Check(mode == world::CityViewMode::DistrictsAndRoads, "F3 proceeds to districts and roads");
    Check(world::NextCityViewMode(mode) == world::CityViewMode::Buildings,
        "F3 wraps back to buildings without regeneration");
}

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
        add(district.coreCell.x); add(district.coreCell.z); add(district.coreSpan);
        for (const float value : { district.density, district.wealth, district.crime,
            district.pollution, district.pedestrianDemand, district.vehicleDemand })
            add(static_cast<std::uint64_t>(value * 1000000.0f));
    }
    for (const auto& ring : layout.boundary)
    { add(ring.size()); for (const auto point : ring) { add(point.x); add(point.z); } }
    for (const auto& center : layout.centers)
    { add(center.id); add(static_cast<std::uint64_t>(center.type)); add(center.position.x); add(center.position.z); }
    for (const auto& node : layout.roadNodes) { add(node.id); add(node.position.x); add(node.position.z); }
    for (const auto& edge : layout.roads)
    {
        add(edge.id); add(edge.a); add(edge.b); add(static_cast<std::uint64_t>(edge.roadClass));
        add(edge.lanes); add(static_cast<std::uint64_t>(edge.speedLimitKph));
    }
    for (const auto& block : layout.blocks)
    {
        add(block.id); add(block.district); add(static_cast<std::uint64_t>(block.areaSquareMeters));
        add(block.labelPosition.x); add(block.labelPosition.z);
        for (const auto node : block.boundaryNodes) add(node);
        for (const auto road : block.frontageRoads) add(road);
        for (const auto& area : block.buildableAreas)
        { add(area.minimum.x); add(area.minimum.z); add(area.maximum.x); add(area.maximum.z); }
    }
    for (const auto& lot : layout.lots)
    {
        add(lot.id); add(lot.publicSpace); add(lot.block); add(lot.district); add(lot.frontageRoad);
        add(lot.bounds.minimum.x); add(lot.bounds.minimum.z);
        add(lot.bounds.maximum.x); add(lot.bounds.maximum.z);
        add(lot.entrance.x); add(lot.entrance.z); add(lot.roadAccess.x); add(lot.roadAccess.z);
    }
    for (const auto& b : layout.buildings)
    {
        add(b.id); add(b.lot); add(b.district); add(static_cast<std::uint64_t>(b.use));
        add(b.footprint.minimum.x); add(b.footprint.minimum.z);
        add(b.footprint.maximum.x); add(b.footprint.maximum.z);
        add(b.floors); add(b.residents); add(b.workers); add(b.opensMinute); add(b.closesMinute);
        add(b.entrance.x); add(b.entrance.z); add(b.interiorSeed); add(b.facadeVariant);
        add(b.headquarters); add(b.enterable);
    }
    for (const auto& space : layout.publicSpaces)
    {
        add(space.id); add(space.block); add(space.district); add(static_cast<std::uint64_t>(space.type));
        add(space.bounds.minimum.x); add(space.bounds.minimum.z); add(space.bounds.maximum.x); add(space.bounds.maximum.z);
        add(space.frontageRoad); add(space.entrance.x); add(space.entrance.z); add(space.roadAccess.x); add(space.roadAccess.z);
    }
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
    for (const auto& district : layout.districts)
        if (district.type == world::DistrictType::Corporate)
        {
            Check(district.coreSpan >= 2 && district.cellCount >= 4,
                "corporate district cannot be starved to a seed sliver on ample land");
            Check(std::any_of(layout.blocks.begin(), layout.blocks.end(), [&](const world::CityBlock& block)
                { return block.district == district.id; }), "protected corporate core produces a real block");
            Check(std::any_of(layout.buildings.begin(), layout.buildings.end(), [&](const world::CityBuilding& b)
                { return b.district == district.id && b.headquarters; }), "headquarters uses available corporate land");
        }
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
    Check(!layout.blocks.empty(), "generated city has bounded road blocks");
    Check(!layout.lots.empty(), "generated city has road-fronting parcels");
    Check(layout.buildings.size() == static_cast<std::size_t>(std::count_if(layout.lots.begin(), layout.lots.end(),
        [](const world::CityLot& lot) { return lot.publicSpace == 0; })), "each non-public parcel receives a building");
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
    broken = layout; broken.districts.front().coreSpan = 4;
    Check(!world::AuditCityLayout(broken).empty(), "invalid protected core span is detected");
    broken = layout; broken.districts.front().coreCell = { (std::numeric_limits<std::int64_t>::max)(), 0 };
    Check(!world::AuditCityLayout(broken).empty(), "unrepresentable protected core is rejected safely");
    if (!layout.blocks.empty())
    {
        broken = layout; broken.blocks.push_back(broken.blocks.front());
        Check(!world::AuditCityLayout(broken).empty(), "duplicate block is detected");
        broken = layout; broken.blocks.front().frontageRoads.front() = 0;
        Check(!world::AuditCityLayout(broken).empty(), "missing block road frontage is detected");
        broken = layout; broken.blocks.front().areaSquareMeters += 1.0;
        Check(!world::AuditCityLayout(broken).empty(), "incorrect block area is detected");
        broken = layout; broken.blocks.clear();
        Check(!world::AuditCityLayout(broken).empty(), "missing bounded road faces are detected");
        broken = layout; broken.roads.front().speedLimitKph = 0.0f;
        Check(!world::AuditCityLayout(broken).empty(), "invalid street traffic attributes are detected");
    }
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

void TestTerracedFootprint()
{
    world::CityAnchor city;
    city.id = 9001;
    city.type = world::SettlementType::Town;
    const world::CityLayoutGenerator generator([](world::WorldPosition p)
    {
        world::TerrainSample sample;
        sample.terraced = true;
        sample.elevationMeters = p.x > 200 ? 48.0f : 24.0f;
        return sample;
    });
    world::CityLayout layout;
    Check(generator.TryGenerate(city, {}, layout) && !layout.cells.empty(),
        "terraced city grows on the available plateau");
    for (const auto& cell : layout.cells)
        Check(cell.position.x + layout.cellMeters / 2 <= 200,
            "urban footprint cannot straddle a step hidden by a coarse slope average");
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
    const bool generated = transport.TryGenerateMacroRegion(world::GridAt(city->position, world::kMacroRegionSize), network)
        && world::CityLayoutGenerator(terrain).TryGenerate(*city, network, layout);
    Check(generated, "actual representative uses Phase 4 roads as city input");
    if (!generated) return;
    const auto issues = world::AuditCityLayout(layout);
    Check(issues.empty(), "actual representative passes footprint and road audits");
    for (const auto& issue : issues) std::cerr << issue << '\n';
    const auto diagnostics = world::AnalyzeCity(layout);
    for (const auto& observation : diagnostics.observations)
        std::cerr << "City observation " << static_cast<int>(observation.kind) << ": " << observation.message << '\n';
    Check(diagnostics.observations.empty(), "default representative has no unresolved facility/land observations");
    Check(!layout.buildings.empty() && !layout.publicSpaces.empty()
        && diagnostics.reachableRoadNodes == diagnostics.roadNodes
        && diagnostics.reachableBuildings == layout.buildings.size()
        && diagnostics.reachablePublicSpaces == layout.publicSpaces.size(),
        "all actual representative roads and facility access points reach the root");
    std::size_t headquarters = 0, contracts = 0;
    for (const auto& building : layout.buildings)
    { headquarters += building.headquarters; contracts += building.use == world::BuildingUse::ContractOffice; }
    Check(headquarters == 1 && contracts >= 3, "representative retains its headquarters and three contract offices");
    const auto targets = world::CityInspectionTargets(layout);
    for (const auto kind : { world::CityInspectionKind::Headquarters, world::CityInspectionKind::ContractOffice,
        world::CityInspectionKind::Clinic, world::CityInspectionKind::Retail,
        world::CityInspectionKind::Park, world::CityInspectionKind::Plaza })
        Check(std::any_of(targets.begin(), targets.end(), [kind](const world::CityInspectionTarget& target)
            { return target.kind == kind; }), "all six facility categories can be inspected in the real city");
    for (const auto& target : targets)
    {
        const auto same = [&](world::WorldPosition p)
        { return p.x == target.position.x && p.z == target.position.z; };
        bool actualAccess = false;
        for (const auto& building : layout.buildings)
            if (building.id == target.id)
                for (const auto& lot : layout.lots)
                    if (lot.id == building.lot) actualAccess |= same(lot.roadAccess);
        for (const auto& space : layout.publicSpaces)
            if (space.id == target.id) actualAccess |= same(space.roadAccess);
        Check(actualAccess, "real inspection itinerary uses source facility road access, not footprint centers");
    }
    const auto fingerprint = Fingerprint(layout);
    std::reverse(network.links.begin(), network.links.end());
    world::CityLayout repeated;
    Check(world::CityLayoutGenerator(terrain).TryGenerate(*city, network, repeated)
        && Fingerprint(repeated) == fingerprint, "actual representative regenerates identically with reordered input links");
    std::cout << "Representative city " << city->id << " | layout version " << world::kCityLayoutGeneratorVersion
        << " | structural issues " << issues.size() << " | observations " << diagnostics.observations.size()
        << " | buildings " << diagnostics.reachableBuildings << '/' << layout.buildings.size()
        << " | public spaces " << diagnostics.reachablePublicSpaces << '/' << layout.publicSpaces.size()
        << " | inspection stops " << targets.size() << " | fingerprint " << fingerprint << '\n';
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

world::CityLayout StreetFixture(world::DistrictType type, int radius = 3)
{
    world::CityLayout layout;
    layout.anchor.type = world::SettlementType::City;
    layout.anchor.profile.density = 0.5f;
    layout.anchor.profile.roadRegularity = 1.0f; // Explicit uniform-grid control for fixed geometry tests.
    layout.anchor.id = 701;
    layout.anchor.position = { -50000, -70000 };
    world::UrbanDistrict district;
    district.id = 702; district.type = type;
    layout.districts.push_back(district);
    for (int z = -radius; z <= radius; ++z)
        for (int x = -radius; x <= radius; ++x)
        {
            world::UrbanCell cell;
            cell.coordinate = { x, z }; cell.district = district.id;
            cell.id = world::StableId(world::kWorldSeed, world::SeedCategory::CityLayout,
                cell.coordinate, 1, world::kCityLayoutGeneratorVersion);
            Check(world::TryMove(layout.anchor.position, x * layout.cellMeters,
                z * layout.cellMeters, cell.position), "street fixture position fits");
            layout.cells.push_back(cell);
        }
    return layout;
}

void TestStreetFaces()
{
    auto downtown = StreetFixture(world::DistrictType::Downtown);
    auto industry = StreetFixture(world::DistrictType::Industrial);
    Check(world::TryGenerateCityStreets(downtown, world::kWorldSeed)
        && world::AuditCityBlocks(downtown).empty(), "fine street grid forms valid faces");
    Check(world::TryGenerateCityStreets(industry, world::kWorldSeed)
        && world::AuditCityBlocks(industry).empty(), "industrial street grid forms valid faces");
    Check(downtown.blocks.size() == 36 && !industry.blocks.empty() && industry.blocks.size() <= 4,
        "same land supports smaller downtown blocks and larger industrial blocks");
    for (const auto& block : industry.blocks)
        Check(block.areaSquareMeters >= 9.0 * industry.cellMeters * industry.cellMeters,
            "industrial fixture retains large blocks after elongated merging");
    const auto hash = Fingerprint(industry);
    std::reverse(industry.cells.begin(), industry.cells.end());
    std::reverse(industry.roadNodes.begin(), industry.roadNodes.end());
    std::reverse(industry.roads.begin(), industry.roads.end());
    // Cell order is not part of this stage's contract; restore only that order
    // before comparing the complete layout fingerprint.
    Check(world::TryGenerateCityStreets(industry, world::kWorldSeed), "street stage can be repeated");
    std::reverse(industry.cells.begin(), industry.cells.end());
    Check(Fingerprint(industry) == hash, "street stage ignores road/node/cell input order");
    auto hole = StreetFixture(world::DistrictType::Downtown);
    hole.cells.erase(std::remove_if(hole.cells.begin(), hole.cells.end(),
        [](const world::UrbanCell& cell) { return cell.coordinate.x == 1 && cell.coordinate.z == 1; }),
        hole.cells.end());
    Check(world::TryGenerateCityStreets(hole, world::kWorldSeed)
        && world::AuditCityBlocks(hole).empty() && hole.blocks.size() == 32,
        "four faces touching a missing terrain cell are excluded");
    auto narrow = StreetFixture(world::DistrictType::Downtown);
    narrow.cells.erase(std::remove_if(narrow.cells.begin(), narrow.cells.end(),
        [](const world::UrbanCell& cell) { return cell.coordinate.z != 0; }), narrow.cells.end());
    Check(world::TryGenerateCityStreets(narrow, world::kWorldSeed)
        && narrow.blocks.empty() && world::AuditCityBlocks(narrow).empty(),
        "a narrow unclosed region does not fabricate a block");
    if (!downtown.blocks.empty())
    {
        auto broken = downtown;
        broken.blocks.front().boundaryNodes.front() = 0;
        Check(!world::AuditCityBlocks(broken).empty(), "unknown block node is detected");
        broken = downtown;
        std::reverse(broken.blocks.front().boundaryNodes.begin(), broken.blocks.front().boundaryNodes.end());
        Check(!world::AuditCityBlocks(broken).empty(), "invalid block winding/frontage order is detected");
        broken = downtown;
        broken.blocks.front().labelPosition = { 0, 0 };
        Check(!world::AuditCityBlocks(broken).empty(), "exterior block label is detected");
    }
}

void TestBlockVariation()
{
    auto regular = StreetFixture(world::DistrictType::Downtown);
    auto mixed = regular; mixed.anchor.profile.roadRegularity = 0.0f;
    Check(world::CityBlockVariationFor(world::DistrictType::Downtown, regular.anchor.profile) == world::CityBlockVariation::Uniform
        && world::CityBlockVariationFor(world::DistrictType::Downtown, mixed.anchor.profile) == world::CityBlockVariation::Mixed
        && world::CityBlockVariationFor(world::DistrictType::Industrial, regular.anchor.profile) == world::CityBlockVariation::Elongated,
        "district function and road regularity select distinct block-shape policies");
    Check(world::TryGenerateCityStreets(regular, world::kWorldSeed)
        && world::TryGenerateCityStreets(mixed, world::kWorldSeed), "uniform and mixed block fixtures generate");
    const auto uniformSummary = world::SummarizeCity(regular, world::AnalyzeCity(regular));
    const auto mixedAccess = world::AnalyzeCity(mixed);
    const auto mixedSummary = world::SummarizeCity(mixed, mixedAccess);
    Check(uniformSummary.concaveBlocks == 0 && mixedSummary.concaveBlocks > 0
        && mixed.blocks.size() < regular.blocks.size(), "low regularity produces actual concave faces, not cosmetic parcel shapes");
    double regularArea = 0.0, mixedArea = 0.0;
    for (const auto& block : regular.blocks) regularArea += block.areaSquareMeters;
    for (const auto& block : mixed.blocks) mixedArea += block.areaSquareMeters;
    Check(regularArea == mixedArea && mixedSummary.unclassifiedBlocks == 0
        && world::AuditCityBlocks(mixed).empty()
        && mixedAccess.reachableRoadNodes == mixedAccess.roadNodes,
        "merging conserves bounded-face area and connected valid road geometry");
    auto protectedGrid = regular;
    protectedGrid.anchor.profile.roadRegularity = 0.0f;
    Check(world::TryGenerateCityStreets(protectedGrid, world::kWorldSeed), "existing rooted roads survive shape variation");
    for (const auto& road : regular.roads)
        if (road.roadClass <= world::UrbanRoadClass::Collector)
        {
            const auto found = std::find_if(protectedGrid.roads.begin(), protectedGrid.roads.end(),
                [&](const world::UrbanRoadEdge& candidate) { return candidate.id == road.id; });
            Check(found != protectedGrid.roads.end() && found->a == road.a && found->b == road.b
                && found->roadClass == road.roadClass, "arterial and collector edges are never removed or demoted");
        }
    const auto hash = Fingerprint(mixed);
    std::reverse(mixed.cells.begin(), mixed.cells.end());
    std::reverse(mixed.roads.begin(), mixed.roads.end());
    std::reverse(mixed.roadNodes.begin(), mixed.roadNodes.end());
    Check(world::TryGenerateCityStreets(mixed, world::kWorldSeed), "mixed streets can regenerate from reordered inputs");
    std::reverse(mixed.cells.begin(), mixed.cells.end());
    Check(Fingerprint(mixed) == hash, "block-shape choices and IDs are deterministic across street rebuilds");
    Check(world::TryGenerateCityLots(mixed, world::kWorldSeed) && world::AuditCityLots(mixed).empty()
        && world::TryGenerateCityBuildings(mixed, world::kWorldSeed) && world::AuditCityBuildings(mixed).empty()
        && world::AuditCityAccess(mixed).empty() && !mixed.buildings.empty(),
        "generated concave blocks continue through setback parcels to accessible buildings");
    for (const auto type : { world::DistrictType::Corporate, world::DistrictType::Government })
    {
        auto low = StreetFixture(type), high = low;
        low.anchor.profile.roadRegularity = 0.0f;
        Check(world::TryGenerateCityStreets(low, world::kWorldSeed) && world::TryGenerateCityStreets(high, world::kWorldSeed)
            && Fingerprint(low) == Fingerprint(high), "corporate and state districts retain their ordered geometry");
    }
    auto freight = StreetFixture(world::DistrictType::Logistics, 6);
    Check(world::TryGenerateCityStreets(freight, world::kWorldSeed)
        && world::AuditCityBlocks(freight).empty()
        && world::SummarizeCity(freight, world::AnalyzeCity(freight)).elongatedBlocks > 0,
        "freight geometry contains elongated road-bounded blocks");
    auto hole = StreetFixture(world::DistrictType::Downtown);
    hole.anchor.profile.roadRegularity = 0.0f;
    hole.cells.erase(std::remove_if(hole.cells.begin(), hole.cells.end(),
        [](const world::UrbanCell& cell) { return cell.coordinate.x == 1 && cell.coordinate.z == 1; }), hole.cells.end());
    Check(world::TryGenerateCityStreets(hole, world::kWorldSeed) && world::AuditCityBlocks(hole).empty(),
        "irregular merging never fills missing terrain inside a face");
    auto detached = StreetFixture(world::DistrictType::Downtown, 4);
    detached.cells.erase(std::remove_if(detached.cells.begin(), detached.cells.end(),
        [](const world::UrbanCell& cell)
        { return !(cell.coordinate.z == 0 && cell.coordinate.x >= 0)
            && !(cell.coordinate.z == 1 && cell.coordinate.x >= 3); }), detached.cells.end());
    detached.districts.front().seedCell = { 3, 1 };
    const world::GridCoordinate loop[] = { { 3, 0 }, { 4, 0 }, { 4, 1 }, { 3, 1 } };
    for (std::size_t i = 0; i < 4; ++i)
    {
        world::WorldPosition position;
        Check(world::TryMove(detached.anchor.position, loop[i].x * detached.cellMeters,
            loop[i].z * detached.cellMeters, position), "detached loop coordinates fit");
        detached.roadNodes.push_back({ 9000 + i, position });
        detached.roads.push_back({ 9100 + i, 9000 + i, 9000 + (i + 1) % 4, world::UrbanRoadClass::Local, 2, 25.0f });
    }
    Check(world::TryGenerateCityStreets(detached, world::kWorldSeed), "a detached pre-existing loop gets a rooted connector");
    const auto detachedAccess = world::AnalyzeCity(detached);
    Check(world::AuditCityBlocks(detached).empty() && detachedAccess.reachableRoadNodes == detachedAccess.roadNodes,
        "existing nodes and closed loops are not mistaken for root connectivity");
}

void TestCoarseDistrictFallback()
{
    for (const auto type : { world::DistrictType::Logistics, world::DistrictType::Industrial,
        world::DistrictType::Government })
        for (const int span : { 1, 2 })
        {
            if (type == world::DistrictType::Government && span == 2) continue;
            auto layout = StreetFixture(type);
            layout.cells.erase(std::remove_if(layout.cells.begin(), layout.cells.end(),
                [span](const world::UrbanCell& cell) { return cell.coordinate.x < 0
                    || cell.coordinate.z < 0 || cell.coordinate.x > span || cell.coordinate.z > span; }),
                layout.cells.end());
            Check(world::TryGenerateCityStreets(layout, world::kWorldSeed)
                && world::AuditCityBlocks(layout).empty() && layout.blocks.size() == 1,
                "coarse district with a smaller complete patch receives one real block");
            if (!layout.blocks.empty())
                Check(layout.blocks.front().areaSquareMeters == static_cast<double>(span * span)
                    * layout.cellMeters * layout.cellMeters,
                    "fallback prefers the largest fitting industrial or freight block");
            const auto hash = Fingerprint(layout);
            std::reverse(layout.cells.begin(), layout.cells.end());
            std::reverse(layout.roads.begin(), layout.roads.end());
            std::reverse(layout.roadNodes.begin(), layout.roadNodes.end());
            Check(world::TryGenerateCityStreets(layout, world::kWorldSeed),
                "coarse fallback supports repeated generation with reordered inputs");
            std::reverse(layout.cells.begin(), layout.cells.end());
            Check(Fingerprint(layout) == hash, "coarse fallback geometry and IDs are order independent");
            Check(world::TryGenerateCityLots(layout, world::kWorldSeed)
                && world::AuditCityLots(layout).empty() && !layout.lots.empty()
                && world::TryGenerateCityBuildings(layout, world::kWorldSeed)
                && world::AuditCityBuildings(layout).empty() && !layout.buildings.empty(),
                "coarse fallback continues through valid parcels to occupied buildings");
        }

    auto invalid = StreetFixture(world::DistrictType::Corporate);
    invalid.districts.front().coreSpan = 3;
    invalid.districts.front().coreCell.x = (std::numeric_limits<std::int64_t>::min)();
    const auto invalidHash = Fingerprint(invalid);
    Check(!world::TryGenerateCityStreets(invalid, world::kWorldSeed)
        && Fingerprint(invalid) == invalidHash,
        "extreme core origin is rejected before overflowing grid alignment or changing output");
    invalid = StreetFixture(world::DistrictType::Corporate);
    invalid.districts.front().coreSpan = 4;
    const auto invalidSpanHash = Fingerprint(invalid);
    Check(!world::TryGenerateCityStreets(invalid, world::kWorldSeed)
        && Fingerprint(invalid) == invalidSpanHash, "unsupported core span fails before street mutation");

    auto narrow = StreetFixture(world::DistrictType::Logistics);
    narrow.cells.erase(std::remove_if(narrow.cells.begin(), narrow.cells.end(),
        [](const world::UrbanCell& cell) { return cell.coordinate.z != 0; }), narrow.cells.end());
    Check(world::TryGenerateCityStreets(narrow, world::kWorldSeed)
        && narrow.blocks.empty() && world::AuditCityBlocks(narrow).empty(),
        "freight fallback does not invent land across a narrow corridor");

    auto mixed = StreetFixture(world::DistrictType::Logistics);
    mixed.cells.erase(std::remove_if(mixed.cells.begin(), mixed.cells.end(),
        [](const world::UrbanCell& cell) { return cell.coordinate.x < 0 || cell.coordinate.x > 1
            || cell.coordinate.z < 0 || cell.coordinate.z > 1; }), mixed.cells.end());
    world::UrbanDistrict neighbor;
    neighbor.id = 703; neighbor.type = world::DistrictType::Industrial;
    neighbor.seedCell = { 1, 1 };
    mixed.districts.push_back(neighbor);
    for (auto& cell : mixed.cells)
        if (cell.coordinate.x == 1 && cell.coordinate.z == 1) cell.district = neighbor.id;
    Check(world::TryGenerateCityStreets(mixed, world::kWorldSeed)
        && mixed.blocks.empty() && world::AuditCityBlocks(mixed).empty(),
        "freight fallback never takes a neighboring district's corner to complete a loop");
}

world::CityLayout ParcelFixture(bool concave, world::UrbanRoadClass roadClass, int width = 256,
    world::WorldPosition origin = { -80000, 50000 })
{
    world::CityLayout layout;
    layout.anchor.id = 801; layout.anchor.position = origin;
    world::UrbanDistrict district;
    district.id = 802; district.type = world::DistrictType::Commercial;
    layout.districts.push_back(district);
    const std::vector<world::WorldPosition> points = concave
        ? std::vector<world::WorldPosition>{ { 0, 0 }, { 256, 0 }, { 256, 128 },
            { 128, 128 }, { 128, 256 }, { 0, 256 } }
        : std::vector<world::WorldPosition>{ { 0, 0 }, { width, 0 }, { width, 256 }, { 0, 256 } };
    world::CityBlock block;
    block.id = 803; block.district = district.id;
    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const auto node = 900 + static_cast<std::uint64_t>(i);
        const auto next = 900 + static_cast<std::uint64_t>((i + 1) % points.size());
        world::WorldPosition p;
        Check(world::TryMove(origin, points[i].x, points[i].z, p), "parcel fixture position fits");
        layout.roadNodes.push_back({ node, p });
        layout.roads.push_back({ node + 100, node, next, roadClass, 2, 25.0f });
        block.boundaryNodes.push_back(node); block.frontageRoads.push_back(node + 100);
    }
    layout.blocks.push_back(block);
    return layout;
}

double BuildableArea(const world::CityLayout& layout)
{
    double result = 0.0;
    for (const auto& block : layout.blocks)
        for (const auto& area : block.buildableAreas)
            result += world::TransportCoordinateDelta(area.minimum.x, area.maximum.x)
                * world::TransportCoordinateDelta(area.minimum.z, area.maximum.z);
    return result;
}

void TestParcels()
{
    auto arterial = ParcelFixture(false, world::UrbanRoadClass::Arterial);
    auto alley = ParcelFixture(false, world::UrbanRoadClass::Alley);
    Check(world::TryGenerateCityLots(arterial, world::kWorldSeed)
        && world::AuditCityLots(arterial).empty() && !arterial.lots.empty(),
        "arterial road block receives valid set-back parcels");
    Check(world::TryGenerateCityLots(alley, world::kWorldSeed)
        && world::AuditCityLots(alley).empty(), "alley setbacks are valid");
    Check(BuildableArea(arterial) == 236.0 * 236.0 && BuildableArea(alley) == 248.0 * 248.0,
        "logical road width and sidewalk determine exact rectangular setbacks");
    const auto hash = Fingerprint(arterial);
    std::reverse(arterial.roads.begin(), arterial.roads.end());
    std::reverse(arterial.roadNodes.begin(), arterial.roadNodes.end());
    Check(world::TryGenerateCityLots(arterial, world::kWorldSeed), "lot stage can be repeated");
    std::reverse(arterial.roads.begin(), arterial.roads.end());
    std::reverse(arterial.roadNodes.begin(), arterial.roadNodes.end());
    Check(Fingerprint(arterial) == hash, "parcel IDs and geometry ignore road/node input order");
    auto concave = ParcelFixture(true, world::UrbanRoadClass::Local);
    Check(world::TryGenerateCityLots(concave, world::kWorldSeed)
        && world::AuditCityLots(concave).empty() && !concave.lots.empty(),
        "concave block is decomposed without convex-hull filling");
    for (const auto& area : concave.blocks.front().buildableAreas)
        Check(world::TransportCoordinateDelta(concave.anchor.position.x, area.maximum.x) <= 128.0
            || world::TransportCoordinateDelta(concave.anchor.position.z, area.maximum.z) <= 128.0,
            "buildable rectangles exclude the concave notch");
    auto narrow = ParcelFixture(false, world::UrbanRoadClass::Arterial, 16);
    Check(world::TryGenerateCityLots(narrow, world::kWorldSeed) && narrow.lots.empty()
        && narrow.blocks.front().buildableAreas.empty() && world::AuditCityLots(narrow).empty(),
        "road setback can consume an entire narrow block without inventing parcels");
    auto far = ParcelFixture(false, world::UrbanRoadClass::Local, 256,
        { (std::numeric_limits<std::int64_t>::max)() - 1024,
          (std::numeric_limits<std::int64_t>::min)() + 1024 });
    Check(world::TryGenerateCityLots(far, world::kWorldSeed) && world::AuditCityLots(far).empty(),
        "parcel clipping retains precision near int64 world limits");
    if (!arterial.lots.empty())
    {
        auto broken = arterial;
        auto duplicate = broken.lots.front(); duplicate.id ^= 1;
        broken.lots.push_back(duplicate);
        Check(!world::AuditCityLots(broken).empty(), "overlapping parcel geometry is detected");
        broken = arterial; broken.lots.front().frontageRoad = 0;
        Check(!world::AuditCityLots(broken).empty(), "missing parcel frontage is detected");
        broken = arterial; ++broken.lots.front().entrance.x;
        Check(!world::AuditCityLots(broken).empty(), "invalid parcel entrance is detected");
        broken = arterial; broken.lots.front().block = 0;
        Check(!world::AuditCityLots(broken).empty(), "unknown parent block is detected");
        broken = arterial; broken.blocks.front().buildableAreas.front().minimum.x -= 1;
        Check(!world::AuditCityLots(broken).empty(), "setback geometry tampering is detected");
    }
}

void TestBuildings()
{
    world::CityLayout layout;
    layout.anchor.id = 1001; layout.anchor.type = world::SettlementType::City;
    layout.anchor.profile.verticality = 0.8f;
    for (int i = 0; i < 3; ++i)
    {
        world::UrbanDistrict district;
        district.id = 1100 + i; district.density = 0.8f;
        district.wealth = i == 0 ? 0.9f : 0.2f;
        district.type = i == 0 ? world::DistrictType::Corporate
            : (i == 1 ? world::DistrictType::ResidentialLow : world::DistrictType::Commercial);
        layout.districts.push_back(district);
    }
    for (int i = 0; i < 30; ++i)
    {
        world::CityLot lot;
        lot.id = 1200 + i; lot.district = 1100 + i % 3;
        lot.bounds = { { -80000 + i * 64, -50000 }, { -79952 + i * 64, -49952 } };
        lot.entrance = { -79976 + i * 64, -50000 };
        lot.roadAccess = { lot.entrance.x, -50006 };
        layout.lots.push_back(lot);
    }
    Check(world::TryGenerateCityBuildings(layout, world::kWorldSeed)
        && world::AuditCityBuildings(layout).empty(), "buildings fit parcels and retain road-facing doors");
    Check(layout.buildings.size() == 30, "one building per valid parcel");
    int hq = 0, contracts = 0;
    for (const auto& b : layout.buildings)
    { hq += b.headquarters; contracts += b.use == world::BuildingUse::ContractOffice; }
    Check(hq == 1 && contracts >= 3, "viable city reserves a headquarters and three contract offices");
    const auto coverage = world::AnalyzeCityContracts(layout);
    Check(coverage.offices == 3 && coverage.districts == 3 && coverage.eligibleDistricts == 3,
        "available neighborhoods receive distinct contract offices without displacing services");
    const auto summary = world::SummarizeCity(layout, world::AnalyzeCity(layout));
    Check(summary.contractOffices == coverage.offices && summary.contractDistricts == coverage.districts,
        "comparison reports actual contract office coverage");
    auto concentrated = layout;
    for (auto& b : concentrated.buildings)
        if (b.use == world::BuildingUse::ContractOffice) { b.use = world::BuildingUse::OfficeTower; b.enterable = false; }
    int placed = 0;
    for (auto& b : concentrated.buildings)
        if (placed < 3 && b.district == layout.districts.front().id && !b.headquarters
            && b.use != world::BuildingUse::Clinic && b.use != world::BuildingUse::Retail)
        { b.use = world::BuildingUse::ContractOffice; b.enterable = true; b.floors = 1; ++placed; }
    Check(placed == 3, "concentration regression has enough unprotected buildings in one district");
    const auto concentratedIssues = world::AuditCityBuildings(concentrated);
    Check(std::find(concentratedIssues.begin(), concentratedIssues.end(),
        "Contract offices are concentrated despite available districts.") != concentratedIssues.end(),
        "building audit detects avoidable concentration separately from missing offices");
    const auto concentratedReport = world::AnalyzeCity(concentrated);
    Check(std::any_of(concentratedReport.observations.begin(), concentratedReport.observations.end(),
        [](const world::CityDiagnostic& d) { return d.kind == world::CityDiagnosticKind::ConcentratedContracts; }),
        "planning diagnostics explain avoidable contract concentration");
    for (const int availableDistricts : { 1, 2 })
    {
        auto limited = layout;
        for (std::size_t i = 0; i < limited.lots.size(); ++i)
            limited.lots[i].district = layout.districts[i % availableDistricts].id;
        Check(world::TryGenerateCityBuildings(limited, world::kWorldSeed) && world::AuditCityBuildings(limited).empty(),
            "limited districts can share offices without fabricating new lots");
        const auto limitedCoverage = world::AnalyzeCityContracts(limited);
        Check(limitedCoverage.offices == 3 && limitedCoverage.districts == static_cast<std::size_t>(availableDistricts),
            "fallback retains three offices while using all available districts");
    }
    auto commercialOnly = layout;
    for (auto& lot : commercialOnly.lots) lot.district = 1102;
    Check(world::TryGenerateCityBuildings(commercialOnly, world::kWorldSeed), "single commercial district generates services");
    for (const auto use : { world::BuildingUse::Clinic, world::BuildingUse::Retail })
        Check(std::any_of(commercialOnly.buildings.begin(), commercialOnly.buildings.end(),
            [use](const world::CityBuilding& b) { return b.use == use; }),
            "fallback global services stay protected when income-band districts are absent");
    const auto hash = Fingerprint(layout);
    std::reverse(layout.lots.begin(), layout.lots.end());
    std::reverse(layout.districts.begin(), layout.districts.end());
    Check(world::TryGenerateCityBuildings(layout, world::kWorldSeed), "building stage repeats");
    std::reverse(layout.lots.begin(), layout.lots.end());
    std::reverse(layout.districts.begin(), layout.districts.end());
    Check(Fingerprint(layout) == hash, "building generation ignores parcel/district input order");
    if (layout.buildings.empty()) return;
    auto broken = layout; broken.buildings.front().footprint.minimum = layout.lots.front().bounds.minimum;
    Check(!world::AuditCityBuildings(broken).empty(), "building parcel infringement is detected");
    broken = layout; ++broken.buildings.front().entrance.x;
    Check(!world::AuditCityBuildings(broken).empty(), "disconnected building door is detected");
    broken = layout; broken.buildings.push_back(broken.buildings.front());
    Check(!world::AuditCityBuildings(broken).empty(), "two buildings on one parcel are detected");
    broken = layout; broken.buildings.clear();
    Check(!world::AuditCityBuildings(broken).empty(), "missing buildings are detected");
    broken = layout;
    for (auto& b : broken.buildings) if (b.headquarters) b.floors = 1;
    Check(!world::AuditCityBuildings(broken).empty(), "headquarters must be the tallest");
    broken = layout;
    for (auto& b : broken.buildings)
        if (b.use == world::BuildingUse::ContractOffice) b.use = world::BuildingUse::Retail;
    Check(!world::AuditCityBuildings(broken).empty(), "missing feasible contract offices are detected");
    broken = layout; broken.buildings.front().closesMinute = 1441;
    Check(!world::AuditCityBuildings(broken).empty(), "invalid building opening hours are detected");
    auto sparse = layout; sparse.lots.resize(1);
    Check(world::TryGenerateCityBuildings(sparse, world::kWorldSeed)
        && world::AuditCityBuildings(sparse).empty(), "small land supply does not fabricate overlapping services");
    const auto sparseHash = Fingerprint(sparse);
    sparse.anchor.profile.verticality = std::numeric_limits<float>::quiet_NaN();
    Check(!world::TryGenerateCityBuildings(sparse, world::kWorldSeed) && Fingerprint(sparse) == sparseHash,
        "invalid verticality is rejected before replacing buildings");
}

void TestPublicSpaces()
{
    auto fallback = StreetFixture(world::DistrictType::ResidentialHigh);
    fallback.cells.erase(std::remove_if(fallback.cells.begin(), fallback.cells.end(),
        [](const world::UrbanCell& c) { return c.coordinate.x < 0 || c.coordinate.x > 1
            || c.coordinate.z < 0 || c.coordinate.z > 1; }), fallback.cells.end());
    Check(world::TryGenerateCityStreets(fallback, world::kWorldSeed)
        && fallback.blocks.size() == 1 && world::AuditCityBlocks(fallback).empty(),
        "small rich district receives a real fallback service block");
    auto layout = ParcelFixture(false, world::UrbanRoadClass::Local);
    layout.anchor.type = world::SettlementType::City;
    layout.districts.front().type = world::DistrictType::ResidentialHigh;
    layout.districts.front().wealth = 0.9f;
    auto poor = ParcelFixture(false, world::UrbanRoadClass::Local, 256, { -79000, 50000 });
    poor.districts.front().id += 10000; poor.districts.front().type = world::DistrictType::ResidentialLow;
    poor.districts.front().wealth = 0.2f;
    poor.blocks.front().id += 10000; poor.blocks.front().district = poor.districts.front().id;
    for (auto& node : poor.roadNodes) node.id += 10000;
    for (auto& road : poor.roads) { road.id += 10000; road.a += 10000; road.b += 10000; }
    for (auto& node : poor.blocks.front().boundaryNodes) node += 10000;
    for (auto& road : poor.blocks.front().frontageRoads) road += 10000;
    Check(world::TryGenerateCityLots(layout, world::kWorldSeed)
        && world::TryGenerateCityLots(poor, world::kWorldSeed), "park fixture parcels generate");
    layout.districts.insert(layout.districts.end(), poor.districts.begin(), poor.districts.end());
    layout.blocks.insert(layout.blocks.end(), poor.blocks.begin(), poor.blocks.end());
    layout.roadNodes.insert(layout.roadNodes.end(), poor.roadNodes.begin(), poor.roadNodes.end());
    layout.roads.insert(layout.roads.end(), poor.roads.begin(), poor.roads.end());
    layout.lots.insert(layout.lots.end(), poor.lots.begin(), poor.lots.end());
    Check(world::TryGenerateCityPublicSpaces(layout, world::kWorldSeed)
        && world::AuditCityPublicSpaces(layout).empty(), "road-facing parks preserve usable service parcels");
    double richArea = 0.0, poorArea = 0.0;
    for (const auto& space : layout.publicSpaces)
    {
        const double area = world::TransportCoordinateDelta(space.bounds.minimum.x, space.bounds.maximum.x)
            * world::TransportCoordinateDelta(space.bounds.minimum.z, space.bounds.maximum.z);
        if (space.district == layout.districts.front().id) richArea += area;
        else poorArea += area;
    }
    Check(richArea > poorArea && poorArea > 0.0, "rich park is substantially larger than poor park");
    Check(world::TryGenerateCityBuildings(layout, world::kWorldSeed)
        && world::AuditCityBuildings(layout).empty(), "public reservations preserve headquarters and services");
    const auto hash = Fingerprint(layout);
    std::reverse(layout.lots.begin(), layout.lots.end());
    std::reverse(layout.blocks.begin(), layout.blocks.end());
    Check(world::TryGenerateCityPublicSpaces(layout, world::kWorldSeed)
        && world::TryGenerateCityBuildings(layout, world::kWorldSeed), "public reservations can be replanned");
    std::reverse(layout.lots.begin(), layout.lots.end());
    std::reverse(layout.blocks.begin(), layout.blocks.end());
    Check(Fingerprint(layout) == hash, "public-space geometry ignores input order and prior reservations");
    if (!layout.publicSpaces.empty())
    {
        auto broken = layout; broken.publicSpaces.push_back(broken.publicSpaces.front());
        Check(!world::AuditCityPublicSpaces(broken).empty(), "duplicate public space is detected");
        broken = layout; ++broken.publicSpaces.front().entrance.x;
        Check(!world::AuditCityPublicSpaces(broken).empty(), "invalid park access is detected");
        broken = layout;
        for (auto& lot : broken.lots) lot.publicSpace = 0;
        Check(!world::AuditCityPublicSpaces(broken).empty(), "park/building parcel overlap is detected");
        broken = layout;
        for (auto& lot : broken.lots) if (lot.publicSpace != 0) { lot.publicSpace = 1; break; }
        Check(!world::AuditCityPublicSpaces(broken).empty(), "orphan park reservation is detected");
    }
    auto scarce = ParcelFixture(false, world::UrbanRoadClass::Local);
    scarce.districts.front().type = world::DistrictType::ResidentialHigh; scarce.districts.front().wealth = 0.9f;
    Check(world::TryGenerateCityLots(scarce, world::kWorldSeed), "scarce fixture parcels generate");
    if (scarce.lots.size() > 2) scarce.lots.resize(2);
    Check(world::TryGenerateCityPublicSpaces(scarce, world::kWorldSeed)
        && std::all_of(scarce.lots.begin(), scarce.lots.end(), [](const world::CityLot& lot) { return lot.publicSpace == 0; })
        && world::AuditCityPublicSpaces(scarce).empty(),
        "parks do not consume scarce functional-building parcels");
}

bool HasObservation(const world::CityDiagnostics& report, world::CityDiagnosticKind kind)
{
    return std::any_of(report.observations.begin(), report.observations.end(),
        [kind](const world::CityDiagnostic& observation) { return observation.kind == kind; });
}

void TestCityComparison()
{
    world::CityLayout layout;
    layout.anchor.id = 23; layout.cellMeters = 100;
    layout.cells.resize(2); layout.districts.resize(3); layout.blocks.resize(4);
    layout.districts[0].id = 101; layout.districts[0].type = world::DistrictType::Corporate;
    layout.districts[1].id = 102; layout.districts[1].type = world::DistrictType::Industrial;
    layout.districts[2].id = 103; layout.districts[2].type = world::DistrictType::ResidentialLow;
    layout.cells[0].district = 101; layout.cells[1].district = 102;
    world::UrbanCenter downtown, corporateCenter;
    downtown.type = world::UrbanCenterType::Downtown;
    corporateCenter.type = world::UrbanCenterType::CorporateCenter;
    layout.centers = { corporateCenter, downtown };
    const world::BuildingUse uses[] = { world::BuildingUse::Apartment, world::BuildingUse::Tenement,
        world::BuildingUse::OfficeTower, world::BuildingUse::Retail, world::BuildingUse::Clinic,
        world::BuildingUse::ContractOffice, world::BuildingUse::Factory, world::BuildingUse::Warehouse,
        world::BuildingUse::Workshop, world::BuildingUse::Government, world::BuildingUse::Club };
    for (int i = 0; i < 11; ++i)
    {
        world::CityBuilding building;
        building.use = uses[i]; building.floors = i + 1;
        layout.buildings.push_back(building);
    }
    world::CityDiagnostics diagnostics;
    diagnostics.reachableBuildings = 10;
    diagnostics.observations.push_back({ world::CityDiagnosticKind::MissingClinic, 0, "test" });
    const auto summary = world::SummarizeCity(layout, diagnostics, 2);
    Check(summary.unclassifiedBlocks == 4, "comparison does not label missing block boundaries as rectangles");
    auto bentBlock = ParcelFixture(true, world::UrbanRoadClass::Local);
    bentBlock.blocks.front().areaSquareMeters = 256.0 * 256.0 - 128.0 * 128.0;
    auto longBlock = ParcelFixture(false, world::UrbanRoadClass::Local, 512);
    longBlock.blocks.front().areaSquareMeters = 512.0 * 256.0;
    const auto bentSummary = world::SummarizeCity(bentBlock, {});
    const auto longSummary = world::SummarizeCity(longBlock, {});
    Check(bentSummary.concaveBlocks == 1 && bentSummary.rectangularBlocks == 0
        && longSummary.rectangularBlocks == 1 && longSummary.elongatedBlocks == 1,
        "comparison distinguishes known concave and elongated block geometry");
    Check(summary.districtCells[static_cast<std::size_t>(world::DistrictType::Corporate)] == 1
        && summary.districtCells[static_cast<std::size_t>(world::DistrictType::Industrial)] == 1
        && summary.unknownDistrictCells == 0
        && summary.centersByRole[static_cast<std::size_t>(world::UrbanCenterType::Downtown)] == 1
        && summary.centersByRole[static_cast<std::size_t>(world::UrbanCenterType::CorporateCenter)] == 1,
        "comparison counts actual district cells and center roles rather than planned quotas");
    auto unknown = layout; unknown.cells[0].district = 999;
    unknown.districts[1].type = static_cast<world::DistrictType>(255);
    Check(world::SummarizeCity(unknown, diagnostics).unknownDistrictCells == 2,
        "unknown district references and invalid types are counted safely");
    Check(summary.city == 23 && summary.cells == 2 && summary.squareKilometers == 0.02
        && summary.districts == 3 && summary.blocks == 4, "comparison measures cell area and object counts");
    Check(summary.buildings == 11 && summary.totalFloors == 66 && summary.maximumFloors == 11
        && summary.residential == 2 && summary.office == 1 && summary.industrial == 3 && summary.other == 5,
        "comparison classifies every building use exactly once and counts floors");
    Check(summary.reachableBuildings == 10 && summary.observations == 1 && summary.structuralIssues == 2,
        "comparison separates road access, planning observations and structural errors");
    world::CityLayout empty;
    empty.anchor.id = 7;
    const auto emptySummary = world::SummarizeCity(empty, {});
    const auto text = world::FormatCityComparison({ summary, emptySummary });
    Check(text == world::FormatCityComparison({ emptySummary, summary })
        && text.find("\n7 |") < text.find("\n23 |"), "comparison rows use stable city ID order");
    Check(text.find("6.00/11") != std::string::npos && text.find("90.91") != std::string::npos,
        "comparison formats mean floors and access percentage");
    Check(text.find("1/0/1/0/0/0") != std::string::npos && text.find("50.00/50.00") != std::string::npos,
        "comparison formats actual center roles and half-city district area shares");
    const auto emptyText = world::FormatCityComparison({ emptySummary });
    Check(emptySummary.totalFloors == 0 && emptySummary.maximumFloors == 0
        && emptyText.find("0.00/0") != std::string::npos
        && emptyText.find("nan") == std::string::npos && emptyText.find("inf") == std::string::npos,
        "empty comparison avoids division by zero");
    std::reverse(layout.buildings.begin(), layout.buildings.end());
    std::reverse(layout.districts.begin(), layout.districts.end());
    std::reverse(layout.cells.begin(), layout.cells.end());
    std::reverse(layout.centers.begin(), layout.centers.end());
    Check(world::FormatCityComparison({ world::SummarizeCity(layout, diagnostics, 2) })
        == world::FormatCityComparison({ summary }), "comparison is independent of building input order");
}

void TestDiagnostics()
{
    auto layout = StreetFixture(world::DistrictType::Downtown);
    layout.anchor.type = world::SettlementType::City;
    Check(world::TryGenerateCityStreets(layout, world::kWorldSeed)
        && world::TryGenerateCityLots(layout, world::kWorldSeed)
        && world::TryGenerateCityPublicSpaces(layout, world::kWorldSeed)
        && world::TryGenerateCityBuildings(layout, world::kWorldSeed), "diagnostic fixture generates");
    const auto hash = Fingerprint(layout);
    const auto report = world::AnalyzeCity(layout);
    Check(world::AuditCityAccess(layout).empty() && report.reachableRoadNodes == report.roadNodes
        && report.reachableBuildings == layout.buildings.size()
        && report.reachablePublicSpaces == layout.publicSpaces.size(), "all actual access points reach the city root");
    Check(report.districts.size() == 1 && report.districts.front().cells == layout.cells.size()
        && report.districts.front().buildings == layout.buildings.size(), "district statistics match generated objects");
    const auto text = world::FormatCityDiagnostics(layout, report);
    Check(!text.empty() && Fingerprint(layout) == hash, "diagnosis and formatting do not mutate generation");
    std::vector<std::string> manyIssues(105, "SYNTHETIC_STRUCTURAL_ISSUE");
    const auto capped = world::FormatCityDiagnostics(layout, report, manyIssues);
    std::size_t displayed = 0, cursor = 0;
    while ((cursor = capped.find("SYNTHETIC_STRUCTURAL_ISSUE", cursor)) != std::string::npos)
    { ++displayed; ++cursor; }
    Check(displayed == 100, "report bounds structural error output while retaining the total");
    auto unknown = layout; unknown.cells.front().district = 0;
    Check(HasObservation(world::AnalyzeCity(unknown), world::CityDiagnosticKind::UnknownDistrict),
        "unknown district references remain visible in diagnostics");
    auto fallback = layout;
    fallback.districts.front().type = world::DistrictType::ResidentialHigh;
    world::UrbanDistrict corporate;
    corporate.id = 123456; corporate.type = world::DistrictType::Corporate;
    fallback.districts.push_back(corporate);
    fallback.cells.front().district = corporate.id;
    if (!fallback.buildings.empty()) fallback.buildings.front().headquarters = true;
    Check(HasObservation(world::AnalyzeCity(fallback), world::CityDiagnosticKind::HeadquartersFallback),
        "headquarters outside an existing corporate district remains an explicit observation");
    auto permuted = layout;
    std::reverse(permuted.cells.begin(), permuted.cells.end());
    std::reverse(permuted.blocks.begin(), permuted.blocks.end());
    std::reverse(permuted.lots.begin(), permuted.lots.end());
    std::reverse(permuted.buildings.begin(), permuted.buildings.end());
    std::reverse(permuted.roads.begin(), permuted.roads.end());
    std::reverse(permuted.roadNodes.begin(), permuted.roadNodes.end());
    Check(world::FormatCityDiagnostics(permuted, world::AnalyzeCity(permuted)) == text,
        "diagnostic ordering is independent of input collection order");
    auto narrow = StreetFixture(world::DistrictType::ResidentialHigh);
    narrow.cells.erase(std::remove_if(narrow.cells.begin(), narrow.cells.end(),
        [](const world::UrbanCell& c) { return c.coordinate.z != 0; }), narrow.cells.end());
    Check(world::TryGenerateCityStreets(narrow, world::kWorldSeed), "narrow diagnostic land generates");
    const auto narrowReport = world::AnalyzeCity(narrow);
    Check(HasObservation(narrowReport, world::CityDiagnosticKind::NoBlocks)
        && narrowReport.districts.front().completeLandPatches == 0, "missing land patches explain a missing block stage");
    auto consumed = ParcelFixture(false, world::UrbanRoadClass::Arterial, 16);
    Check(world::TryGenerateCityLots(consumed, world::kWorldSeed), "setback diagnostic fixture generates");
    Check(HasObservation(world::AnalyzeCity(consumed), world::CityDiagnosticKind::NoBuildableLand),
        "setback exhaustion is distinct from missing road blocks");
    auto empty = layout; empty.lots.clear(); empty.buildings.clear();
    Check(HasObservation(world::AnalyzeCity(empty), world::CityDiagnosticKind::NoFrontageLots),
        "missing frontage parcels are a separate generation stage");
    auto reserved = layout; reserved.buildings.clear();
    for (auto& lot : reserved.lots) lot.publicSpace = 1;
    Check(HasObservation(world::AnalyzeCity(reserved), world::CityDiagnosticKind::NoBuildingLots),
        "public reservations are distinguished from absent parcels");
    for (const auto& lot : layout.lots)
    {
        if (lot.publicSpace != 0) continue;
        auto offRoad = layout;
        auto found = std::find_if(offRoad.lots.begin(), offRoad.lots.end(),
            [&](const world::CityLot& candidate) { return candidate.id == lot.id; });
        const auto road = std::find_if(layout.roads.begin(), layout.roads.end(),
            [&](const world::UrbanRoadEdge& candidate) { return candidate.id == lot.frontageRoad; });
        if (road == layout.roads.end()) continue;
        const auto a = std::find_if(layout.roadNodes.begin(), layout.roadNodes.end(),
            [&](const world::UrbanRoadNode& n) { return n.id == road->a; });
        const auto b = std::find_if(layout.roadNodes.begin(), layout.roadNodes.end(),
            [&](const world::UrbanRoadNode& n) { return n.id == road->b; });
        if (a == layout.roadNodes.end() || b == layout.roadNodes.end()) continue;
        if (a->position.x == b->position.x) ++found->roadAccess.x; else ++found->roadAccess.z;
        Check(!world::AuditCityAccess(offRoad).empty()
            && world::AnalyzeCity(offRoad).reachableBuildings < report.reachableBuildings,
            "connected road graph does not excuse an off-road access point");
        break;
    }
    auto disconnected = layout; disconnected.roads.clear();
    Check(!world::AuditCityAccess(disconnected).empty()
        && HasObservation(world::AnalyzeCity(disconnected), world::CityDiagnosticKind::UnreachableBuildings),
        "disconnected access appears in structural checks and observations");
    world::CityLayout far;
    far.anchor.position = { (std::numeric_limits<std::int64_t>::max)() - 512,
        (std::numeric_limits<std::int64_t>::min)() + 512 };
    world::WorldPosition end, access;
    Check(world::TryMove(far.anchor.position, 256, 0, end)
        && world::TryMove(far.anchor.position, 128, 0, access), "far access fixture fits");
    far.roadNodes = { { 1, far.anchor.position }, { 2, end } };
    far.roads.push_back({ 3, 1, 2 });
    world::CityLot lot; lot.id = 4; lot.frontageRoad = 3; lot.roadAccess = access;
    far.lots.push_back(lot);
    world::CityBuilding building; building.id = 5; building.lot = 4; far.buildings.push_back(building);
    Check(world::AuditCityAccess(far).empty(), "road access retains local precision near int64 limits");
    ++far.lots.front().roadAccess.z;
    Check(!world::AuditCityAccess(far).empty(), "far off-road access is rejected");
}

void TestDistrictCores()
{
    auto layout = StreetFixture(world::DistrictType::Corporate);
    world::CityDistrictCorePlanner planner(layout.cells);
    Check(planner.ReserveSeed(11, { 0, 0 }) && planner.ReserveSeed(12, { 2, 0 }),
        "all center seeds can be protected before expanding cores");
    world::CityDistrictCore first, second;
    Check(planner.TryReserve(11, { 0, 0 }, 3, first) && first.span == 3,
        "ample corporate land receives a three-cell-wide core");
    Check(planner.Ownership().at({ 2, 0 }) == 12
        && planner.TryReserve(12, { 2, 0 }, 2, second) && second.span == 2,
        "core reservation preserves another center and its usable patch");
    Check(planner.Ownership().size() == 13, "reserved cores are disjoint squares");
    world::GridCoordinate minimum;
    Check(!planner.ReserveSeed(13, { 0, 0 }) && !planner.Find({ 0, 0 }, 2, 0, minimum),
        "new owners and unowned searches cannot consume reserved land");
    std::reverse(layout.cells.begin(), layout.cells.end());
    world::CityDistrictCorePlanner reordered(layout.cells);
    world::CityDistrictCore repeated;
    Check(reordered.ReserveSeed(11, { 0, 0 }) && reordered.ReserveSeed(12, { 2, 0 })
        && reordered.TryReserve(11, { 0, 0 }, 3, repeated)
        && repeated.span == first.span && repeated.minimum.x == first.minimum.x
        && repeated.minimum.z == first.minimum.z
        && reordered.TryReserve(12, { 2, 0 }, 2, repeated)
        && reordered.Ownership() == planner.Ownership(), "core selection ignores input cell order");
    auto narrow = layout;
    narrow.cells.erase(std::remove_if(narrow.cells.begin(), narrow.cells.end(),
        [](const world::UrbanCell& c) { return c.coordinate.z != 0; }), narrow.cells.end());
    world::CityDistrictCorePlanner thin(narrow.cells);
    Check(thin.TryReserve(1, { 0, 0 }, 3, repeated) && repeated.span == 1
        && thin.Ownership().size() == 1, "narrow terrain does not fabricate a broad core");
    auto square = layout;
    square.cells.erase(std::remove_if(square.cells.begin(), square.cells.end(),
        [](const world::UrbanCell& c) { return c.coordinate.x < 0 || c.coordinate.x > 1
            || c.coordinate.z < 0 || c.coordinate.z > 1; }), square.cells.end());
    world::CityDistrictCorePlanner small(square.cells);
    Check(small.TryReserve(1, { 0, 0 }, 3, repeated) && repeated.span == 2
        && small.Ownership().size() == 4, "core width falls back to the available two-by-two patch");
    world::CityDistrictCorePlanner crowded(square.cells);
    Check(crowded.ReserveSeed(2, { 1, 1 }) && crowded.TryReserve(1, { 0, 0 }, 3, repeated)
        && repeated.span == 1 && crowded.Ownership().at({ 1, 1 }) == 2,
        "fallback never steals a neighboring center seed");
    const auto before = crowded.Ownership();
    Check(!crowded.TryReserve(0, { 0, 0 }, 2, repeated)
        && !crowded.TryReserve(3, { 0, 0 }, 4, repeated)
        && !crowded.Find({ (std::numeric_limits<std::int64_t>::max)(), 0 }, 3, 0, minimum)
        && crowded.Ownership() == before, "invalid owners, widths and extreme seeds are safe");
}
}

int main()
{
    TestCityDesignRules();
    TestInspection();
    TestViewModes();
    TestLayout();
    TestSettlementScales();
    TestStreetFaces();
    TestBlockVariation();
    TestCoarseDistrictFallback();
    TestParcels();
    TestBuildings();
    TestPublicSpaces();
    TestCityComparison();
    TestDiagnostics();
    TestDistrictCores();
    TestTerracedFootprint();
    TestRepresentative();
    if (failures == 0) std::cout << "City layout tests passed.\n";
    return failures == 0 ? 0 : 1;
}
