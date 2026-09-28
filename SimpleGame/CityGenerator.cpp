#include "stdafx.h"
#include "CityGenerator.h"
#include <algorithm>
#include <cmath>

namespace Tutorial {
namespace {
constexpr float CityHalfSize=100;
constexpr float BlockSize=32;
constexpr float CityGateZ=97;
constexpr float ResidentSpeed=.65f;
CityState city;
WorldSite contractCity={};
int issuingOffice=-1;
bool contractBound=false;
std::vector<std::wstring> serviceText;
Actor* placementParent=nullptr;
Actor& DistrictActor(DistrictKind district) {
    Actor& geometry=GetScene().Geometry();
    if(district==DistrictKind::Corporate)
        return DistrictActor(DistrictKind::Wealthy).EnsureChild("CorporateEnclave",ActorKind::Group);
    return geometry.EnsureChild("District"+std::to_string(static_cast<int>(district)),ActorKind::Group);
}
class BuildingPlacement {
public:
    explicit BuildingPlacement(const CityBuilding& building):previous_(placementParent) {
        Actor& block=DistrictActor(building.district).EnsureChild("Block"+std::to_string(building.blockId),ActorKind::Group);
        Actor& root=block.AddChild("Building"+std::to_string(building.id));
        root.local.x=building.x;
        root.local.z=building.z;
        placementParent=&root.AddChild("Structure",building.use==BuildingUse::Park?ActorKind::Group:ActorKind::Building);
        placementParent->width=building.width;
        placementParent->depth=building.depth;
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
    if(placementParent) {
        const auto origin=placementParent->WorldTransform();
        x-=origin.x; z-=origin.z;
    }
    return GetScene().AddBox({x,y,z,w,h,d,color,solid,glow},placementParent);
}
int FindBuilding(BuildingUse use) {
    for(const auto& building:city.buildings) if(building.use==use) return building.id;
    return -1;
}
void Park(const CityBuilding& b) {
    const bool poor=b.district==DistrictKind::Slum;
    const float size=poor?6.f:b.width;
    Add(b.x,.08f,b.z,size,.12f,size,poor?Color{.19f,.27f,.19f}:Color{.23f,.48f,.31f});
    const float pathWidth=poor?1.2f:4.f;
    Add(b.x,.16f,b.z,pathWidth,.05f,size,{.5f,.55f,.51f});
    if(!poor) Add(b.x,.17f,b.z,size,.05f,pathWidth,{.68f,.73f,.68f});
    if(poor) for(int side=-1;side<=1;side+=2) {
        const float x=b.x+side*size*.3f;
        Add(x,.6f,b.z-1,.35f,1.2f,.35f,{.35f,.26f,.18f},true);
        Add(x,1.7f,b.z-1,1.4f,1.6f,1.4f,{.25f,.5f,.3f});
    }
    Add(b.x+size*.3f,.35f,b.z+(poor?1.3f:5.f),1.4f,.5f,.5f,{.52f,.48f,.36f},true);
    if(!poor) {
        for(int dx=-1;dx<=1;dx+=2) for(int dz=-1;dz<=1;dz+=2) {
            const float x=b.x+dx*8,z=b.z+dz*8;
            Add(x,.8f,z,.5f,1.6f,.5f,{.35f,.26f,.18f},true);
            Add(x,2.4f,z,3,2.5f,3,{.22f,.54f,.32f});
            Add(b.x+dx*5,.35f,b.z+dz*6,2.5f,.5f,.65f,{.64f,.65f,.52f},true);
        }
        Actor& sign=placementParent->AddChild("ParkSign",ActorKind::Label);
        sign.local.y=1.6f; sign.local.z=size*.5f;
        sign.text=L"주민 공원"; sign.color=Gold;
    }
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
    if(b.use!=BuildingUse::Scenery) {
        Actor& sign=placementParent->AddChild("BuildingSign",ActorKind::Label);
        sign.local.y=3; sign.local.z=b.depth*.5f+1;
        sign.text=std::wstring(DistrictName(b.district))+L" / "+b.name;
        sign.color=wealthy?Gold:accent;
    }
    if(HasInterior(b.use)) {
        Add(b.x,1.2f,b.z+b.depth*.5f+.1f,1.5f,2.3f,.12f,{.08f,.12f,.16f});
        Add(b.x,2.55f,b.z+b.depth*.5f+.5f,3,.15f,1.1f,accent,false,true);
        portals.push_back({b.name+L" 입장",b.DoorX(),b.DoorZ(),MapId::Interior,0,4,b.id});
        Actor& entrance=placementParent->Parent()->AddChild("Entrance");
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
    const float canonicalZ=city.wealthyNorth?z:-z;
    // Civic buildings straddle the border; corporate land is wholly inside the wealthy half.
    if(std::fabs(x)<32 && std::fabs(z)<32) return DistrictKind::Government;
    if(std::fabs(x)<32 && canonicalZ>-64 && canonicalZ<-32) return DistrictKind::Corporate;
    return canonicalZ<0?DistrictKind::Wealthy:DistrictKind::Slum;
}
void PrepareCity(const WorldSite& site) {
    city={}; city.site=site; city.interiorId=-1;
    city.wealthyNorth=(Mix(site.seed)&1u)==0;
    city.name=std::wstring(Profile(site.corporation).name)+L" / "+std::to_wstring(site.cellX)+L":"+std::to_wstring(site.cellZ);
    std::vector<int> wealthyLots,slumLots,corporateLots;
    // Six-by-six city blocks; each block is subdivided, not treated as one building.
    for(int row=0;row<6;++row) for(int col=0;col<6;++col) {
        const int blockId=row*6+col;
        const float x=-80+col*BlockSize,z=-80+row*BlockSize;
        const DistrictKind district=DistrictAt(x,z);
        city.blocks.push_back({blockId,x,z,district});
        const bool poor=district==DistrictKind::Slum;
        const int side=poor?3:2;
        for(int rz=0;rz<side;++rz) for(int rx=0;rx<side;++rx) {
            const int id=static_cast<int>(city.buildings.size());
            const unsigned hash=Mix(site.seed^unsigned(id*7919+17));
            const float spacing=poor?9.f:12.f;
            const float bx=x+(rx-(side-1)*.5f)*spacing;
            const float bz=z+(rz-(side-1)*.5f)*spacing;
            const float width=(poor?5.f:8.f)+float(hash%3)*.5f;
            const float depth=(poor?5.f:8.f)+float((hash>>4)%3)*.5f;
            const float height=poor?3+float((hash>>8)%5):10+float((hash>>8)%9);
            const BuildingUse use=district==DistrictKind::Government?BuildingUse::Government:
                district==DistrictKind::Corporate?BuildingUse::CorporateFacility:BuildingUse::Scenery;
            city.buildings.push_back({id,use,bx,bz,width,depth,height,int((hash>>12)%4),L"",district,blockId});
            if(district==DistrictKind::Wealthy) wealthyLots.push_back(id);
            if(district==DistrictKind::Slum) slumLots.push_back(id);
            if(district==DistrictKind::Corporate) corporateLots.push_back(id);
        }
    }
    // Both residential districts receive the same facility mix, regardless of their look.
    auto facilities=[&](std::vector<int>& lots,unsigned salt) {
        unsigned state=Mix(site.seed^salt);
        for(int i=static_cast<int>(lots.size())-1;i>0;--i) {
            state=Mix(state+unsigned(i)); std::swap(lots[i],lots[state%unsigned(i+1)]);
        }
        const BuildingUse required[]={BuildingUse::Hospital,BuildingUse::DepartmentStore,
            BuildingUse::ContractOffice,BuildingUse::ContractOffice,BuildingUse::Apartment,
            BuildingUse::Workshop,BuildingUse::Park};
        for(size_t i=0;i<sizeof(required)/sizeof(required[0]);++i) city.buildings[lots[i]].use=required[i];
    };
    facilities(wealthyLots,0xA11CEu); facilities(slumLots,0xB10Cu);
    // Reserve a complete wealthy block for the park; keep parcel IDs stable by
    // moving their uses onto vacant parcels before suppressing the other park lots.
    const int parkId=wealthyLots[6];
    auto& park=city.buildings[parkId];
    const auto& parkBlock=city.blocks[park.blockId];
    for(auto& b:city.buildings) {
        if(b.blockId!=park.blockId || b.id==parkId) continue;
        if(b.use!=BuildingUse::Scenery) {
            const auto vacant=std::find_if(city.buildings.begin(),city.buildings.end(),[&](const CityBuilding& candidate) {
                return candidate.district==DistrictKind::Wealthy && candidate.blockId!=park.blockId &&
                    !candidate.reserved && candidate.use==BuildingUse::Scenery;
            });
            if(vacant!=city.buildings.end()) vacant->use=b.use;
        }
        b.reserved=true;
        b.use=BuildingUse::Scenery;
    }
    park.x=parkBlock.x; park.z=parkBlock.z; park.width=park.depth=26;
    const int headquarters=corporateLots[Mix(site.seed)%corporateLots.size()];
    city.buildings[headquarters].use=BuildingUse::Headquarters;
    float highestRoof=0;
    int office=0;
    for(auto& b:city.buildings) {
        if(b.reserved) continue;
        const bool poor=b.district==DistrictKind::Slum;
        switch(b.use) {
        case BuildingUse::Hospital: b.name=poor?L"골목 의원":L"프리미엄 종합병원"; break;
        case BuildingUse::DepartmentStore: b.name=poor?L"재생장비 백화점":L"센트럴 백화점"; break;
        case BuildingUse::ContractOffice: b.name=L"의뢰소 "+std::to_wstring(++office); break;
        case BuildingUse::Apartment: b.name=poor?L"임대 주거동":L"고급 주거동"; break;
        case BuildingUse::Workshop: b.name=poor?L"뒷골목 공방":L"인증 정비공방"; break;
        case BuildingUse::Park: b.name=poor?L"동네 쉼터":L"주민 정원"; b.height=0; break;
        case BuildingUse::Government: b.name=L"경계 행정시설"; break;
        case BuildingUse::CorporateFacility: b.name=L"기업 업무동"; break;
        case BuildingUse::Headquarters: b.name=std::wstring(Profile(site.corporation).name)+L" 본사"; break;
        default: b.name=poor?L"노후 주상복합":L"고급 주상복합"; break;
        }
        if(b.id!=headquarters) highestRoof=Max(highestRoof,b.height+3.1f);
    }
    city.buildings[headquarters].height=highestRoof+8;
}
void OpenCity(const WorldSite& site) {
    const WorldSite copy=site; // Streaming teardown must not invalidate the source site.
    PrepareCity(copy); // Layout, facilities and style exist before entering the city map.
    EnterMap(MapId::City,0,CityGateZ-2);
}
void ResetCity() {
    contractBound=false; issuingOffice=-1;
    PrepareCity(GetCitySite(0,0));
    for(const auto& b:city.buildings)
        if(b.use==BuildingUse::Apartment && b.district==DistrictKind::Slum) { city.interiorId=b.id; break; }
}
void OpenBuilding(int id) {
    if(id<0 || id>=static_cast<int>(city.buildings.size()) || !HasInterior(city.buildings[id].use)) return;
    city.interiorId=id; EnterMap(MapId::Interior,0,4);
}
void BuildCityExterior() {
    Add(0,-.22f,0,CityHalfSize*2,.4f,CityHalfSize*2,{.12f,.16f,.2f});
    for(const auto& block:city.blocks) {
        Actor& owner=DistrictActor(block.district).EnsureChild("Block"+std::to_string(block.id),ActorKind::Group);
        const Color paving=block.district==DistrictKind::Slum?Color{.12f,.13f,.145f}:Color{.48f,.53f,.55f};
        GetScene().AddBox({block.x,-.015f,block.z,26,.02f,26,paving,false,false},&owner);
        // Internal lanes link every parcel to the surrounding city street network.
        const int count=block.district==DistrictKind::Slum?2:1;
        for(int lane=0;lane<count;++lane) {
            const float offset=count==1?0.f:(lane==0?-4.5f:4.5f);
            const float width=count==1?2.f:1.8f;
            const Color asphalt={.095f,.1f,.11f};
            GetScene().AddBox({block.x+offset,.008f,block.z,width,.025f,32,asphalt,false,false},&owner);
            GetScene().AddBox({block.x,.009f,block.z+offset,32,.025f,width,asphalt,false,false},&owner);
        }
    }
    for(int lane=-96;lane<=96;lane+=32) for(int offset=-98;offset<=98;offset+=4) {
        auto road=[&](float x,float z,bool horizontal) {
            const auto district=DistrictAt(x,z);
            const bool poor=district==DistrictKind::Slum;
            GetScene().AddBox({x,.006f,z,horizontal?4.f:6.f,.02f,horizontal?6.f:4.f,
                poor?Color{.065f,.065f,.075f}:Color{.23f,.28f,.32f},false,false},&DistrictActor(district));
        };
        road(float(lane),float(offset),false);
        road(float(offset),float(lane),true);
    }
    for(const auto& b:city.buildings) if(!b.reserved) Exterior(b);
    // Gate corridor is on the continuous central avenue, outside all building footprints.
    portals.push_back({L"월드로 나가기",0,CityGateZ,MapId::World,city.site.x,city.site.z-12});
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
        const float halfLength=district<2?88.f:25.f;
        const float t=std::fmod(clockTime*ResidentSpeed+(h%140),halfLength*4);
        const float position=t<halfLength*2?-halfLength+t:halfLength*3-t;
        const float outerLane=(city.wealthyNorth?-64.f:64.f)*(district==0?1.f:-1.f);
        CitizenRole role=CitizenRole::Civilian;
        if(city.site.corporation==Corporation::Military && i%4!=0) role=CitizenRole::Soldier;
        if(city.site.corporation==Corporation::Electronics && i%4!=0) role=CitizenRole::Robot;
        if(city.site.corporation==Corporation::Logistics && i%3==0) role=CitizenRole::Robot;
        if(district==2) role=CitizenRole::Soldier;
        people.push_back({district==2?0.f:position,
            district<2?outerLane:district==2?position:(city.wealthyNorth?-48.f:48.f),
            district==2?(t<halfLength*2?0.f:180.f):(t<halfLength*2?90.f:-90.f),role});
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
    } else if(!IsContractCity()) { x=0; z=CityGateZ; }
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
