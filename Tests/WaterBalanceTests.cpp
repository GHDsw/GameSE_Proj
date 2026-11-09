#include "../SimpleGame/World/WaterBalance.h"
#include "../SimpleGame/World/ContinentHydrology.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

namespace
{
int failures = 0;
void Check(bool value, const char* message)
{ if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
bool Near(double a, double b) { return std::abs(a - b) < 1e-6 * (std::max)(1.0, std::abs(b)); }
world::HydrologyDomain Domain(std::size_t width, std::size_t height, double ground = 0)
{
    world::HydrologyDomain domain; domain.width = width; domain.height = height; domain.cellMeters = 2;
    domain.elevations.assign(width * height, ground);
    domain.boundary.assign(width * height, world::HydrologyBoundary::Interior);
    for (std::size_t i = 0; i < domain.elevations.size(); ++i)
        if (i % width == 0 || i % width + 1 == width || i / width == 0 || i / width + 1 == height)
            domain.boundary[i] = world::HydrologyBoundary::Divide;
    domain.boundary[0] = world::HydrologyBoundary::Outlet; return domain;
}
world::WaterBalanceInput Input(const world::HydrologyResult& terrain)
{ world::WaterBalanceInput input; input.cells.resize(terrain.cells.size()); return input; }
void CheckLedger(const world::HydrologyResult& terrain, const world::WaterBalanceResult& result)
{
    Check(result.status == world::HydrologyStatus::Ready, "water balance ready");
    if (result.status != world::HydrologyStatus::Ready) { std::cerr << result.message << '\n'; return; }
    const auto& b = result.ledger;
    const double accounted = b.evapotranspiration + b.soilRetention + b.channelLoss + b.lakeEvaporation
        + b.lakeSeepage + b.lakeStorage + b.terminalRetention + b.discharge;
    Check(Near(b.rainfall + b.externalInput, accounted), "rain and external supply conserved across all terms");
    double actualStored = 0;
    for (std::size_t i = 0; i < result.cells.size(); ++i)
    {
        const auto& cell = result.cells[i];
        Check(std::isfinite(cell.waterHeight) && cell.waterDepth >= 0, "water depths finite and nonnegative");
        Check(Near(cell.waterHeight, terrain.cells[i].groundHeight + cell.waterDepth), "surface agrees with depth and ground");
        Check(cell.aridity >= 0 && cell.aridity <= 1 && cell.waterAvailability >= 0 && cell.waterAvailability <= 1,
            "aridity and availability independently bounded");
        actualStored += cell.waterDepth * terrain.cellMeters * terrain.cellMeters;
    }
    Check(Near(actualStored, b.lakeStorage), "reported lake storage equals actual water depths");
}
void TestPartitionAndDesert()
{
    const auto terrain = world::BuildHydrology(Domain(1, 1));
    auto input = Input(terrain); auto& force = input.cells[0];
    force.rainfall = 1; force.evapotranspiration = 0.25; force.rechargeFraction = 0.5; force.groundwaterReturnFraction = 0.25;
    auto water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(Near(water.ledger.rainfall, 4) && Near(water.ledger.evapotranspiration, 1), "depth converts to rainfall and ET volume");
    Check(Near(water.cells[0].localRunoff, 1.5) && Near(water.cells[0].groundwaterReturn, 0.375), "groundwater is a fraction of recharge, not extra rain");
    Check(Near(water.ledger.soilRetention, 1.125) && Near(water.ledger.discharge, 1.875), "soil remainder and exported runoff correct");
    force.rainfall = 0; force.evapotranspiration = 2; force.externalInflow = 100;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(water.cells[0].aridity == 1 && water.cells[0].waterAvailability == 1 && water.ledger.discharge == 100,
        "external river can cross an arid climate without local rain");
    force.externalInflow = 0;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(water.ledger.discharge == 0 && water.ledger.lakeStorage == 0, "dry zero-input landscape creates no water");
    input.years = 0.5; force.rainfall = 1; force.evapotranspiration = 0;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(water.ledger.rainfall == 2, "forcing rates scale with explicit interval");
}
void TestChannelAndClosed()
{
    auto domain = Domain(1, 3); domain.elevations = {0, 1, 2};
    const auto terrain = world::BuildHydrology(domain);
    auto input = Input(terrain); input.cells[2].externalInflow = 100;
    input.cells[2].channelLossFraction = input.cells[1].channelLossFraction = 0.1;
    auto water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(Near(water.ledger.channelLoss, 19) && Near(water.ledger.discharge, 81), "successive channel losses reduce downstream supply");
    domain.boundary[0] = world::HydrologyBoundary::ClosedBasin;
    const auto closed = world::BuildHydrology(domain);
    water = world::SolveWaterBalance(closed, input); CheckLedger(closed, water);
    Check(Near(water.ledger.terminalRetention, 81) && water.ledger.discharge == 0, "closed terminal retains volume without fictional sea export");
}
world::HydrologyResult Nested()
{
    auto domain = Domain(9, 5, 10);
    domain.boundary[0] = world::HydrologyBoundary::Divide;
    domain.boundary[26] = world::HydrologyBoundary::Outlet; domain.elevations[26] = 0;
    const double floors[] = {1, 4, 2, 6, 3, 7, 8};
    for (int x = 1; x <= 7; ++x) domain.elevations[18 + x] = floors[x - 1];
    return world::BuildHydrology(domain);
}
void TestFillAndRecession()
{
    const auto terrain = Nested(); auto input = Input(terrain);
    input.cells[19].externalInflow = 8;
    auto water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(Near(water.cells[19].waterHeight, 3) && water.cells[21].waterDepth == 0, "small supply fills only original source pool");
    input.cells[19].externalInflow = 16;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(Near(water.cells[19].waterHeight, 4) && Near(water.cells[21].waterHeight, 3), "overflow crosses saddle and fills neighboring pool first");
    input.cells[19].externalInflow = 30;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(Near(water.cells[19].waterHeight, 4 + 10.0 / 12) && water.cells[23].waterDepth == 0, "merged pair rises without prematurely filling third pool");
    input.cells[19].externalInflow = 125;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(Near(water.ledger.lakeStorage, 100) && Near(water.ledger.discharge, 25), "outer capacity counted once and only excess exported");
    input.lakeEvaporation = 0.5; input.lakeSeepage = 0.5;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(Near(water.ledger.lakeStorage, 76) && Near(water.ledger.lakeEvaporation, 12) && Near(water.ledger.lakeSeepage, 12),
        "uniform recession shrinks stored water with separate evaporation and seepage");
    input.cells[19].externalInflow = 66; input.lakeEvaporation = 3; input.lakeSeepage = 0;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(Near(water.ledger.lakeStorage, 18) && Near(water.cells[19].waterHeight, 3.5)
        && Near(water.cells[21].waterHeight, 3.5) && Near(water.cells[23].waterHeight, 3.5)
        && water.cells[20].waterDepth == 0 && water.cells[22].waterDepth == 0,
        "surface recession below saddles separates previously merged pools");
    input.cells[19].externalInflow = 125;
    input.lakeEvaporation = 100; input.lakeSeepage = 100;
    water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(water.ledger.lakeStorage == 0 && Near(water.ledger.lakeEvaporation, 100) && water.ledger.lakeSeepage == 0,
        "loss demand cannot remove more water than exists");
}
void TestRandomConservation()
{
    std::mt19937 random(73129);
    for (int iteration = 0; iteration < 100; ++iteration)
    {
        auto domain = Domain(9, 8);
        for (auto& elevation : domain.elevations) elevation = random() % 20;
        const auto terrain = world::BuildHydrology(domain); auto input = Input(terrain);
        input.lakeEvaporation = (random() % 10) * 0.1; input.lakeSeepage = (random() % 10) * 0.05;
        for (auto& force : input.cells)
        {
            force.rainfall = (random() % 20) * 0.2; force.evapotranspiration = (random() % 10) * 0.1;
            force.rechargeFraction = (random() % 11) * 0.1; force.groundwaterReturnFraction = (random() % 11) * 0.1;
            force.channelLossFraction = (random() % 10) * 0.01;
        }
        const auto first = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, first);
        const auto second = world::SolveWaterBalance(terrain, input);
        Check(first.ledger.discharge == second.ledger.discharge && first.ledger.lakeStorage == second.ledger.lakeStorage,
            "same forcing reproducibly conserves water");
    }
}
void TestPlateauAndClimateCoordinates()
{
    auto domain = Domain(9, 5, 10);
    domain.boundary[0] = world::HydrologyBoundary::Divide;
    domain.boundary[26] = world::HydrologyBoundary::Outlet; domain.elevations[26] = 0;
    const double floor[] = {2, 2, 1, 6, 3, 7, 8};
    for (int x = 1; x <= 7; ++x) domain.elevations[18 + x] = floor[x - 1];
    const auto terrain = world::BuildHydrology(domain); auto input = Input(terrain);
    input.cells[19].externalInflow = 2;
    const auto water = world::SolveWaterBalance(terrain, input); CheckLedger(terrain, water);
    Check(water.cells[19].waterDepth == 0 && Near(water.cells[21].waterHeight, 1.5),
        "plateau input follows actual lower exit rather than a row-index artificial sink");
    auto wide = Domain(3, 3); wide.origin = {10, 20};
    auto crop = Domain(1, 1); crop.origin = {11, 21};
    world::WaterBalanceInput a, b, changed;
    Check(world::TryBuildClimateForcing(world::BuildHydrology(wide), 42, a)
        && world::TryBuildClimateForcing(world::BuildHydrology(crop), 42, b), "climate fixtures build");
    Check(a.cells[4].rainfall == b.cells[0].rainfall && a.cells[4].evapotranspiration == b.cells[0].evapotranspiration,
        "same world coordinate shares climate across different analysis rectangles");
    Check(world::TryBuildClimateForcing(world::BuildHydrology(crop), 43, changed) && changed.cells[0].rainfall != b.cells[0].rainfall,
        "climate seed changes forcing");
}
void TestValidationAndContinent()
{
    const auto terrain = Nested(); auto input = Input(terrain);
    input.cells[0].rainfall = std::numeric_limits<double>::quiet_NaN();
    auto result = world::SolveWaterBalance(terrain, input);
    Check(result.status == world::HydrologyStatus::InvalidInput && result.cells.empty(), "invalid forcing exposes no partial result");
    input = Input(terrain); input.cells[0].rechargeFraction = 1.01;
    Check(world::SolveWaterBalance(terrain, input).status == world::HydrologyStatus::InvalidInput, "water partition fractions bounded");
    input = Input(terrain); input.years = 0;
    Check(world::SolveWaterBalance(terrain, input).status == world::HydrologyStatus::InvalidInput, "invalid interval rejected");
    input = Input(terrain); input.cells.pop_back();
    Check(world::SolveWaterBalance(terrain, input).status == world::HydrologyStatus::InvalidInput, "forcing shape mismatch rejected");
    input = Input(terrain); input.cells[0].rainfall = (std::numeric_limits<double>::max)();
    Check(world::SolveWaterBalance(terrain, input).status == world::HydrologyStatus::InvalidInput, "overflowing water volumes rejected");
    const std::atomic_bool cancel{true};
    Check(world::SolveWaterBalance(terrain, Input(terrain), &cancel).status == world::HydrologyStatus::Canceled, "cancellation explicit");
    const world::ContinentField field;
    world::HydrologyDomain domain; bool built = false;
    for (int x = -2; x <= 2 && !built; ++x) built = world::TryBuildContinentDomain(field, {x, 0}, 4096, domain);
    Check(built, "continent fixture available");
    const auto continent = world::BuildHydrology(domain);
    world::WaterBalanceInput climate;
    Check(world::TryBuildClimateForcing(continent, world::kWorldSeed, climate), "global climate forcing builds");
    result = world::SolveWaterBalance(continent, climate); CheckLedger(continent, result);
    std::cout << "Continent water: rain " << result.ledger.rainfall << ", discharge " << result.ledger.discharge
        << ", lake storage " << result.ledger.lakeStorage << ", residual " << result.ledger.residual << " m^3\n";
}
}
int main()
{
    TestPartitionAndDesert(); TestChannelAndClosed(); TestFillAndRecession(); TestRandomConservation(); TestPlateauAndClimateCoordinates(); TestValidationAndContinent();
    if (!failures) std::cout << "Water balance tests passed.\n";
    return failures != 0;
}
