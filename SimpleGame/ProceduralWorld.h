#pragma once
#include <string>
#include <vector>
#include <cstdint>
namespace Tutorial {
enum class WorldSiteKind { City,OutlawCamp };
enum class Corporation { Military,Medical,Electronics,Energy,Logistics,Agriculture,Finance,Entertainment };
struct WorldSite {
    int cellX,cellZ;
    WorldSiteKind kind;
    float x,z;
    std::uint32_t seed;
    Corporation corporation;
};
struct CorporationProfile {
    const wchar_t* name;
    const wchar_t* inhabitants;
    const wchar_t* contracts;
    float r,g,b;
};
const CorporationProfile& Profile(Corporation corporation);
void InitializeWorld();
WorldSite GetCitySite(int cellX,int cellZ);
void RefreshWorld(bool force=false);
void LeaveWorld();
void SaveWorld();
const std::vector<WorldSite>& ActiveWorldSites();
int NearbyWorldSite();
void InspectWorldSite();
const std::vector<std::wstring>& WorldSiteDescription();
std::wstring WorldStatus();
bool WorldQuestMarker(float& x,float& z);
}
