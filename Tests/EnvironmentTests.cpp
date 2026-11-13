#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <vector>
#include <stdexcept>
#include "../SimpleGame/World/Environment.h"
#include "../SimpleGame/World/EnvironmentInspection.h"
#include "../SimpleGame/World/CitySiteSurvey.h"

namespace
{
int failures = 0;
void Check(bool condition, const char* message)
{ if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
bool Unit(float value) { return std::isfinite(value) && value >= 0 && value <= 1; }
void TestInspection()
{
    world::GroundProfile profile;
    Check(world::AssessSite(profile).Suitable(), "dry flat footprint is a candidate");
    profile.maximumSlope = 0.2f;
    Check(world::AssessSite(profile).slopeLimited && !world::AssessSite(profile).Suitable(), "slope constraint is reported");
    profile = {}; profile.maximumHeight = 4;
    Check(world::AssessSite(profile).reliefLimited, "footprint height difference is checked independently of point slope");
    profile = {}; profile.waterFraction = 1;
    Check(world::AssessSite(profile).waterLimited && world::AssessSite(profile).valid, "fully wet footprint is valid data but unsuitable");
    profile.maximumHeight = std::numeric_limits<float>::quiet_NaN();
    Check(!world::AssessSite(profile).valid, "invalid terrain is not a building candidate");
    world::EnvironmentSample sample;
    sample.slope = 0.12f;
    const float dry = world::PointSuitability(sample);
    sample.waterCoverage = 0.5f;
    Check(world::PointSuitability(sample) < dry, "point hint responds continuously to water");
    sample.waterCoverage = 1;
    Check(world::PointSuitability(sample) == 0, "submerged point is excluded");
    const auto cancel = std::make_shared<std::atomic_bool>(true);
    const auto canceled = world::SurveyEnvironment(42, {}, false, cancel);
    Check(canceled.canceled && canceled.samples == 0 && canceled.stops.empty(), "canceled survey does not publish invented stops");
    const auto running = std::make_shared<std::atomic_bool>(false);
    const auto footprint = world::SurveyEnvironment(42, {}, true, running);
    Check(footprint.profileOnly && footprint.profileValid && footprint.samples == 0 && footprint.stops.empty(),
        "footprint-only inspection does not launch a regional survey");
}
bool Same(const world::EnvironmentSample& a, const world::EnvironmentSample& b)
{
    return a.height == b.height && a.waterHeight == b.waterHeight && a.slope == b.slope
        && a.temperature == b.temperature && a.rainfall == b.rainfall && a.moisture == b.moisture
        && a.rock == b.rock && a.soil == b.soil && a.grass == b.grass && a.shrubs == b.shrubs
        && a.waterCoverage == b.waterCoverage && a.riverInfluence == b.riverInfluence;
}
void TestDeterminismAndEnvironment()
{
    for (const auto seed : { world::kWorldSeed, std::uint64_t{42}, std::uint64_t{987654321} })
    {
        const world::EnvironmentGenerator first(seed), second(seed);
        std::vector<world::WorldPosition> positions;
        std::vector<world::EnvironmentSample> samples;
        for (int z = -4; z <= 4; ++z) for (int x = -4; x <= 4; ++x)
        {
            const world::WorldPosition point{ x * 513LL - 1, z * 509LL + 1 };
            const auto sample = first.Sample(point);
            positions.push_back(point); samples.push_back(sample);
            Check(std::isfinite(sample.height) && std::isfinite(sample.waterHeight)
                && std::isfinite(sample.slope) && sample.slope >= 0, "height and slope stay finite");
            Check(Unit(sample.temperature) && Unit(sample.rainfall) && Unit(sample.moisture)
                && Unit(sample.rock) && Unit(sample.soil) && Unit(sample.grass)
                && Unit(sample.shrubs) && Unit(sample.waterCoverage) && Unit(sample.riverInfluence),
                "environment weights stay bounded");
            Check(std::fabs(sample.rock + sample.soil + sample.grass - 1) < 0.00001f,
                "surface materials form a normalized blend");
            Check(sample.waterCoverage < 0.01f || sample.waterHeight > sample.height,
                "visible water lies above the local bed");
            Check(sample.shrubs <= (1 - sample.waterCoverage) + 0.00001f,
                "vegetation respects local water coverage");
            Check(sample.height == first.HeightAt(point), "render and gameplay query the same surface");
        }
        for (std::size_t i = positions.size(); i-- > 0;)
            Check(Same(samples[i], second.Sample(positions[i])), "generation order does not change seams or environment");
        first.ClearCache();
        Check(Same(samples.front(), first.Sample(positions.front())), "cache eviction does not change generated data");
        for (int z = -8; z <= 8; ++z) for (int x = -8; x <= 8; ++x)
        {
            world::DrainageNode node;
            Check(first.TryDrainageNode({ x, z }, node), "drainage node is globally addressable");
            if (node.drains)
            {
                world::DrainageNode next;
                Check(first.TryDrainageNode(node.downstream, next) && next.height < node.height,
                    "every drainage edge descends; cycles and uphill rivers are excluded");
                Check(first.Runoff(node.downstream, 4) >= first.Runoff(node.cell, 3),
                    "downstream accumulation includes the upstream bounded contribution");
            }
        }
    }
}
void TestControlsAndProfiles()
{
    world::EnvironmentParameters parameters;
    parameters.continentalRelief = parameters.hillRelief = parameters.detailRelief = 0;
    const world::EnvironmentGenerator flat(world::kWorldSeed, parameters);
    const auto sample = flat.Sample({ -1, 512 });
    Check(sample.height == parameters.baseHeight && sample.slope == 0 && sample.rock == 0,
        "flat control remains flat instead of inventing height-dependent environments");
    parameters.baseHeight = -2;
    const world::EnvironmentGenerator ocean(world::kWorldSeed, parameters);
    Check(ocean.Sample({ -1, 512 }).waterCoverage == 1 && ocean.Sample({ -1, 512 }).shrubs == 0,
        "submerged control has water and excludes shrubs");
    world::GroundProfile profile;
    Check(flat.TryProfile({ -1, -1 }, 32, 48, profile) && profile.minimumHeight == profile.maximumHeight
        && profile.maximumSlope == 0 && profile.waterFraction == 0, "building footprint query shares the same source");
    const auto before = profile;
    Check(!flat.TryProfile({}, -1, 32, profile) && profile.minimumHeight == before.minimumHeight,
        "invalid footprint preserves prior output");
    Check(!flat.TryProfile({ (std::numeric_limits<std::int64_t>::max)(), 0 }, 8, 8, profile),
        "overflowing footprint fails explicitly");
    const world::EnvironmentGenerator a(42), b(43);
    Check(a.BaseHeightAt({ 1023, -1025 }) != b.BaseHeightAt({ 1023, -1025 }), "seed changes the terrain");
    bool rejected = false;
    try { parameters.waterDepth = parameters.channelDepth; world::EnvironmentGenerator invalid(42, parameters); }
    catch (const std::invalid_argument&) { rejected = true; }
    Check(rejected, "invalid channel geometry is rejected");
}
void TestDirectionAndBoundaries()
{
    const world::EnvironmentGenerator distant;
    for (const auto position : { world::WorldPosition{ 9000000000000LL, -9000000000000LL },
        world::WorldPosition{ (std::numeric_limits<std::int64_t>::min)(), 0 },
        world::WorldPosition{ (std::numeric_limits<std::int64_t>::max)(), -1 } })
        Check(std::isfinite(distant.HeightAt(position)), "large and extreme coordinates do not overflow terrain queries");
    double xEnergy = 0, zEnergy = 0;
    for (const std::uint64_t seed : { 42ULL, 987654321ULL, 92341ULL })
    {
        const world::EnvironmentGenerator generator(seed);
        for (int z = -32; z <= 32; ++z) for (int x = -32; x <= 32; ++x)
        {
            const world::WorldPosition point{ x * 2048LL + 233, z * 2048LL + 547 };
            const double dx = generator.BaseHeightAt({ point.x + 16, point.z }) - generator.BaseHeightAt({ point.x - 16, point.z });
            const double dz = generator.BaseHeightAt({ point.x, point.z + 16 }) - generator.BaseHeightAt({ point.x, point.z - 16 });
            xEnergy += dx * dx; zEnergy += dz * dz;
        }
        for (const std::int64_t boundary : { -32768, -512, 0, 512, 32768 })
        {
            const float left = generator.BaseHeightAt({ boundary - 1, 233 });
            const float center = generator.BaseHeightAt({ boundary, 233 });
            const float right = generator.BaseHeightAt({ boundary + 1, 233 });
            Check(std::fabs(right - left) < 3 && std::fabs(center - (left + right) * 0.5f) < 0.5f,
                "base terrain does not jump at global noise and chunk boundaries");
        }
    }
    const double ratio = xEnergy / zEnergy;
    std::cout << "Base terrain directional energy X/Z: " << ratio << '\n';
    Check(ratio > 0.4 && ratio < 2.5, "broad multi-seed sample has no former fixed eight-to-one stretch");
}
}
void TestCitySites()
{
    using namespace world;
    const std::atomic_bool active{false}, canceled{true};
    const auto river = [](WorldPosition position, EnvironmentSample& sample)
    {
        const bool wet = position.x >= -32 && position.x < 32;
        sample.height = wet ? -2.0f : 3.0f;
        sample.waterHeight = 0;
        sample.waterCoverage = wet ? 1.0f : 0.0f;
        return true;
    };
    const auto survey = SurveyCitySites({}, river, active);
    Check(survey.status == CitySurveyStatus::Ready && survey.sites.size() == 2
        && survey.connections.size() == 1, "a river splits contiguous city sites");
    if (survey.sites.size() == 2 && survey.connections.size() == 1)
    {
        const auto& bridge = survey.connections.front();
        Check(bridge.kind == CityConnectionKind::Bridge && bridge.bridgeSpan > 64
            && bridge.bridgeSpan <= 192 && bridge.deckStartHeight >= 3 && bridge.deckEndHeight >= 3,
            "bridge has dry approaches, a bounded span and clearance");
        const auto isEntrance = [](const CitySite& site, WorldPosition point)
        {
            return std::any_of(site.entrances.begin(), site.entrances.end(),
                [&](WorldPosition gate) { return gate.x == point.x && gate.z == point.z; });
        };
        Check(bridge.bridgeRouteCost && !bridge.groundRouteCost && bridge.waypoints.size() >= 4
            && isEntrance(survey.sites[0], bridge.from) && isEntrance(survey.sites[1], bridge.to),
            "chosen bridge route connects two boundary entrances and keeps its waypoints");
        bool ordered = bridge.waypoints.size() == bridge.segments.size() + 1;
        std::size_t decks = 0;
        for (std::size_t i = 0; ordered && i < bridge.segments.size(); ++i)
        {
            const auto& segment = bridge.segments[i];
            ordered = segment.from.x == bridge.waypoints[i].x && segment.from.z == bridge.waypoints[i].z
                && segment.to.x == bridge.waypoints[i + 1].x && segment.to.z == bridge.waypoints[i + 1].z;
            if (segment.kind == CityConnectionKind::Bridge)
            {
                ++decks;
                ordered &= segment.from.x == bridge.bridgeFrom.x && segment.from.z == bridge.bridgeFrom.z
                    && segment.to.x == bridge.bridgeTo.x && segment.to.z == bridge.bridgeTo.z;
            }
        }
        Check(ordered && decks == 1, "the selected route preserves one deck and ordered approach segments");
        for (const auto& site : survey.sites)
        {
            const auto candidateArea = site.plots.size() * kCityPlotMeters * kCityPlotMeters;
            Check(site.roadReservedArea > 0 && site.lotArea > 0
                && site.roadReservedArea + site.lotArea <= candidateArea,
                "a routed site reserves road space and produces roadside lots");
            std::size_t measuredArea = 0;
            for (std::size_t i = 0; i < site.lots.size(); ++i)
            {
                const auto& lot = site.lots[i];
                const auto width = lot.maximum.x - lot.minimum.x, depth = lot.maximum.z - lot.minimum.z;
                measuredArea += static_cast<std::size_t>(width * depth);
                Check(width >= 16 && width <= 32 && depth >= 16 && depth <= 32
                    && (lot.frontageMeters == width || lot.frontageMeters == depth),
                    "roadside lots fit the frontage and depth limits");
                for (std::size_t j = 0; j < i; ++j)
                {
                    const auto& other = site.lots[j];
                    Check(lot.maximum.x <= other.minimum.x || other.maximum.x <= lot.minimum.x
                        || lot.maximum.z <= other.minimum.z || other.maximum.z <= lot.minimum.z,
                        "assigned lots never overlap");
                }
            }
            Check(measuredArea == site.lotArea, "reported lot area equals the sum of actual bounds");
        }
        const auto key = [](WorldPosition point) { return std::make_pair(point.x, point.z); };
        std::set<std::pair<std::int64_t, std::int64_t>> external{key(bridge.from), key(bridge.to)};
        for (const auto& segment : bridge.segments)
            if (!segment.bridgeApproach && segment.kind != CityConnectionKind::Bridge)
            {
                external.insert(key(segment.from));
                external.insert(key(segment.to));
            }
        for (const auto& site : survey.sites)
        {
            auto junctions = external;
            Check(!site.internalRoads.empty(), "linked sites grow internal roads");
            for (const auto& road : site.internalRoads)
            {
                Check(junctions.count(key(road.from)) == 1 && !road.segments.empty(),
                    "internal branches attach to an external road or an existing junction");
                for (const auto& segment : road.segments) junctions.insert(key(segment.to));
            }
        }
    }
    const auto cliff = [](WorldPosition position, EnvironmentSample& sample)
    {
        sample.height = position.x < 0 ? 0.0f : 40.0f;
        return true;
    };
    const auto separated = SurveyCitySites({-1, -1}, cliff, active);
    Check(separated.sites.size() == 2 && separated.connections.size() == 1
        && separated.connections.front().kind == CityConnectionKind::Blocked,
        "high terrain step divides sites and blocks crossing throughout the survey");
    const auto ford = [&](WorldPosition position, EnvironmentSample& sample)
    {
        river(position, sample);
        if (position.x >= -32 && position.x < 32 && position.z >= 128 && position.z < 224)
        {
            sample.height = 3;
            sample.waterCoverage = 0;
            sample.slope = 0.20f;
        }
        return true;
    };
    const auto detour = SurveyCitySites({}, ford, active);
    Check(detour.sites.size() == 2 && detour.connections.size() == 1, "dry corridor preserves distinct buildable sites");
    if (detour.connections.size() == 1)
    {
        const auto& route = detour.connections.front();
        Check(route.kind == CityConnectionKind::Road && route.groundRouteCost && route.bridgeRouteCost
            && *route.groundRouteCost < *route.bridgeRouteCost
            && std::any_of(route.waypoints.begin(), route.waypoints.end(), [](WorldPosition point)
                { return point.x >= -32 && point.x < 32 && point.z >= 128 && point.z < 224; }),
            "a ground route through a dry corridor beats an available bridge");
    }
    const auto grade = [](float slope)
    {
        return [slope](WorldPosition position, EnvironmentSample& sample)
        {
            sample.height = slope * static_cast<float>(position.x);
            return true;
        };
    };
    Check(AssessCityConnection({-128, 0}, {128, 0}, grade(0.02f)).kind == CityConnectionKind::Road
        && AssessCityConnection({-128, 0}, {128, 0}, grade(0.07f)).kind == CityConnectionKind::Ramp,
        "dry road and ramp use the sampled grade");
    const auto wetShoulder = [](WorldPosition position, EnvironmentSample& sample)
    {
        sample.waterCoverage = position.z >= 4 ? 1.0f : 0.0f;
        return true;
    };
    Check(AssessCityConnection({-128, 0}, {128, 0}, wetShoulder).kind == CityConnectionKind::Blocked,
        "a dry centerline cannot hide water along the road edge");
    const auto sideSlope = [](WorldPosition position, EnvironmentSample& sample)
    {
        sample.height = static_cast<float>(position.z) * 0.25f;
        return true;
    };
    Check(AssessCityConnection({-128, 0}, {128, 0}, sideSlope).kind == CityConnectionKind::Blocked,
        "excessive cross slope blocks a flat centerline");
    const auto highWaterAtEdge = [](WorldPosition position, EnvironmentSample& sample)
    {
        const bool wet = std::abs(position.x) < 24;
        sample.height = wet ? -2.0f : 3.0f;
        sample.waterCoverage = wet ? 1.0f : 0.0f;
        sample.waterHeight = position.z >= 4 ? 1.0f : 0.0f;
        return true;
    };
    const auto fullDeck = AssessCityConnection({-128, 0}, {128, 0}, highWaterAtEdge);
    Check(fullDeck.kind == CityConnectionKind::Bridge && fullDeck.deckStartHeight >= 4
        && fullDeck.deckEndHeight >= 4, "bridge clearance uses the water level at the deck edge");
    const auto bendTerrain = [](WorldPosition point, EnvironmentSample& sample)
    {
        const bool site = std::abs(point.x) >= 256 && std::abs(point.x) < 480 && std::abs(point.z) < 96;
        const bool wet = std::abs(point.x) < 192 && std::abs(point.z) < 224;
        sample.slope = site ? 0.0f : 0.20f;
        sample.waterCoverage = wet ? 1.0f : 0.0f;
        return true;
    };
    const auto bend = SurveyCitySites({}, bendTerrain, active);
    Check(bend.connections.size() == 1 && bend.connections.front().kind == CityConnectionKind::Road
        && std::any_of(bend.connections.front().segments.begin(), bend.connections.front().segments.end(),
            [](const CityRouteSegment& segment)
            {
                return std::hypot(segment.to.x - segment.from.x, segment.to.z - segment.from.z) < 8;
            }), "a wide obstacle is bypassed with sampled curves");
    const auto shallowRiver = [&](WorldPosition position, EnvironmentSample& sample)
    {
        river(position, sample);
        if (sample.waterCoverage == 0) sample.height = 1;
        return true;
    };
    const auto raised = AssessCityConnection({-128, 0}, {128, 0}, shallowRiver);
    Check(raised.kind == CityConnectionKind::Bridge && raised.deckStartHeight >= 3,
        "a feasible approach can lift the deck above a low bank");
    const auto ravine = [](WorldPosition position, EnvironmentSample& sample)
    {
        sample.height = std::abs(position.x) <= 24 ? -12.0f : 0.0f;
        return true;
    };
    Check(AssessCityConnection({-128, 0}, {128, 0}, ravine).kind == CityConnectionKind::Bridge,
        "a dry ravine can also require a bridge");
    const auto narrow = [](WorldPosition position, EnvironmentSample& sample)
    {
        sample.waterCoverage = position.z >= 0 && position.z < 32 ? 0.0f : 1.0f;
        return true;
    };
    const auto flat = [](WorldPosition, EnvironmentSample&) { return true; };
    const auto isolated = SurveyCitySites({}, flat, active);
    Check(isolated.sites.size() == 1 && isolated.connections.empty(), "a flat survey forms one standalone site");
    if (isolated.sites.size() == 1)
    {
        const auto& site = isolated.sites.front();
        Check(!site.internalRoads.empty() && site.roadReservedArea > 0 && !site.lots.empty(),
            "a standalone site can serve lots with an internal network");
        const auto key = [](WorldPosition point) { return std::make_pair(point.x, point.z); };
        std::set<std::pair<std::int64_t, std::int64_t>> junctions{key(site.center)};
        for (const auto& road : site.internalRoads)
        {
            Check(junctions.count(key(road.from)) == 1 && !road.segments.empty(),
                "every internal branch starts at the site center or an existing junction");
            for (const auto& segment : road.segments)
            {
                Check(junctions.count(key(segment.from)) == 1
                    && AssessCityConnection(segment.from, segment.to, flat).kind == segment.kind,
                    "internal segments connect to the network and pass corridor validation");
                junctions.insert(key(segment.to));
            }
        }
        Check(std::any_of(site.lots.begin(), site.lots.end(), [&](const CityBuildingLot& lot)
        {
            return std::hypot(lot.minimum.x - site.center.x, lot.minimum.z - site.center.z) > 96;
        }), "internal branches create roadside lots well beyond the starting junction");
    }
    Check(SurveyCitySites({}, narrow, active).sites.empty(), "a one-plot-wide strip is not a city site");
    const auto missing = [](WorldPosition, EnvironmentSample&) { return false; };
    Check(SurveyCitySites({}, missing, active).status == CitySurveyStatus::TerrainUnavailable
        && SurveyCitySites({}, river, canceled).status == CitySurveyStatus::Canceled,
        "missing terrain and cancellation do not publish partial sites");
}

int main()
{
    TestInspection(); TestDeterminismAndEnvironment(); TestControlsAndProfiles(); TestDirectionAndBoundaries(); TestCitySites();
    if (failures == 0) std::cout << "Environment tests passed.\n";
    return failures != 0;
}
