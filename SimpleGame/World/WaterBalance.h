#pragma once
#include "Hydrology.h"

namespace world
{
constexpr std::uint32_t kWaterBalanceVersion = 2;
struct CellWaterForcing
{
    double rainfall = 0, evapotranspiration = 0; // m/year; ET is potential demand.
    double rechargeFraction = 0.4, groundwaterReturnFraction = 0.3;
    double channelLossFraction = 0;
    double externalInflow = 0; // m^3/year, supplied by the caller, not generated locally.
};
struct WaterBalanceInput
{
    std::vector<CellWaterForcing> cells;
    double years = 1;
    double lakeEvaporation = 0, lakeSeepage = 0; // Uniform vertical loss, m/year.
    double soilCapacityDepth = 0.25, soilDrainageRate = 1; // m, 1/year in AdvanceWaterBalance.
};
struct CellWaterState
{
    double localRunoff = 0, groundwaterReturn = 0; // Volumes, m^3 over input.years.
    double soilRetention = 0;
    double terminalStorage = 0;
    double throughflow = 0, outflow = 0;
    double waterHeight = 0, waterDepth = 0;
    double peakDepth = 0; // Surface at the end of filling, before recession.
    double aridity = 0, waterAvailability = 0;
};
struct WaterLedger
{
    double openingStorage = 0;
    double rainfall = 0, externalInput = 0;
    double evapotranspiration = 0, soilRetention = 0, channelLoss = 0;
    double lakeEvaporation = 0, lakeSeepage = 0;
    double lakeStorage = 0, terminalRetention = 0, discharge = 0;
    double residual = 0;
};
struct WaterBalanceResult
{
    HydrologyStatus status = HydrologyStatus::InvalidInput;
    std::string message;
    WaterLedger ledger;
    std::vector<CellWaterState> cells;
    std::vector<double> depressionStorage, lakeOutflow;
};

// Requires an unmodified Ready result from BuildHydrology.
// A finite-volume event from an initially dry state: runoff/fill/spill, then recession.
// This is NOT an annual equilibrium, weather simulation or resumable time integrator.
WaterBalanceResult SolveWaterBalance(const HydrologyResult& terrain, const WaterBalanceInput& input,
    const std::atomic_bool* cancel = nullptr);

// Opening state must come from the same drainage result. Null starts with empty storage.
WaterBalanceResult AdvanceWaterBalance(const HydrologyResult& terrain, const WaterBalanceInput& input,
    const WaterBalanceResult* opening, const std::atomic_bool* cancel = nullptr);

struct SeasonalWaterCell
{
    double lowFlow = 0, highFlow = 0; // m³/s across quarterly routing steps.
    double lowDepth = 0, highDepth = 0; // Range of post-fill quarterly surfaces.
    double aridity = 0, moisture = 0;
};
struct SeasonalWaterResult
{
    HydrologyStatus status = HydrologyStatus::InvalidInput;
    std::vector<SeasonalWaterCell> cells;
    unsigned years = 0;
    bool converged = false;
};
SeasonalWaterResult SolveSeasonalWater(const HydrologyResult& terrain, const WaterBalanceInput& climate,
    unsigned maximumYears, const std::atomic_bool* cancel = nullptr);

// Prototype continuous climate, without rain shadow or groundwater aquifer simulation.
// Preserves output on failure; requires an integral globally representable analysis spacing.
bool TryBuildClimateForcing(const HydrologyResult& terrain, std::uint64_t seed, WaterBalanceInput& output);
}
