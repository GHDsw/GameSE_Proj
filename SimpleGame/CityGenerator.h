#pragma once
#include "TutorialGame.h"
#include "ProceduralWorld.h"

namespace Tutorial {
enum class BuildingUse { ContractOffice,Hospital,DepartmentStore,Apartment,Workshop,Scenery,Park,Government,CorporateFacility,Headquarters };
enum class DistrictKind { Wealthy,Slum,Government,Corporate };
enum class CitizenRole { Civilian,Soldier,Robot };
struct CityBuilding {
    int id;
    BuildingUse use;
    float x,z,width,depth,height;
    int style;
    std::wstring name;
    DistrictKind district=DistrictKind::Slum;
    int blockId=-1;
    bool reserved=false;
    float DoorX() const { return x; }
    float DoorZ() const { return z+depth*.5f+1; }
};
struct CityCitizen { float x,z,facing; CitizenRole role; };
struct CityBlock { int id; float x,z; DistrictKind district; };
struct CityState {
    WorldSite site;
    std::wstring name;
    std::vector<CityBuilding> buildings;
    std::vector<CityBlock> blocks;
    int interiorId=-1;
    bool wealthyNorth=true;
};
const CityState& CurrentCity();
bool HasInterior(BuildingUse use);
const wchar_t* DistrictName(DistrictKind district);
DistrictKind DistrictAt(float x,float z);
const CityBuilding* InteriorBuilding();
void PrepareCity(const WorldSite& site);
void OpenCity(const WorldSite& site);
void ResetCity();
void BuildCityExterior();
void BuildCityInterior();
std::vector<CityCitizen> CityPopulation();
std::wstring CityInteriorName();
bool CityQuestMarker(float& x,float& z);
void OpenBuilding(int id);
void BindContract();
bool IsContractCity();
bool CanDeliverContract();
bool ContractWorldGoal(float& x,float& z);
std::wstring ContractSummary();
void SetCityServiceDialog();
const std::vector<std::wstring>& CityServiceText();
}
