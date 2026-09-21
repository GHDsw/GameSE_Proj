#pragma once
#include <string>
#include <vector>
#include <memory>

namespace Tutorial {
class Actor;
enum class MapId { None=-1,World,City,Interior };
enum class MapLayer { World,City,Interior };
struct MapInfo {
    MapId id,parent;
    MapLayer layer;
    const wchar_t* name;
    float minX,maxX,minZ,maxZ,cameraSpan;
    bool rain;
};
struct Portal {
    std::wstring label;
    float x,z;
    MapId destination;
    float arrivalX,arrivalZ;
    int buildingId=-1;
    Actor* actor=nullptr; // Owned by the active scene, rebuilt together with portals.
    std::weak_ptr<int> actorLifetime;
};
extern MapId currentMap;
extern std::vector<Portal> portals;
const MapInfo& GetMapInfo(MapId id);
std::wstring MapPath();
void EnterMap(MapId id,float x,float z);
void ResetMaps();
int NearbyPortal();
bool QuestMarker(float& x,float& z);
}
