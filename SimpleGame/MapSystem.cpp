#include "stdafx.h"
#include "TutorialGame.h"
#include "MapSystem.h"
#include <cmath>
#include <algorithm>
namespace Tutorial {
MapId currentMap=MapId::Apartment;
std::vector<Portal> portals;
namespace {
const MapInfo maps[]={
    {MapId::World,MapId::None,MapLayer::World,L"월드", -18,18,-12,12,13,true},
    {MapId::City,MapId::World,MapLayer::City,L"제9도시", -2.7f,16.7f,-6.7f,6.7f,9.2f,true},
    {MapId::Apartment,MapId::City,MapLayer::Interior,L"아파트 09호", -14.7f,-7.3f,-3.2f,3.2f,5.5f,false},
    {MapId::Workshop,MapId::City,MapLayer::Interior,L"임플란트 수리점",8.7f,15.3f,-3.2f,3.2f,5.5f,false}
};
void Add(float x,float y,float z,float w,float h,float d,Color c,bool solid=true,bool glow=false)
{ scene.push_back({x,y,z,w,h,d,c,solid,glow}); }
// Background silhouettes share a footprint but vary in height, setback and facade.
void Building(float x,float z,float w,float d,float h,int style,bool solid=false) {
    Color facade=style==0?Color{.15f,.19f,.24f}:style==1?Color{.21f,.17f,.22f}:Color{.1f,.2f,.23f};
    Add(x,h*.5f,z,w,h,d,facade,solid);
    Add(x,h+.12f,z,w+.35f,.24f,d+.35f,{.27f,.29f,.32f},false);
    if(style==0) {
        Add(x+.4f,h+1.15f,z,w*.55f,2.1f,d*.65f,Wall,false);
        Add(x,h+2.9f,z,.07f,1.8f,.07f,Gold,false,true);
    } else if(style==1) {
        for(int k=0;k<int(h/1.6f);++k) {
            Add(x,k*1.6f+1.2f,z+d*.5f+.32f,w+.25f,.18f,.85f,{.28f,.23f,.27f},false);
            Add(x,k*1.6f+1.55f,z+d*.5f+.7f,w,.08f,.05f,Pink,false,true);
        }
    } else {
        Add(x,h+.6f,z,w*.7f,1.2f,d*.6f,{.2f,.26f,.3f},false);
        Add(x-w*.4f,h*.5f,z+d*.5f+.04f,.12f,h,.06f,Cyan,false,true);
    }
    for(int floor=0;floor<int(h/1.3f);++floor)
        for(int col=0;col<3;++col) {
            Color light=(floor+col+style)%3?Color{.19f,.45f,.53f}:Gold;
            Add(x+(col-1)*w*.27f,1+floor*1.3f,z+d*.5f+.015f,w*.19f,.55f,.035f,light,false,true);
        }
    // Visible side windows establish volume instead of a flat facade.
    for(int floor=0;floor<int(h/1.5f);++floor)
        Add(x+w*.5f+.02f,1+floor*1.5f,z,.035f,.5f,d*.5f,{.17f,.35f,.44f},false,true);
}

void BuildApartment() {
    // Open-front dollhouse: front walls are low to keep the player visible.
    Add(-11,-.18f,0,8,.3f,7,{.16f,.19f,.24f},false);
    Add(-15,1.35f,0,.2f,2.7f,7,Wall);
    Add(-11,1.35f,-3.5f,8,2.7f,.2f,Wall);
    Add(-11,.3f,3.5f,8,.6f,.2f,Wall);
    Add(-7,1.2f,-2.25f,.2f,2.4f,2.5f,Wall);
    Add(-7,.4f,2.25f,.2f,.8f,2.5f,Wall);
    Add(-13.5f,.35f,-2,1.6f,.7f,2.3f,{.12f,.19f,.3f});
    Add(-13.5f,.76f,-2,1.5f,.14f,2.15f,{.35f,.34f,.4f},false);
    Add(-13.5f,.87f,-2.7f,1.25f,.12f,.5f,{.55f,.54f,.52f},false);
    Add(-10,.5f,-2.6f,2,.95f,.9f,{.26f,.21f,.22f});
    Add(-10,1.2f,-2.7f,.9f,.5f,.12f,Cyan,false,true);
    Add(-8.1f,1,2.3f,.9f,2,.85f,{.23f,.3f,.32f});
    Add(-14.8f,1.7f,1,.04f,1.15f,1.7f,Pink,false,true);
    Add(-10.8f,.02f,.6f,1.7f,.02f,1.1f,{.3f,.16f,.22f},false);

    portals.push_back({L"제9도시로 나가기",-7.5f,0,MapId::City,-1,3});
}
void BuildCity() {
    Add(7,-.2f,0,20,.35f,14,{.065f,.09f,.14f},false);
    Add(7,1.3f,-7,20,2.6f,.3f,Wall);
    Add(17,.45f,0,.3f,.9f,14,Wall);
    Add(7,.3f,7,20,.6f,.3f,Wall);
    Add(-3,.5f,-4,.2f,1,6,Wall);
    Add(-3,.35f,4,.2f,.7f,6,Wall);
    Add(0,.5f,-.8f,1.6f,1,.7f,{.24f,.12f,.24f});
    Add(0,2.4f,-1,2.8f,.6f,.18f,Pink,false,true);
    Add(4,1,-5.8f,1.3f,2,.7f,{.32f,.1f,.19f});
    Add(4,1.2f,-5.39f,.9f,.9f,.04f,Cyan,false,true);
    Building(-.5f,-10.3f,3.5f,4,6,0);
    Building(3.7f,-10.4f,3.8f,4,8.5f,1);
    Building(8.3f,-10.7f,4.6f,4,11,2);
    Building(13.6f,-10.3f,3.7f,4,5.6f,0);
    Add(4,2.3f,-5.7f,1.6f,.18f,1.1f,Pink,false,true);
    for(int i=0;i<8;++i) {
        Add(-1+i*2.3f,.01f,4.7f,.7f,.018f,1.3f,{.1f,.13f,.18f},false);
        Add(-1+i*2.3f,.015f,5.8f,.8f,.02f,.06f,{.26f,.31f,.35f},false);
    }
    Add(8,4.8f,-7.3f,4.5f,1.3f,.12f,{.5f,.8f,.85f},false,true);
    for(int i=0;i<7;++i) Add(1+i*2.f,.015f,3.2f,.65f,.025f,.08f,Gold,false,true);
    Add(6,.3f,-5,1,.6f,1,{.21f,.24f,.2f});
    Add(7.2f,.23f,-5.3f,.7f,.46f,.7f,{.28f,.18f,.14f});
    // Exterior shells replace the interiors; their local contents live in child maps.
    Add(-1,1.8f,5.7f,3,3.6f,1.5f,Wall);
    Add(-1,1,4.91f,1.2f,2,.05f,Pink,false,true);
    Add(12,1.8f,-1.8f,6,3.6f,2,Wall);
    Add(12,1,-.75f,1.2f,2,.06f,Cyan,false,true);
    portals.push_back({L"아파트 09호로 들어가기",-1,4,MapId::Apartment,-8.5f,0});
    portals.push_back({L"임플란트 수리점으로 들어가기",12,.6f,MapId::Workshop,12,1.7f});
    portals.push_back({L"월드로 나가기",15,5,MapId::World,-7,0});
}
void BuildWorkshop() {
    Add(12,-.18f,0,7,.3f,7,{.13f,.18f,.23f},false);
    Add(12,1.5f,-3.5f,7,3,.2f,Wall);
    Add(8.5f,1.3f,0,.2f,2.6f,7,Wall);
    Add(15.5f,.35f,0,.2f,.7f,7,Wall);
    Add(10,.35f,3.5f,3,.7f,.2f,Wall);
    Add(14.3f,.35f,3.5f,2.4f,.7f,.2f,Wall);
    Add(12,.45f,-1.8f,3,.9f,.8f,{.27f,.27f,.3f});
    Add(12,2,-3.35f,3,.18f,.06f,Cyan,false,true);
    Add(9.3f,.8f,-2.2f,.8f,1.6f,1,{.3f,.25f,.18f});
    Add(14.6f,1,-2.3f,.8f,2,1,{.15f,.3f,.32f});
    portals.push_back({L"제9도시로 나가기",12,2.8f,MapId::City,12,1.8f});
}
void BuildWorld() {
    Add(0,-.2f,0,38,.35f,26,{.065f,.09f,.13f},false);
    Add(0,.005f,0,34,.025f,3,{.2f,.23f,.25f},false);
    for(int i=-16;i<=16;i+=2) Add(float(i),.03f,0,.7f,.02f,.08f,Gold,false,true);
    Building(-10,-7,5,4,7,2,true); Building(-4,-7,4,4,5,0,true);
    Add(-8,2,-2,.3f,4,.3f,Wall);
    Add(-8,2,2,.3f,4,.3f,Wall);
    Add(-8,4,0,.3f,.3f,4,Cyan,false,true);
    // Sparse outer-world landmarks, leaving the road and spawn unobstructed.
    Add(8,1.2f,5,4,2.4f,3,{.25f,.19f,.15f});
    Add(12,.5f,-5,3,1,2,{.2f,.24f,.18f});
    portals.push_back({L"제9도시로 들어가기",-8,0,MapId::City,14,5});
}
}
const MapInfo& GetMapInfo(MapId id) {
    for(const auto& map:maps) if(map.id==id) return map;
    return maps[0];
}
std::wstring MapPath() {
    std::wstring path=GetMapInfo(currentMap).name;
    for(MapId id=GetMapInfo(currentMap).parent;id!=MapId::None;id=GetMapInfo(id).parent)
        path=std::wstring(GetMapInfo(id).name)+L" > "+path;
    return path;
}
void BuildLevel() {
    scene.clear(); portals.clear();
    switch(currentMap) {
    case MapId::Apartment: BuildApartment(); break;
    case MapId::Workshop: BuildWorkshop(); break;
    case MapId::City: BuildCity(); break;
    default: BuildWorld(); break;
    }
}
void EnterMap(MapId id,float x,float z) {
    currentMap=id; BuildLevel();
    px=cx=x; pz=cz=z; walk=0; dialog=Dialog::None;
    // Keep the E key latched until release, avoiding repeated transitions on held input.
    keys['w']=keys['a']=keys['s']=keys['d']=false;
}
void ResetMaps() { EnterMap(MapId::Apartment,-12,0); }
int NearbyPortal() {
    int result=-1; float best=1.65f;
    for(size_t i=0;i<portals.size();++i) {
        float d=Dist(px,pz,portals[i].x,portals[i].z);
        if(d<best && Visible(portals[i].x,portals[i].z)) { best=d; result=int(i); }
    }
    return result;
}
bool QuestMarker(float& x,float& z) {
    if(stage==Stage::Done) return false;
    MapId target=stage==Stage::Module?MapId::Workshop:MapId::City;
    if(currentMap==target) {
        x=target==MapId::Workshop?12.f:0.f; z=target==MapId::Workshop?0.f:1.f; return true;
    }
    // If the objective is a descendant, enter its first child; otherwise leave to parent.
    MapId next=GetMapInfo(currentMap).parent;
    for(MapId node=target;node!=MapId::None;node=GetMapInfo(node).parent)
        if(GetMapInfo(node).parent==currentMap) { next=node; break; }
    for(const auto& portal:portals) if(portal.destination==next) { x=portal.x; z=portal.z; return true; }
    return false;
}
}
