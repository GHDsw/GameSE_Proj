#include "stdafx.h"
#include "TutorialGame.h"
#include "CityGenerator.h"

namespace Tutorial {
MapId currentMap=MapId::Interior;
std::vector<Portal> portals;
namespace {
const MapInfo maps[]={
    {MapId::World,MapId::None,MapLayer::World,L"월드",-32700,32700,-32700,32700,13,true},
    {MapId::City,MapId::World,MapLayer::City,L"기업 도시",-47,47,-47,47,17,true},
    {MapId::Interior,MapId::City,MapLayer::Interior,L"건물 내부",-6.7f,6.7f,-5.7f,5.7f,7,false}
};
}
const MapInfo& GetMapInfo(MapId id) {
    for(const auto& map:maps) if(map.id==id) return map;
    return maps[0];
}
std::wstring MapPath() {
    if(currentMap==MapId::World) return L"월드";
    std::wstring path=L"월드 > "+CurrentCity().name;
    if(currentMap==MapId::City) path+=L" > "+std::wstring(DistrictName(DistrictAt(PlayerX(),PlayerZ())));
    if(currentMap==MapId::Interior) path+=L" > "+CityInteriorName();
    return path;
}
void BuildLevel() {
    GetScene().ClearGeometry(); portals.clear();
    switch(currentMap) {
    case MapId::Interior: BuildCityInterior(); break;
    case MapId::City: BuildCityExterior(); break;
    default: RefreshWorld(true); break;
    }
}
void EnterMap(MapId id,float x,float z) {
    if(currentMap==MapId::World && id!=MapId::World) LeaveWorld();
    currentMap=id;
    PlayerX()=cx=x; PlayerZ()=cz=z; walk=0; dialog=Dialog::None;
    BuildLevel();
    SyncSceneActors();
    // Keep interaction latched until release to prevent repeated transitions.
    keys['w']=keys['a']=keys['s']=keys['d']=false;
}
void ResetMaps() { ResetCity(); EnterMap(MapId::Interior,0,4); }
int NearbyPortal() {
    int result=-1; float best=1.65f;
    for(size_t i=0;i<portals.size();++i) {
        if(portals[i].actor && portals[i].actorLifetime.expired()) continue;
        const auto position=portals[i].actor?portals[i].actor->WorldTransform():Transform{};
        const float x=portals[i].actor?position.x:portals[i].x;
        const float z=portals[i].actor?position.z:portals[i].z;
        if(portals[i].actor && !portals[i].actor->IsActive()) continue;
        float distance=Dist(PlayerX(),PlayerZ(),x,z);
        if(distance<best && Visible(x,z)) { best=distance; result=int(i); }
    }
    return result;
}
bool QuestMarker(float& x,float& z) {
    if(stage==Stage::Done) return false;
    return currentMap==MapId::World?ContractWorldGoal(x,z):CityQuestMarker(x,z);
}
}
