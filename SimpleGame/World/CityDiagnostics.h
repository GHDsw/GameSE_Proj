#pragma once

#include "CityLayout.h"

namespace world
{
enum class CityDiagnosticKind : std::uint8_t
{
    NoBlocks, NoBuildableLand, NoFrontageLots, NoBuildingLots, MissingBuildings,
    MissingIncomeDistrict, MissingClinic, MissingRetail, MissingContracts,
    MissingHeadquarters, MissingPark, MissingPlaza, UnreachableBuildings,
    UnreachablePublicSpaces, GrowthLimited, UnknownDistrict, HeadquartersFallback
};

struct CityDiagnostic
{
    CityDiagnosticKind kind;
    std::uint64_t district = 0; // Zero denotes a city/income-band observation.
    std::string message;
};

struct CityDistrictStatistics
{
    std::uint64_t id = 0;
    DistrictType type = DistrictType::Downtown;
    int coreSpan = 1;
    std::size_t cells = 0, completeLandPatches = 0, blocks = 0;
    std::size_t lots = 0, buildingLots = 0, reservedLots = 0, buildings = 0;
    std::size_t reachableBuildings = 0, headquarters = 0, contracts = 0, clinics = 0, retail = 0;
    std::size_t parks = 0, plazas = 0;
    std::int64_t residents = 0, workers = 0;
    double buildableSquareMeters = 0.0, parkSquareMeters = 0.0;
};

struct CityDiagnostics
{
    std::uint64_t city = 0;
    std::size_t roadNodes = 0, reachableRoadNodes = 0;
    std::size_t buildings = 0, reachableBuildings = 0;
    std::size_t publicSpaces = 0, reachablePublicSpaces = 0;
    std::vector<CityDistrictStatistics> districts;
    std::vector<CityDiagnostic> observations;
};

// Read-only diagnostics: they never repair/reseed or alter generation results.
CityDiagnostics AnalyzeCity(const CityLayout& layout);
std::vector<std::string> AuditCityAccess(const CityLayout& layout);
std::string FormatCityDiagnostics(const CityLayout& layout, const CityDiagnostics& diagnostics,
    const std::vector<std::string>& structuralIssues = {});
}
