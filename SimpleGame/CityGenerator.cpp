#include "stdafx.h"
#include "CityGenerator.h"
#include <algorithm>
#include <cmath>

namespace Tutorial {
namespace {
constexpr float CityHalfSize=48;
constexpr float ResidentSpeed=.65f;
CityState city;
WorldSite contractCity={};
int issuingOffice=-1;
bool contractBound=false;
std::vector<std::wstring> serviceText;
Actor* placementParent=nullptr;
class BuildingPlacement {
public:
    explicit BuildingPlacement(const CityBuilding& building):previous_(placementParent) {
        placementParent=&GetScene().Geometry().AddChild("Building"+std::to_string(building.id));
        placementParent->local.x=building.x;
        placementParent->local.z=building.z;
    }
    ~BuildingPlacement() { placementParent=previous_; }
private:
    Actor* previous_;
};
unsigned Mix(unsigned value) {
    value^=value>>16; value*=0x7feb352du; value^=value>>15;
    value*=0x846ca68bu; return value^(value>>16);
}
Color Accent() {
    const auto& profile=Profile(city.site.corporation);
    return {profile.r,profile.g,profile.b};
}
void Add(float x,float y,float z,float w,float h,float d,Color color,bool solid=false,bool glow=false) {
    if(placementParent) { x-=placementParent->local.x; z-=placementParent->local.z; }
    GetScene().AddBox({x,y,z,w,h,d,color,solid,glow},placementParent);
}
int FindBuilding(BuildingUse use) {
    for(const auto& building:city.buildings) if(building.use==use) return building.id;
    return -1;
}
void Exterior(const CityBuilding& building) {
    const BuildingPlacement placement(building);
    const auto& b=building;
    Color accent=Accent();
    Color wall=city.site.corporation==Corporation::Medical?Color{.68f,.76f,.77f}:
        city.site.corporation==Corporation::Military?Color{.26f,.28f,.3f}:Color{.2f,.26f,.31f};
    // One solid plinth defines the footprint. Upper stories add visible volume.
    Add(b.x,.2f,b.z,b.width+.6f,.4f,b.depth+.6f,{.27f,.3f,.33f},true);
    Add(b.x,b.height*.5f+.4f,b.z,b.width,b.height,b.depth,wall,true);
    if(b.style==0) {
        Add(b.x+.8f,b.height+1.4f,b.z,b.width*.6f,2,b.depth*.6f,wall);
        Add(b.x+.8f,b.height+2.5f,b.z,b.width*.65f,.2f,b.depth*.65f,accent,false,true);
    } else if(b.style==1) {
        for(float y=2;y<b.height;y+=2) {
            Add(b.x,y,b.z+b.depth*.5f+.4f,b.width+.5f,.2f,1,wall);
            Add(b.x,y+.45f,b.z+b.depth*.5f+.85f,b.width,.08f,.05f,accent,false,true);
        }
    } else if(b.style==2) {
        Add(b.x-b.width*.3f,b.height+1,b.z,1,2,1,wall);
        Add(b.x+b.width*.3f,b.height+1.5f,b.z,.1f,3,.1f,accent,false,true);
    } else {
        Add(b.x,b.height+.6f,b.z,b.width*.75f,.45f,b.depth*.75f,accent,false,true);
        Add(b.x,1,b.z-b.depth*.55f,b.width*.6f,2,2,wall);
    }
    for(float y=1.7f;y<b.height;y+=1.8f) {
        for(int col=-1;col<=1;++col) {
            Add(b.x+col*b.width*.27f,y,b.z+b.depth*.5f+.025f,b.width*.18f,.75f,.05f,accent,false,true);
            Add(b.x+b.width*.5f+.025f,y,b.z+col*b.depth*.27f,.05f,.75f,b.depth*.18f,accent,false,true);
        }
    }
    if(b.use!=BuildingUse::Scenery) {
        Add(b.x,1.2f,b.z+b.depth*.5f+.1f,1.5f,2.3f,.12f,{.08f,.12f,.16f});
        Add(b.x,2.55f,b.z+b.depth*.5f+.5f,3,.15f,1.1f,accent,false,true);
        portals.push_back({b.name+L" 입장",b.DoorX(),b.DoorZ(),MapId::Interior,0,4,b.id});
        Actor& entrance=placementParent->AddChild("Entrance");
        entrance.local.x=b.DoorX()-b.x;
        entrance.local.z=b.DoorZ()-b.z;
        portals.back().actor=&entrance;
        portals.back().actorLifetime=entrance.Lifetime();
    }
}
}
const CityState& CurrentCity() { return city; }
const CityBuilding* InteriorBuilding() {
    if(city.interiorId<0 || city.interiorId>=static_cast<int>(city.buildings.size())) return nullptr;
    return &city.buildings[city.interiorId];
}
void PrepareCity(const WorldSite& site) {
    city={}; city.site=site; city.interiorId=-1;
    city.name=std::wstring(Profile(site.corporation).name)+L" / "+std::to_wstring(site.cellX)+L":"+std::to_wstring(site.cellZ);
    std::vector<BuildingUse> uses={BuildingUse::ContractOffice,BuildingUse::ContractOffice,BuildingUse::ContractOffice,
        BuildingUse::Hospital,BuildingUse::DepartmentStore,BuildingUse::Apartment,BuildingUse::Workshop};
    uses.resize(16,BuildingUse::Scenery);
    unsigned state=Mix(site.seed^0xC170B10Cu);
    for(int i=15;i>0;--i) { state=Mix(state+unsigned(i)); std::swap(uses[i],uses[state%unsigned(i+1)]); }
    const float centers[]={-34,-12,12,34};
    int office=0;
    for(int z=0;z<4;++z) for(int x=0;x<4;++x) {
        int id=z*4+x; unsigned hash=Mix(site.seed^unsigned(id*7919+17));
        BuildingUse use=uses[id]; std::wstring name;
        switch(use) {
        case BuildingUse::ContractOffice: name=L"의뢰소 "+std::to_wstring(++office); break;
        case BuildingUse::Hospital: name=L"종합 진료소"; break;
        case BuildingUse::DepartmentStore: name=L"장비 백화점"; break;
        case BuildingUse::Apartment: name=L"임대 주거동"; break;
        case BuildingUse::Workshop: name=L"임플란트 공방"; break;
        default: name=L"기업 건물"; break;
        }
        float w=10+float(hash%3),d=10+float((hash>>4)%3);
        float height=use==BuildingUse::Scenery?5+float((hash>>8)%7):3+float((hash>>8)%3);
        city.buildings.push_back({id,use,centers[x],centers[z],w,d,height,int((hash>>12)%4),name});
    }
}
void OpenCity(const WorldSite& site) {
    const WorldSite copy=site; // Streaming teardown must not invalidate the source site.
    PrepareCity(copy); // Layout, facilities and style exist before entering the city map.
    EnterMap(MapId::City,0,43);
}
void ResetCity() {
    contractBound=false; issuingOffice=-1;
    PrepareCity(GetCitySite(0,0));
    city.interiorId=FindBuilding(BuildingUse::Apartment);
}
void OpenBuilding(int id) {
    if(id<0 || id>=static_cast<int>(city.buildings.size()) || city.buildings[id].use==BuildingUse::Scenery) return;
    city.interiorId=id; EnterMap(MapId::Interior,0,4);
}
void BuildCityExterior() {
    Add(0,-.22f,0,CityHalfSize*2,.4f,CityHalfSize*2,{.12f,.16f,.2f});
    // Connected street graph, deliberately laid out before building footprints.
    const float streets[]={-23,0,23};
    for(float lane:streets) {
        float width=lane==0?10.f:6.f;
        Add(lane,.005f,0,width,.02f,96,{.07f,.09f,.12f});
        Add(0,.006f,lane,96,.02f,width,{.07f,.09f,.12f});
        for(int mark=-44;mark<=44;mark+=4) {
            Add(lane,.025f,float(mark),.1f,.025f,1.4f,Gold,false,true);
            Add(float(mark),.026f,lane,1.4f,.025f,.1f,Gold,false,true);
        }
    }
    // Central plaza with four unobstructed approaches and offset monuments.
    Add(0,.04f,0,16,.07f,16,{.24f,.29f,.33f});
    for(int sign=-1;sign<=1;sign+=2) {
        Add(sign*5, .4f,5,2,.8f,2,{.22f,.3f,.27f},true);
        Add(sign*5,1.35f,5,.2f,1.9f,.2f,Accent(),false,true);
    }
    for(const auto& b:city.buildings) Exterior(b);
    for(int z=-40;z<=40;z+=16) {
        Add(5.5f,1.7f,float(z),.15f,3.4f,.15f,Wall,true);
        Add(5.5f,3.5f,float(z),.8f,.15f,.5f,Accent(),false,true);
    }
    portals.push_back({L"월드로 나가기",0,45,MapId::World,city.site.x,city.site.z-12});
}
void BuildCityInterior() {
    const auto* b=InteriorBuilding(); if(!b) return;
    Add(0,-.2f,0,14,.35f,12,{.18f,.22f,.26f});
    Add(0,1.6f,-6,14,3.2f,.2f,Wall,true);
    Add(-7,1.3f,0,.2f,2.6f,12,Wall,true);
    Add(7,.35f,0,.2f,.7f,12,Wall,true);
    Add(-4,.35f,6,6,.7f,.2f,Wall,true); Add(4,.35f,6,6,.7f,.2f,Wall,true);
    Add(0,2.4f,-5.85f,4,.15f,.06f,Accent(),false,true);
    if(b->use==BuildingUse::Apartment) {
        Add(-4,.35f,-2,2.2f,.7f,3.2f,{.16f,.22f,.3f},true);
        Add(-4,.76f,-2,2,.12f,3,{.45f,.48f,.5f});
        Add(4,.6f,-3,2.5f,1.2f,1.2f,Wall,true);
        Add(4,1.5f,-3,.9f,.6f,.08f,Cyan,false,true);
        Add(-6.8f,1.8f,1,.06f,1.6f,2,Accent(),false,true);
    } else {
        Add(0,.5f,-2.5f,4,1,1,Wall,true);
        if(b->use==BuildingUse::Hospital) {
            for(int x=-4;x<=4;x+=8) Add(float(x),.5f,-2,2,1,3,{.7f,.86f,.8f},true);
        } else if(b->use==BuildingUse::DepartmentStore) {
            for(int z=-3;z<=1;z+=2) for(int x=-5;x<=5;x+=10) {
                Add(float(x),.6f,float(z),1.5f,1.2f,1.2f,Wall,true);
                Add(float(x),1.4f,float(z),.7f,.4f,.5f,Accent(),false,true);
            }
        } else if(b->use==BuildingUse::Workshop) {
            Add(-4,.8f,-3,1.5f,1.6f,2,Wall,true);
        } else {
            Add(-4,1.5f,-5.8f,2.4f,1.4f,.08f,Accent(),false,true);
            Add(4,1.5f,-5.8f,2.4f,1.4f,.08f,Accent(),false,true);
        }
    }
    portals.push_back({L"도시 거리로 나가기",0,5,MapId::City,b->DoorX(),b->DoorZ()+1});
}
std::vector<CityCitizen> CityPopulation() {
    std::vector<CityCitizen> people;
    if(currentMap!=MapId::City) return people;
    // Pavement-only patrol segments: no routes cross generated building footprints.
    for(int i=0;i<24;++i) {
        unsigned h=Mix(city.site.seed+unsigned(i)*991);
        float t=std::fmod(clockTime*ResidentSpeed+(h%140),140.f);
        float position=t<70?-35+t:105-t;
        float lane=i%3==0?-19.f:i%3==1?4.f:19.f;
        CitizenRole role=CitizenRole::Civilian;
        if(city.site.corporation==Corporation::Military && i%4!=0) role=CitizenRole::Soldier;
        if(city.site.corporation==Corporation::Electronics && i%4!=0) role=CitizenRole::Robot;
        if(city.site.corporation==Corporation::Logistics && i%3==0) role=CitizenRole::Robot;
        people.push_back({i%2?position:lane,i%2?lane:position,i%2?(t<70?90.f:-90.f):(t<70?0.f:180.f),role});
    }
    return people;
}
std::wstring CityInteriorName() { const auto* b=InteriorBuilding(); return b?b->name:L"실내"; }
bool IsContractCity() { return !contractBound || (city.site.cellX==contractCity.cellX && city.site.cellZ==contractCity.cellZ); }
void BindContract() { contractCity=city.site; issuingOffice=city.interiorId; contractBound=true; }
bool CityQuestMarker(float& x,float& z) {
    if(stage==Stage::Done) return false;
    int target=stage==Stage::Module?FindBuilding(BuildingUse::Workshop):
        stage==Stage::Return && contractBound && IsContractCity()?issuingOffice:FindBuilding(BuildingUse::ContractOffice);
    if(currentMap==MapId::Interior) {
        if(IsContractCity() && target==city.interiorId && stage!=Stage::Home) { x=0; z=0; }
        else { x=0; z=5; }
    } else if(!IsContractCity()) { x=0; z=45; }
    else if(target>=0) { x=city.buildings[target].DoorX(); z=city.buildings[target].DoorZ(); }
    else return false;
    return true;
}
bool ContractWorldGoal(float& x,float& z) {
    const auto& site=contractBound?contractCity:city.site;
    x=site.x; z=site.z-10; return true;
}
std::wstring ContractSummary() {
    return std::wstring(Profile(city.site.corporation).name)+L" 의뢰: "+Profile(city.site.corporation).contracts;
}
bool CanDeliverContract() { return IsContractCity() && city.interiorId==issuingOffice; }
void SetCityServiceDialog() {
    const auto* b=InteriorBuilding(); if(!b) return;
    if(b->use==BuildingUse::Hospital)
        serviceText={b->name,L"진료 시설과 병상이 준비되어 있습니다.",L"치료·체력 시스템은 후속 단계에서 연결합니다.",L"[E] 닫기"};
    else serviceText={b->name,L"전투 장비와 임플란트를 취급합니다.",L"장비 인벤토리와 구매 기능은 후속 단계에서 연결합니다.",L"[E] 닫기"};
    dialog=Dialog::CityService;
}
const std::vector<std::wstring>& CityServiceText() { return serviceText; }
}
