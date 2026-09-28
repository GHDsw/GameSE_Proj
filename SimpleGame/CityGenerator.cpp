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
        Actor& district=GetScene().Geometry().EnsureChild("District"+std::to_string(static_cast<int>(building.district)),ActorKind::Group);
        placementParent=&district.AddChild("Building"+std::to_string(building.id));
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
Actor& Add(float x,float y,float z,float w,float h,float d,Color color,bool solid=false,bool glow=false) {
    if(placementParent) { x-=placementParent->local.x; z-=placementParent->local.z; }
    return GetScene().AddBox({x,y,z,w,h,d,color,solid,glow},placementParent);
}
int FindBuilding(BuildingUse use) {
    for(const auto& building:city.buildings) if(building.use==use) return building.id;
    return -1;
}
void Park(const CityBuilding& b) {
    Add(b.x,.08f,b.z,17,.12f,17,{.23f,.48f,.31f});
    Add(b.x,.16f,b.z,3,.05f,17,{.72f,.75f,.7f});
    Add(b.x,.17f,b.z,17,.05f,3,{.72f,.75f,.7f});
    for(int dx=-1;dx<=1;dx+=2) for(int dz=-1;dz<=1;dz+=2) {
        Add(b.x+dx*5,.8f,b.z+dz*5,.5f,1.6f,.5f,{.35f,.26f,.18f},true);
        Add(b.x+dx*5,2.2f,b.z+dz*5,2.5f,2.2f,2.5f,{.25f,.6f,.37f});
    }
    Add(b.x+4,.45f,b.z,2.5f,.6f,.7f,{.7f,.65f,.5f},true);
    Actor& sign=placementParent->AddChild("ParkSign",ActorKind::Label);
    sign.local.z=8; sign.local.y=1.5f; sign.text=L"시민 정원 / 부촌"; sign.color=Gold;
}
void Exterior(const CityBuilding& building) {
    const BuildingPlacement placement(building);
    const auto& b=building;
    if(b.use==BuildingUse::Park) { Park(b); return; }
    const bool poor=b.district==DistrictKind::Slum;
    const bool wealthy=b.district==DistrictKind::Wealthy;
    Color accent=wealthy?Color{.7f,.92f,1.f}:Accent();
    Color wall=poor?Color{.17f,.18f,.2f}:wealthy?Color{.76f,.8f,.82f}:
        b.district==DistrictKind::Government?Color{.48f,.53f,.58f}:Color{.25f,.34f,.42f};
    Add(b.x,.2f,b.z,b.width+.6f,.4f,b.depth+.6f,wealthy?Color{.64f,.69f,.72f}:Color{.24f,.27f,.3f},true);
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
    if(poor) {
        // Rear service pipes and patched panels reinforce the back-alley frontage.
        Add(b.x-b.width*.35f,b.height*.45f,b.z+b.depth*.5f+.1f,.3f,b.height*.8f,.3f,{.3f,.24f,.19f});
        Add(b.x+2,1.4f,b.z+b.depth*.5f+.12f,2.2f,.8f,.06f,{.24f,.2f,.19f});
        Actor& neon=Add(b.x,2.7f,b.z+b.depth*.5f+.3f,3,.22f,.15f,Pink,false,true);
        neon.flicker=true; neon.flickerSeed=Mix(city.site.seed+unsigned(b.id));
    }
    if(b.use==BuildingUse::Government) {
        for(int col=-1;col<=1;++col)
            Add(b.x+col*3,1.8f,b.z+b.depth*.5f+.35f,.5f,3.6f,.6f,{.7f,.72f,.7f});
    }
    if(b.use==BuildingUse::Headquarters) {
        Add(b.x,b.height*.5f,b.z+b.depth*.5f+.1f,.35f,b.height,.12f,Accent(),false,true);
        Add(b.x,b.height+2.8f,b.z,4,.35f,4,Accent(),false,true);
    }
    Actor& sign=placementParent->AddChild("BuildingSign",ActorKind::Label);
    sign.local.y=3; sign.local.z=b.depth*.5f+1;
    sign.text=std::wstring(DistrictName(b.district))+L" / "+b.name;
    sign.color=wealthy?Gold:accent;
    if(HasInterior(b.use)) {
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
bool HasInterior(BuildingUse use) {
    return use==BuildingUse::ContractOffice || use==BuildingUse::Hospital ||
        use==BuildingUse::DepartmentStore || use==BuildingUse::Apartment || use==BuildingUse::Workshop;
}
const wchar_t* DistrictName(DistrictKind district) {
    switch(district) {
    case DistrictKind::Wealthy: return L"부촌";
    case DistrictKind::Slum: return L"빈촌";
    case DistrictKind::Government: return L"국가시설";
    default: return L"기업시설";
    }
}
DistrictKind DistrictAt(float x,float z) {
    if(std::fabs(x)<23 && std::fabs(z)<23)
        return x<0?DistrictKind::Government:DistrictKind::Corporate;
    return (city.wealthyNorth?z:-z)<0?DistrictKind::Wealthy:DistrictKind::Slum;
}
void PrepareCity(const WorldSite& site) {
    city={}; city.site=site; city.interiorId=-1;
    city.wealthyNorth=(Mix(site.seed)&1u)==0;
    city.name=std::wstring(Profile(site.corporation).name)+L" / "+std::to_wstring(site.cellX)+L":"+std::to_wstring(site.cellZ);
    std::vector<BuildingUse> rich={BuildingUse::Park,BuildingUse::Hospital,BuildingUse::DepartmentStore,
        BuildingUse::ContractOffice,BuildingUse::Scenery,BuildingUse::Scenery};
    std::vector<BuildingUse> poor={BuildingUse::Apartment,BuildingUse::Workshop,
        BuildingUse::ContractOffice,BuildingUse::ContractOffice,BuildingUse::Scenery,BuildingUse::Scenery};
    unsigned state=Mix(site.seed^0xC170B10Cu);
    for(int i=5;i>0;--i) {
        state=Mix(state+unsigned(i)); std::swap(rich[i],rich[state%unsigned(i+1)]);
        state=Mix(state+unsigned(i)); std::swap(poor[i],poor[state%unsigned(i+1)]);
    }
    const float centers[]={-34,-12,12,34};
    int richIndex=0,poorIndex=0,office=0,headquarters=-1;
    float highestRoof=0;
    for(int z=0;z<4;++z) for(int x=0;x<4;++x) {
        const int id=z*4+x;
        const unsigned hash=Mix(site.seed^unsigned(id*7919+17));
        const DistrictKind district=DistrictAt(centers[x],centers[z]);
        BuildingUse use;
        if(district==DistrictKind::Wealthy) use=rich[richIndex++];
        else if(district==DistrictKind::Slum) use=poor[poorIndex++];
        else if(district==DistrictKind::Government) use=BuildingUse::Government;
        else use=z==1?BuildingUse::Headquarters:BuildingUse::CorporateFacility;
        std::wstring name;
        switch(use) {
        case BuildingUse::ContractOffice: name=L"의뢰소 "+std::to_wstring(++office); break;
        case BuildingUse::Hospital: name=L"프리미엄 종합병원"; break;
        case BuildingUse::DepartmentStore: name=L"센트럴 백화점"; break;
        case BuildingUse::Apartment: name=L"외곽 임대 주거동"; break;
        case BuildingUse::Workshop: name=L"뒷골목 임플란트 공방"; break;
        case BuildingUse::Park: name=L"시민 정원"; break;
        case BuildingUse::Government: name=z==1?L"도시 행정청":L"공공 치안청"; break;
        case BuildingUse::Headquarters: name=std::wstring(Profile(site.corporation).name)+L" 본사"; break;
        case BuildingUse::CorporateFacility: name=L"기업 연구·관리동"; break;
        default: name=district==DistrictKind::Wealthy?L"고급 주상복합":L"노후 다세대 건물"; break;
        }
        const float w=10+float(hash%3),d=10+float((hash>>4)%3);
        float height=district==DistrictKind::Wealthy?12+float((hash>>8)%7):
            district==DistrictKind::Slum?3+float((hash>>8)%4):9+float((hash>>8)%5);
        if(use==BuildingUse::Park) height=0;
        // Include rooftop decorations when establishing the skyline maximum.
        if(use==BuildingUse::Headquarters) headquarters=id;
        else highestRoof=Max(highestRoof,height+3.1f);
        city.buildings.push_back({id,use,centers[x],centers[z],w,d,height,int((hash>>12)%4),name,district});
    }
    if(headquarters>=0) city.buildings[headquarters].height=highestRoof+8;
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
    if(id<0 || id>=static_cast<int>(city.buildings.size()) || !HasInterior(city.buildings[id].use)) return;
    city.interiorId=id; EnterMap(MapId::Interior,0,4);
}
void BuildCityExterior() {
    Add(0,-.22f,0,CityHalfSize*2,.4f,CityHalfSize*2,{.12f,.16f,.2f});
    // District surfaces are children of the same groups as their buildings.
    for(const auto& b:city.buildings) {
        Actor& district=GetScene().Geometry().EnsureChild("District"+std::to_string(static_cast<int>(b.district)),ActorKind::Group);
        const Color paving=b.district==DistrictKind::Wealthy?Color{.53f,.59f,.61f}:
            b.district==DistrictKind::Slum?Color{.12f,.13f,.145f}:Color{.3f,.35f,.39f};
        GetScene().AddBox({b.x,-.015f,b.z,20,.02f,20,paving,false,false},&district);
    }
    auto road=[&](float x,float z,float w,float d,bool alley,bool horizontal) {
        const DistrictKind kind=DistrictAt(x,z);
        Actor& district=GetScene().Geometry().EnsureChild("District"+std::to_string(static_cast<int>(kind)),ActorKind::Group);
        const bool poor=kind==DistrictKind::Slum;
        const Color asphalt=poor?Color{.065f,.065f,.075f}:Color{.23f,.28f,.32f};
        GetScene().AddBox({x,.005f,z,w,.02f,d,asphalt,false,false},&district);
        if(!alley && !poor)
            GetScene().AddBox({x,.025f,z,horizontal?1.4f:.1f,.02f,horizontal?.1f:1.4f,{.68f,.72f,.7f},false,false},&district);
        if(poor)
            GetScene().AddBox({x+.4f,.023f,z+.2f,1.3f,.015f,.45f,{.1f,.085f,.075f},false,false},&district);
    };
    const float streets[]={-23,0,23};
    for(float lane:streets) for(int offset=-46;offset<=46;offset+=4) {
        const float width=lane==0?10.f:6.f;
        road(lane,float(offset),width,4,false,false);
        road(float(offset),lane,4,width,false,true);
    }
    // Narrow outer service lanes connect to the main streets, outside all footprints.
    for(int offset=-42;offset<=42;offset+=4) for(int side=-1;side<=1;side+=2) {
        if(DistrictAt(side*43.f,float(offset))==DistrictKind::Slum)
            road(side*43.f,float(offset),2.4f,4,true,false);
        if(DistrictAt(float(offset),side*43.f)==DistrictKind::Slum)
            road(float(offset),side*43.f,4,2.4f,true,true);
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
        const int district=i%4;
        const float halfLength=district<2?35.f:17.f;
        const float t=std::fmod(clockTime*ResidentSpeed+(h%140),halfLength*4);
        const float position=t<halfLength*2?-halfLength+t:halfLength*3-t;
        const float outerLane=(city.wealthyNorth?-43.f:43.f)*(district==0?1.f:-1.f);
        CitizenRole role=CitizenRole::Civilian;
        if(city.site.corporation==Corporation::Military && i%4!=0) role=CitizenRole::Soldier;
        if(city.site.corporation==Corporation::Electronics && i%4!=0) role=CitizenRole::Robot;
        if(city.site.corporation==Corporation::Logistics && i%3==0) role=CitizenRole::Robot;
        if(district==2) role=CitizenRole::Soldier;
        people.push_back({district<2?position:district==2?-3.f:3.f,
            district<2?outerLane:position,
            district<2?(t<halfLength*2?90.f:-90.f):(t<halfLength*2?0.f:180.f),role});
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
