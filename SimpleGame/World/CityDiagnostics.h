#pragma once

#include <array>
#include "CityLayout.h"

namespace world
{
enum class CityDiagnosticKind : std::uint8_t
{
    NoBlocks, NoBuildableLand, NoFrontageLots, NoBuildingLots, MissingBuildings,
    MissingIncomeDistrict, MissingClinic, MissingRetail, MissingContracts,
    MissingHeadquarters, MissingPark, MissingPlaza, UnreachableBuildings,
    UnreachablePublicSpaces, GrowthLimited, UnknownDistrict, HeadquartersFallback, ConcentratedContracts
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

// Compact, read-only comparison data; no retained layout or Actors.
struct CityComparisonSummary
{
    std::uint64_t city = 0;
    SettlementType grade = SettlementType::Outpost;
    IndustryType industry = IndustryType::Services;
    std::size_t cells = 0, districts = 0, blocks = 0, buildings = 0;
    std::size_t residential = 0, office = 0, industrial = 0, other = 0;
    std::size_t reachableBuildings = 0, observations = 0, structuralIssues = 0;
    std::int64_t totalFloors = 0;
    int maximumFloors = 0;
    double squareKilometers = 0.0;
    std::array<std::size_t, static_cast<std::size_t>(DistrictType::Government) + 1> districtCells{};
    std::array<std::size_t, static_cast<std::size_t>(UrbanCenterType::OldTown) + 1> centersByRole{};
    std::size_t unknownDistrictCells = 0;
    std::size_t rectangularBlocks = 0, concaveBlocks = 0, elongatedBlocks = 0, unclassifiedBlocks = 0;
    std::size_t contractOffices = 0, contractDistricts = 0, contractEligibleDistricts = 0;
};

CityComparisonSummary SummarizeCity(const CityLayout& layout, const CityDiagnostics& diagnostics,
    std::size_t structuralIssues = 0);
// Rows are sorted by city ID. Shares count buildings, not floor area or occupants.
std::string FormatCityComparison(std::vector<CityComparisonSummary> summaries);

// Read-only diagnostics: they never repair/reseed or alter generation results.
CityDiagnostics AnalyzeCity(const CityLayout& layout);
std::vector<std::string> AuditCityAccess(const CityLayout& layout);
std::string FormatCityDiagnostics(const CityLayout& layout, const CityDiagnostics& diagnostics,
    const std::vector<std::string>& structuralIssues = {});
}
