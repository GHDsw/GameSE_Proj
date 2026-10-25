#include "CityDiagnostics.h"
#include "CityDesignRules.h"
#include "CityBuildings.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <map>
#include <queue>
#include <set>
#include <sstream>

namespace world
{
namespace
{
bool Rich(DistrictType t) { return t == DistrictType::Corporate || t == DistrictType::ResidentialHigh; }
bool Poor(DistrictType t) { return t == DistrictType::ResidentialLow || t == DistrictType::Slum; }

const char* IndustryName(IndustryType type)
{
    switch (type)
    {
    case IndustryType::Extraction: return "자원 채굴";
    case IndustryType::Agriculture: return "농업";
    case IndustryType::Manufacturing: return "제조";
    case IndustryType::Logistics: return "물류";
    case IndustryType::Military: return "군사";
    case IndustryType::Medical: return "의료";
    case IndustryType::Electronics: return "전자";
    default: return "서비스";
    }
}
double Area(const CityRectangle& r)
{ return TransportCoordinateDelta(r.minimum.x, r.maximum.x) * TransportCoordinateDelta(r.minimum.z, r.maximum.z); }

struct RoadAccess
{
    std::map<std::uint64_t, WorldPosition> nodes;
    std::map<std::uint64_t, const UrbanRoadEdge*> roads;
    std::set<std::uint64_t> reachable;
    explicit RoadAccess(const CityLayout& layout)
    {
        std::map<std::uint64_t, std::vector<std::uint64_t>> graph;
        std::queue<std::uint64_t> pending;
        for (const auto& node : layout.roadNodes)
        {
            nodes.emplace(node.id, node.position);
            if (node.position.x == layout.anchor.position.x && node.position.z == layout.anchor.position.z
                && reachable.insert(node.id).second) pending.push(node.id);
        }
        for (const auto& road : layout.roads)
        {
            roads.emplace(road.id, &road);
            if (!nodes.count(road.a) || !nodes.count(road.b)) continue;
            graph[road.a].push_back(road.b); graph[road.b].push_back(road.a);
        }
        while (!pending.empty())
        {
            const auto current = pending.front(); pending.pop();
            for (const auto next : graph[current])
                if (reachable.insert(next).second) pending.push(next);
        }
    }
    bool CanReach(std::uint64_t roadId, WorldPosition point) const
    {
        const auto found = roads.find(roadId);
        if (found == roads.end()) return false;
        const auto& road = *found->second;
        if (!reachable.count(road.a) || !reachable.count(road.b)
            || !nodes.count(road.a) || !nodes.count(road.b) || road.a == road.b) return false;
        const auto a = nodes.at(road.a), b = nodes.at(road.b);
        if (point.x < (std::min)(a.x, b.x) || point.x > (std::max)(a.x, b.x)
            || point.z < (std::min)(a.z, b.z) || point.z > (std::max)(a.z, b.z)) return false;
        const double dx = TransportCoordinateDelta(a.x, b.x), dz = TransportCoordinateDelta(a.z, b.z);
        const double px = TransportCoordinateDelta(a.x, point.x), pz = TransportCoordinateDelta(a.z, point.z);
        return (dx != 0.0 || dz != 0.0)
            && std::fabs(dx * pz - dz * px) <= 1.0e-6 * (1.0 + std::fabs(dx) + std::fabs(dz));
    }
};

const char* DistrictName(DistrictType type)
{
    switch (type)
    {
    case DistrictType::Downtown: return "도심";
    case DistrictType::Commercial: return "상업";
    case DistrictType::ResidentialHigh: return "부유 주거";
    case DistrictType::ResidentialLow: return "저소득 주거";
    case DistrictType::Industrial: return "산업";
    case DistrictType::Corporate: return "기업";
    case DistrictType::Slum: return "빈민";
    case DistrictType::Entertainment: return "유흥";
    case DistrictType::Logistics: return "물류";
    case DistrictType::Government: return "국가시설";
    default: return "알 수 없음";
    }
}

const char* SettlementName(SettlementType type)
{
    switch (type)
    {
    case SettlementType::Outpost: return "전초기지";
    case SettlementType::Village: return "마을";
    case SettlementType::Town: return "소도시";
    case SettlementType::City: return "도시";
    case SettlementType::MajorCity: return "대도시";
    case SettlementType::MegaCity: return "메가시티";
    default: return "알 수 없음";
    }
}
}

std::vector<std::string> AuditCityAccess(const CityLayout& layout)
{
    std::vector<std::string> issues;
    const RoadAccess access(layout);
    std::map<std::uint64_t, const CityLot*> lots;
    for (const auto& lot : layout.lots) lots.emplace(lot.id, &lot);
    for (const auto& building : layout.buildings)
    {
        const auto lot = lots.find(building.lot);
        if (lot == lots.end() || lot->second->publicSpace != 0
            || !access.CanReach(lot->second->frontageRoad, lot->second->roadAccess))
            issues.push_back("Building road access is off-road or unreachable: " + std::to_string(building.id));
    }
    for (const auto& space : layout.publicSpaces)
        if (!access.CanReach(space.frontageRoad, space.roadAccess))
            issues.push_back("Public-space road access is off-road or unreachable: " + std::to_string(space.id));
    return issues;
}

CityDiagnostics AnalyzeCity(const CityLayout& layout)
{
    CityDiagnostics result;
    result.city = layout.anchor.id;
    const RoadAccess access(layout);
    result.roadNodes = layout.roadNodes.size(); result.reachableRoadNodes = access.reachable.size();
    result.buildings = layout.buildings.size(); result.publicSpaces = layout.publicSpaces.size();
    std::map<std::uint64_t, CityDistrictStatistics> statistics;
    for (const auto& district : layout.districts)
    { auto& s = statistics[district.id]; s.id = district.id; s.type = district.type; s.coreSpan = district.coreSpan; }
    using Key = std::pair<std::int64_t, std::int64_t>;
    std::map<Key, std::uint64_t> cells;
    std::map<std::uint64_t, const CityLot*> lots;
    std::size_t unknown = 0;
    for (const auto& cell : layout.cells)
    {
        cells.emplace(Key{ cell.coordinate.x, cell.coordinate.z }, cell.district);
        if (statistics.count(cell.district)) ++statistics.at(cell.district).cells;
        else ++unknown;
    }
    for (const auto& cell : cells)
    {
        if (!statistics.count(cell.second) || cell.first.first < -48 || cell.first.first > 48
            || cell.first.second < -48 || cell.first.second > 48) continue;
        bool complete = true;
        for (int dz = 0; dz <= 1; ++dz) for (int dx = 0; dx <= 1; ++dx)
        {
            const auto next = cells.find({ cell.first.first + dx, cell.first.second + dz });
            complete &= next != cells.end() && next->second == cell.second;
        }
        statistics.at(cell.second).completeLandPatches += complete;
    }
    for (const auto& block : layout.blocks)
    {
        if (!statistics.count(block.district)) { ++unknown; continue; }
        auto& s = statistics.at(block.district); ++s.blocks;
        for (const auto& area : block.buildableAreas) s.buildableSquareMeters += Area(area);
    }
    for (const auto& lot : layout.lots)
    {
        lots.emplace(lot.id, &lot);
        if (!statistics.count(lot.district)) { ++unknown; continue; }
        auto& s = statistics.at(lot.district); ++s.lots;
        if (lot.publicSpace != 0) ++s.reservedLots; else ++s.buildingLots;
    }
    for (const auto& building : layout.buildings)
    {
        const auto lot = lots.find(building.lot);
        const bool reachable = lot != lots.end() && lot->second->publicSpace == 0
            && access.CanReach(lot->second->frontageRoad, lot->second->roadAccess);
        result.reachableBuildings += reachable;
        if (!statistics.count(building.district)) { ++unknown; continue; }
        auto& s = statistics.at(building.district);
        ++s.buildings; s.reachableBuildings += reachable;
        s.headquarters += building.headquarters;
        s.contracts += building.use == BuildingUse::ContractOffice;
        s.clinics += building.use == BuildingUse::Clinic;
        s.retail += building.use == BuildingUse::Retail;
        s.residents += building.residents; s.workers += building.workers;
    }
    for (const auto& space : layout.publicSpaces)
    {
        result.reachablePublicSpaces += access.CanReach(space.frontageRoad, space.roadAccess);
        if (!statistics.count(space.district)) { ++unknown; continue; }
        auto& s = statistics.at(space.district);
        if (space.type == PublicSpaceType::Park) { ++s.parks; s.parkSquareMeters += Area(space.bounds); }
        else ++s.plazas;
    }
    const auto observe = [&](CityDiagnosticKind kind, std::uint64_t district, const std::string& message)
    { result.observations.push_back({ kind, district, message }); };
    std::size_t richCells = 0, poorCells = 0, richClinics = 0, poorClinics = 0, richRetail = 0, poorRetail = 0;
    std::size_t headquarters = 0, contracts = 0, richParks = 0, poorParks = 0, plazas = 0;
    std::size_t corporateCells = 0, corporateHeadquarters = 0;
    for (const auto& entry : statistics)
    {
        const auto& s = entry.second;
        result.districts.push_back(s);
        if (s.cells > 0 && s.blocks == 0)
            observe(CityDiagnosticKind::NoBlocks, s.id, "닫힌 도로 블록 없음. 보호 핵심 부지 폭: "
                + std::to_string(s.coreSpan) + "셀. 같은 지구 2×2 육상 후보: "
                + std::to_string(s.completeLandPatches) + (s.completeLandPatches == 0
                    ? "개. 지형/구역의 폭부터 확인." : "개. 도로 루프와 단순 면 추출 조건 확인."));
        else if (s.blocks > 0 && s.buildableSquareMeters <= 0.0)
            observe(CityDiagnosticKind::NoBuildableLand, s.id, "블록은 있지만 도로·보도 후퇴선 이후 건축 가능 땅이 없음.");
        else if (s.buildableSquareMeters > 0.0 && s.lots == 0)
            observe(CityDiagnosticKind::NoFrontageLots, s.id, "건축 가능 땅은 있지만 필지가 없음. 도로 접면·최소 12m 폭/깊이 조건 확인.");
        else if (s.lots > 0 && s.buildingLots == 0)
            observe(CityDiagnosticKind::NoBuildingLots, s.id, "모든 필지가 공공 공간에 예약되어 건물용 필지가 없음.");
        if (s.buildings < s.buildingLots)
            observe(CityDiagnosticKind::MissingBuildings, s.id, "건물용 필지보다 건물이 적음. 건물 생성 누락 확인.");
        if (Rich(s.type))
        { richCells += s.cells; richClinics += s.clinics; richRetail += s.retail; richParks += s.parks; }
        if (Poor(s.type))
        { poorCells += s.cells; poorClinics += s.clinics; poorRetail += s.retail; poorParks += s.parks; }
        headquarters += s.headquarters; contracts += s.contracts; plazas += s.plazas;
        if (s.type == DistrictType::Corporate) { corporateCells += s.cells; corporateHeadquarters += s.headquarters; }
    }
    if (layout.anchor.type >= SettlementType::City)
    {
        if (richCells == 0 || poorCells == 0)
            observe(CityDiagnosticKind::MissingIncomeDistrict, 0, "부유 또는 저소득 지구의 시가지 셀이 없음. 지구 생성 단계 확인.");
        if (headquarters == 0) observe(CityDiagnosticKind::MissingHeadquarters, 0, "본사 없음. 기업/부유 주거 지구의 건물용 필지 확인.");
        if (corporateCells > 0 && headquarters > 0 && corporateHeadquarters == 0)
            observe(CityDiagnosticKind::HeadquartersFallback, 0,
                "기업 지구 대신 부유 주거지에 본사가 대체 배치됨. 기업 핵심 부지·블록·필지 확인.");
        if (contracts < 3) observe(CityDiagnosticKind::MissingContracts, 0,
            "의뢰소 " + std::to_string(contracts) + "/3개. 구역별 건물용 필지와 우선 시설 예약 확인.");
        if (richCells > 0 && richClinics == 0) observe(CityDiagnosticKind::MissingClinic, 0, "부유 지구 병원 없음. 해당 구역의 블록→필지→건물 단계를 확인.");
        if (poorCells > 0 && poorClinics == 0) observe(CityDiagnosticKind::MissingClinic, 0, "저소득 지구 병원 없음. 해당 구역의 블록→필지→건물 단계를 확인.");
        if (richCells > 0 && richRetail == 0) observe(CityDiagnosticKind::MissingRetail, 0, "부유 지구 상점 없음. 기능용 필지와 용도 예약 확인.");
        if (poorCells > 0 && poorRetail == 0) observe(CityDiagnosticKind::MissingRetail, 0, "저소득 지구 상점 없음. 기능용 필지와 용도 예약 확인.");
        if (richCells > 0 && richParks == 0) observe(CityDiagnosticKind::MissingPark, 0, "큰 부유 공원 없음. 확인 조건: 최소 96m, 도로 접면, 기능용 필지 보호.");
        if (poorCells > 0 && poorParks == 0) observe(CityDiagnosticKind::MissingPark, 0, "작은 저소득 공원 없음. 확인 조건: 최소 24m, 도로 접면, 기능용 필지 보호.");
        if (plazas == 0) observe(CityDiagnosticKind::MissingPlaza, 0, "국가시설/도심 광장 없음. 접면 후보와 필지 보호 조건 확인.");
    }
    if (result.reachableBuildings < result.buildings)
        observe(CityDiagnosticKind::UnreachableBuildings, 0, "도시 중심에서 접근 도로까지 연결되지 않는 건물이 있음.");
    const auto coverage = AnalyzeCityContracts(layout);
    if (coverage.offices >= 3 && coverage.districts < (std::min)(std::size_t{ 3 }, coverage.eligibleDistricts))
        observe(CityDiagnosticKind::ConcentratedContracts, 0,
            "의뢰소가 " + std::to_string(coverage.districts) + "개 지구에 집중됨. 본사·병원·상점을 제외한 분산 후보 지구: "
                + std::to_string(coverage.eligibleDistricts) + "개. 의뢰소 우선 예약 확인.");
    if (result.reachablePublicSpaces < result.publicSpaces)
        observe(CityDiagnosticKind::UnreachablePublicSpaces, 0, "도시 중심에서 접근 도로까지 연결되지 않는 공공 공간이 있음.");
    if (layout.growthLimited) observe(CityDiagnosticKind::GrowthLimited, 0, "시가지가 목표 면적에 도달하지 못함. 지형·수계·탐색 반경 확인.");
    if (unknown > 0) observe(CityDiagnosticKind::UnknownDistrict, 0, "알 수 없는 지구를 참조하는 데이터: " + std::to_string(unknown) + "개.");
    return result;
}

CityComparisonSummary SummarizeCity(const CityLayout& layout, const CityDiagnostics& diagnostics,
    std::size_t structuralIssues)
{
    CityComparisonSummary result;
    result.city = layout.anchor.id; result.grade = layout.anchor.type;
    result.industry = layout.anchor.profile.primaryIndustry;
    result.cells = layout.cells.size(); result.districts = layout.districts.size();
    result.blocks = layout.blocks.size(); result.buildings = layout.buildings.size();
    result.reachableBuildings = diagnostics.reachableBuildings;
    result.observations = diagnostics.observations.size(); result.structuralIssues = structuralIssues;
    result.squareKilometers = static_cast<double>(result.cells) * layout.cellMeters * layout.cellMeters / 1000000.0;
    const auto coverage = AnalyzeCityContracts(layout);
    result.contractOffices = coverage.offices; result.contractDistricts = coverage.districts;
    result.contractEligibleDistricts = coverage.eligibleDistricts;
    std::map<std::uint64_t, DistrictType> districtTypes;
    for (const auto& district : layout.districts) districtTypes.emplace(district.id, district.type);
    for (const auto& cell : layout.cells)
    {
        const auto found = districtTypes.find(cell.district);
        if (found == districtTypes.end() || static_cast<std::size_t>(found->second) >= result.districtCells.size())
            ++result.unknownDistrictCells;
        else ++result.districtCells[static_cast<std::size_t>(found->second)];
    }
    for (const auto& center : layout.centers)
    {
        const auto role = static_cast<std::size_t>(center.type);
        if (role < result.centersByRole.size()) ++result.centersByRole[role];
    }
    std::map<std::uint64_t, WorldPosition> nodes;
    for (const auto& node : layout.roadNodes) nodes.emplace(node.id, node.position);
    for (const auto& block : layout.blocks)
    {
        WorldPosition minimum{}, maximum{};
        bool valid = block.boundaryNodes.size() >= 4 && std::isfinite(block.areaSquareMeters) && block.areaSquareMeters > 0.0;
        bool first = true;
        for (const auto id : block.boundaryNodes)
        {
            const auto found = nodes.find(id);
            if (found == nodes.end()) { valid = false; break; }
            const auto point = found->second;
            if (first) { minimum = maximum = point; first = false; }
            minimum.x = (std::min)(minimum.x, point.x); minimum.z = (std::min)(minimum.z, point.z);
            maximum.x = (std::max)(maximum.x, point.x); maximum.z = (std::max)(maximum.z, point.z);
        }
        const double width = TransportCoordinateDelta(minimum.x, maximum.x);
        const double depth = TransportCoordinateDelta(minimum.z, maximum.z);
        const double boxArea = width * depth;
        if (!valid || !std::isfinite(boxArea) || width <= 0.0 || depth <= 0.0 || block.areaSquareMeters > boxArea)
            ++result.unclassifiedBlocks;
        else if (block.areaSquareMeters < boxArea) ++result.concaveBlocks;
        else
        {
            ++result.rectangularBlocks;
            result.elongatedBlocks += (std::max)(width, depth) >= 1.5 * (std::min)(width, depth);
        }
    }
    for (const auto& building : layout.buildings)
    {
        result.totalFloors += building.floors;
        result.maximumFloors = (std::max)(result.maximumFloors, building.floors);
        switch (building.use)
        {
        case BuildingUse::Apartment:
        case BuildingUse::Tenement: ++result.residential; break;
        case BuildingUse::OfficeTower: ++result.office; break;
        case BuildingUse::Factory:
        case BuildingUse::Warehouse:
        case BuildingUse::Workshop: ++result.industrial; break;
        default: ++result.other; break;
        }
    }
    return result;
}

std::string FormatCityComparison(std::vector<CityComparisonSummary> summaries)
{
    std::sort(summaries.begin(), summaries.end(), [](const CityComparisonSummary& a, const CityComparisonSummary& b)
    { return a.city < b.city; });
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::fixed << std::setprecision(2);
    text << "[도시 구조 비교]\n내부 생성기: " << kCityLayoutGeneratorVersion
        << "\nID | 등급 | 주력 산업 | 시가지㎢ | 지구/블록 | 건물 | 평균/최고 층수 | 주거%/업무%/산업%/기타% | 건물 도로접근% | 구조오류/관찰\n";
    for (const auto& s : summaries)
    {
        const auto percent = [&](std::size_t count)
        { return s.buildings == 0 ? 0.0 : 100.0 * count / s.buildings; };
        text << s.city << " | " << SettlementName(s.grade) << " | " << IndustryName(s.industry)
            << " | " << s.squareKilometers << " | " << s.districts << '/' << s.blocks
            << " | " << s.buildings << " | " << (s.buildings == 0 ? 0.0 : static_cast<double>(s.totalFloors) / s.buildings)
            << '/' << s.maximumFloors << " | " << percent(s.residential) << '/' << percent(s.office)
            << '/' << percent(s.industrial) << '/' << percent(s.other)
            << " | " << percent(s.reachableBuildings) << " | " << s.structuralIssues << '/' << s.observations << '\n';
    }
    text << "\n[중심지 구성]\nID | 도심/교통/기업/산업/상업/구도심\n";
    for (const auto& s : summaries)
    {
        text << s.city << " | ";
        for (std::size_t i = 0; i < s.centersByRole.size(); ++i)
            text << (i == 0 ? "" : "/") << s.centersByRole[i];
        text << '\n';
    }
    text << "\n[지구 면적 비중(%)]\nID | 도심/상업/부유주거/저소득주거/산업/기업/빈민/유흥/물류/국가시설 | 미분류\n";
    for (const auto& s : summaries)
    {
        const auto percent = [&](std::size_t count)
        { return s.cells == 0 ? 0.0 : 100.0 * count / s.cells; };
        text << s.city << " | ";
        for (std::size_t i = 0; i < s.districtCells.size(); ++i)
            text << (i == 0 ? "" : "/") << percent(s.districtCells[i]);
        text << " | " << percent(s.unknownDistrictCells) << '\n';
    }
    text << "\n[블록 형태]\nID | 직사각형/꺾인형/미분류 | 직사각형 중 장변형(종횡비 1.5 이상)\n";
    for (const auto& s : summaries)
        text << s.city << " | " << s.rectangularBlocks << '/' << s.concaveBlocks << '/' << s.unclassifiedBlocks
            << " | " << s.elongatedBlocks << '\n';
    text << "\n[의뢰소 분산]\nID | 의뢰소 수/배치 지구 수 | 보수적 분산 후보 지구 수\n";
    for (const auto& s : summaries)
        text << s.city << " | " << s.contractOffices << '/' << s.contractDistricts << " | " << s.contractEligibleDistricts << '\n';
    text << "분산 후보는 본사·병원·기존 상점을 바꾸지 않는 기준이다. 실제 의뢰 서비스나 최소 이동 거리 보장은 아니다.\n"
        << "블록 형태는 직교 경계와 면적/경계상자로 집계한다. 구조 유효성은 별도 검사 결과를 확인한다.\n"
        << "시가지는 셀 면적 합계이며 외곽 경계 상자의 면적이 아니다. 지구 비중도 셀 면적 기준이다. 용도 비율은 건물 수 기준이다.\n"
        << "주거=아파트·연립, 업무=사무실, 산업=공장·창고·작업장, 기타=상점·의료·국가시설·의뢰소·유흥 등.\n"
        << "도로접근은 그래프 연결 기준이며 보행 충돌·서비스 구현·화면 검증을 뜻하지 않는다.\n";
    return text.str();
}

std::string FormatCityDiagnostics(const CityLayout& layout, const CityDiagnostics& diagnostics,
    const std::vector<std::string>& structuralIssues)
{
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::fixed << std::setprecision(0);
    text << "도시 생성 진단\n도시 ID: " << layout.anchor.id << " | 내부 생성기: " << kCityLayoutGeneratorVersion
        << " | 등급: " << SettlementName(layout.anchor.type)
        << "\n위치: " << layout.anchor.position.x << ", " << layout.anchor.position.z
        << "\n구조 검사 오류: " << structuralIssues.size() << " | 기획/분포 관찰: " << diagnostics.observations.size()
        << "\n도로 노드 연결: " << diagnostics.reachableRoadNodes << '/' << diagnostics.roadNodes
        << " | 건물 접근: " << diagnostics.reachableBuildings << '/' << diagnostics.buildings
        << " | 공공 공간 접근: " << diagnostics.reachablePublicSpaces << '/' << diagnostics.publicSpaces << "\n\n";
    const auto& profile = layout.anchor.profile;
    text << std::setprecision(2) << "[도시 프로필]\n주력 산업 " << IndustryName(profile.primaryIndustry)
        << " | 밀도 " << profile.density << " | 부 " << profile.wealth
        << " | 기업 통제 " << profile.corporateControl << " | 범죄 " << profile.crime
        << " | 오염 " << profile.pollution << " | 산업화 " << profile.industrialization
        << " | 수직성 " << profile.verticality << " | 도로 규칙성 " << profile.roadRegularity << "\n\n"
        << std::setprecision(0);
    text << FormatCityComparison({ SummarizeCity(layout, diagnostics, structuralIssues.size()) }) << '\n';
    text << "[지구별 생성 단계]\nID | 구역 | 셀(2×2 후보) | 성장 영향력 | 보호 핵심 부지 | 기본 블록 간격(m) | 블록 | 건축가능㎡ | 필지(건물용/공공예약) | 건물(접근가능)\n";
    for (const auto& s : diagnostics.districts)
        text << s.id << " | " << DistrictName(s.type) << " | " << s.cells << '(' << s.completeLandPatches << ") | "
            << std::setprecision(2) << CityDistrictGrowthWeight(s.type, profile) << std::setprecision(0) << " | "
            << s.coreSpan << 'x' << s.coreSpan << " | " << CityBlockSpan(s.type, layout.anchor) * layout.cellMeters
            << " | " << s.blocks << " | " << s.buildableSquareMeters << " | " << s.lots << '(' << s.buildingLots << '/' << s.reservedLots
            << ") | " << s.buildings << '(' << s.reachableBuildings << ")\n";
    text << "\n[시설·인구 수용량]\nID | 본사/의뢰소/병원/상점 | 공원/광장 | 공원㎡ | 주민/노동자\n";
    for (const auto& s : diagnostics.districts)
        text << s.id << " | " << s.headquarters << '/' << s.contracts << '/' << s.clinics << '/' << s.retail
            << " | " << s.parks << '/' << s.plazas << " | " << s.parkSquareMeters << " | " << s.residents << '/' << s.workers << '\n';
    text << "\n[관찰과 확인할 조건]\n";
    for (const auto& observation : diagnostics.observations)
        text << "- [" << observation.district << "] " << observation.message << '\n';
    if (diagnostics.observations.empty()) text << "없음\n";
    text << "\n[구조 검사 오류: 최대 100개 표시]\n";
    for (std::size_t i = 0; i < (std::min)(structuralIssues.size(), std::size_t{ 100 }); ++i)
        text << "- " << structuralIssues[i] << '\n';
    if (structuralIssues.empty()) text << "없음\n";
    if (structuralIssues.size() > 100) text << "나머지 " << structuralIssues.size() - 100 << "개 생략\n";
    text << "\n구조 오류와 기획상 부족은 별개다. 부족 원인의 '확인 조건'은 후보 탈락 이력의 확정 판정이 아니다.\n"
        << "도로 그래프 접근 가능은 보행 길찾기/충돌 검증을 뜻하지 않는다. 화면 가림·표시 밀도와 실제 서비스는 별도 확인이 필요하다.\n"
        << "이 보고서만으로 Phase 5 완료나 실행 검증 성공을 판정하지 않는다.\n";
    return text.str();
}
}
