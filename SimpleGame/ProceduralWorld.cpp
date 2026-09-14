#include "stdafx.h"
#include <windows.h>
#include "TutorialGame.h"
#include "ProceduralWorld.h"
#include <map>
#include <set>
#include <fstream>
#include <cmath>
#include <cstdio>

namespace Tutorial {
namespace {
constexpr int ChunkTiles=8;
constexpr int TileSize=4;
constexpr int ChunkSize=ChunkTiles*TileSize;
constexpr int RegionTiles=32;
constexpr int MaxChunk=1023;
constexpr std::uint32_t DefaultSeed=0x0914CAFEu;
using Coord=std::pair<int,int>;
enum class Tile { Road,Sand,Ash,Scrap,City,Camp };
struct Chunk { std::vector<Box> geometry; std::vector<WorldSite> sites; };
std::map<Coord,Chunk> chunks;
std::set<Coord> explored,scouted;
std::vector<WorldSite> sites;
std::vector<std::wstring> description;
std::uint32_t seed=DefaultSeed;
int centerX=100000,centerZ=100000,activeRadius=0;
bool initialized=false,dirty=false,saveError=false,loadError=false;
std::wstring savePath;
const CorporationProfile profiles[]={
    {L"아이언실드 군수",L"군인·경비·군용 드론",L"군수품 회수, 호송, 탈영병 추적",.43f,.46f,.5f},
    {L"바이오넥스 의료",L"시민·연구원·환자",L"실험체 납치, 미허가 실험, 인신매매 조사, 약물 탈취, 인질 구조",.3f,.88f,.72f},
    {L"신테크 전자",L"로봇·정비사·기술자",L"기밀 칩 회수, 로봇 탈취, 통신 복구",.2f,.64f,1.f},
    {L"헬리온 에너지",L"설비 노동자·보안 인력",L"연료 운송, 시설 사보타주, 누출 조사",1.f,.62f,.13f},
    {L"벡터 물류",L"운송업자·화물 로봇",L"호송, 밀수, 도난 화물 회수",.95f,.46f,.19f},
    {L"그린셀 식량",L"배양 기술자·이주 노동자",L"종자 회수, 식량 탈취, 오염 조사",.55f,.75f,.24f},
    {L"오르비스 금융",L"관리직·채권 추심원",L"채무자 추적, 자산 회수, 내부고발자 보호",.72f,.62f,.92f},
    {L"미라지 미디어",L"공연자·광고 드론·관광객",L"기억 기록 회수, 인물 호위, 방송 교란",1.f,.24f,.63f}
};
std::uint32_t Hash(int x,int z,std::uint32_t salt=0) {
    std::uint32_t h=seed^salt^(static_cast<std::uint32_t>(x)*0x9e3779b9u)^(static_cast<std::uint32_t>(z)*0x85ebca6bu);
    h^=h>>16; h*=0x7feb352du; h^=h>>15; h*=0x846ca68bu; return h^(h>>16);
}
// Explicit floor division: negative coordinates must not alias the origin region.
int FloorDiv(int n,int d) { int q=n/d,r=n%d; return q-(r<0?1:0); }
int Mod(int n,int d) { return n-FloorDiv(n,d)*d; }
bool IsCityRegion(int x,int z) { return (x==0 && z==0) || Hash(x,z,11)%3==0; }
WorldSite City(int x,int z) {
    auto h=Hash(x,z,47);
    return {x,z,WorldSiteKind::City,float(x*RegionTiles*TileSize+16),float(z*RegionTiles*TileSize+16),h,static_cast<Corporation>(h%8)};
}
void BoxIn(Chunk& chunk,float x,float y,float z,float w,float h,float d,Color c,bool solid=false,bool glow=false) {
    chunk.geometry.push_back({x,y,z,w,h,d,c,solid,glow});
}
Chunk Generate(int chunkX,int chunkZ) {
    Chunk chunk;
    int rx=FloorDiv(chunkX,4),rz=FloorDiv(chunkZ,4);
    bool city=Mod(chunkX,4)==0 && Mod(chunkZ,4)==0 && IsCityRegion(rx,rz);
    bool camp=!city && Mod(chunkX,4)!=0 && Mod(chunkZ,4)!=0 &&
        ((chunkX==1 && chunkZ==1) || Hash(chunkX,chunkZ,73)%11==0);
    for(int z=0;z<ChunkTiles;++z) for(int x=0;x<ChunkTiles;++x) {
        int tx=chunkX*ChunkTiles+x,tz=chunkZ*ChunkTiles+z;
        auto h=Hash(tx,tz,3);
        bool road=Mod(tx,RegionTiles)<2 || Mod(tz,RegionTiles)<2;
        Tile tile=road?Tile::Road:city && x>=2 && x<=6 && z>=2 && z<=6?Tile::City:
            camp && x>=2 && x<=5 && z>=2 && z<=5?Tile::Camp:
            Hash(FloorDiv(tx,5),FloorDiv(tz,5),5)%3==0?Tile::Ash:
            Hash(FloorDiv(tx,5),FloorDiv(tz,5),5)%3==1?Tile::Sand:Tile::Scrap;
        Color color;
        switch(tile) {
        case Tile::Road: color={.19f,.23f,.27f}; break;
        case Tile::City: color={.14f,.2f,.25f}; break;
        case Tile::Camp: color={.31f,.16f,.11f}; break;
        case Tile::Ash: color={.14f,.16f,.18f}; break;
        case Tile::Sand: color={.29f,.23f,.16f}; break;
        default: color={.21f,.24f,.2f}; break;
        }
        float variation=.88f+(h%17)*.015f;
        color.r*=variation; color.g*=variation; color.b*=variation;
        float wx=float(tx*TileSize+2),wz=float(tz*TileSize+2);
        BoxIn(chunk,wx,-.18f,wz,4,.3f,4,color);
        if(road && h%2==0) {
            bool horizontal=Mod(tz,RegionTiles)<2;
            BoxIn(chunk,wx,.005f,wz,horizontal?1.8f:.08f,.02f,horizontal?.08f:1.8f,Gold,false,true);
        }
        if(tile==Tile::Sand || tile==Tile::Ash || tile==Tile::Scrap) {
            if(h%9==0) {
                float height=.25f+(h%7)*.13f;
                BoxIn(chunk,wx,.5f*height,wz,.7f+(h%4)*.2f,height,.8f,{color.r*.7f,color.g*.7f,color.b*.7f},true);
            }
        }
    }
    if(city) {
        WorldSite site=City(rx,rz); chunk.sites.push_back(site);
        const auto& p=profiles[static_cast<int>(site.corporation)]; Color tint={p.r,p.g,p.b};
        // A world-scale settlement landmark. Interior generation is a separate next phase.
        for(int i=0;i<4;++i) {
            float bx=site.x-4+i*4, bz=site.z+2+(i%2)*4, height=2+(site.seed>>(i*3))%5;
            BoxIn(chunk,bx,height*.5f,bz,3,height,4,Wall,true);
            BoxIn(chunk,bx,height+.1f,bz,3.1f,.15f,4.1f,tint,false,true);
        }
        // Gate stands on the southern road, with an unobstructed return position.
        BoxIn(chunk,site.x-2,1.2f,site.z-10,.2f,2.4f,.2f,tint);
        BoxIn(chunk,site.x+2,1.2f,site.z-10,.2f,2.4f,.2f,tint);
    }
    if(camp) {
        WorldSite site={chunkX,chunkZ,WorldSiteKind::OutlawCamp,float(chunkX*ChunkSize+16),float(chunkZ*ChunkSize+16),Hash(chunkX,chunkZ,79),Corporation::Military};
        chunk.sites.push_back(site);
        BoxIn(chunk,site.x-3,.7f,site.z,3,1.4f,3,{.29f,.16f,.1f},true);
        BoxIn(chunk,site.x+3,.55f,site.z+2,2.5f,1.1f,3,{.18f,.24f,.17f},true);
        BoxIn(chunk,site.x,.22f,site.z,.65f,.44f,.65f,{1,.25f,.06f},false,true);
        // Two stationary outlaw silhouettes, distinct from the city civilians.
        for(int i=0;i<2;++i) {
            float nx=site.x-1+i*2,nz=site.z-2;
            BoxIn(chunk,nx,.55f,nz,.45f,1.1f,.4f,{.32f,.07f,.055f},true);
            BoxIn(chunk,nx,1.25f,nz,.32f,.3f,.32f,{.16f,.14f,.12f});
            BoxIn(chunk,nx,1.3f,nz+.17f,.25f,.07f,.03f,Pink,false,true);
        }
    }
    return chunk;
}
void Load() {
    wchar_t module[32768]; DWORD n=GetModuleFileNameW(nullptr,module,32768);
    if(n==0 || n>=32768) { saveError=true; return; }
    std::wstring directory(module,n); directory=directory.substr(0,directory.find_last_of(L"\\/"))+L"\\Saves";
    if(!CreateDirectoryW(directory.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS) { saveError=true; return; }
    savePath=directory+L"\\world-v1.txt";
    if(GetFileAttributesW(savePath.c_str())==INVALID_FILE_ATTRIBUTES) { dirty=true; return; }
    std::ifstream input(savePath.c_str());
    std::string magic; int version=0; std::uint32_t storedSeed=0;
    if(!(input>>magic>>version>>storedSeed) || magic!="DISTRICT_WORLD" || version!=1) { loadError=true; return; }
    std::set<Coord> newExplored,newScouted; char kind; int x,z;
    while(input>>kind) {
        if(!(input>>x>>z) || std::abs(x)>MaxChunk || std::abs(z)>MaxChunk || (kind!='E' && kind!='S')) { loadError=true; return; }
        (kind=='E'?newExplored:newScouted).insert({x,z});
    }
    if(!input.eof()) { loadError=true; return; }
    seed=storedSeed; explored=std::move(newExplored); scouted=std::move(newScouted);
}
}
const CorporationProfile& Profile(Corporation corporation) { return profiles[static_cast<int>(corporation)]; }
void InitializeWorld() { if(initialized) return; initialized=true; Load(); }
void SaveWorld() {
    if(!initialized || !dirty || savePath.empty() || loadError) return;
    std::wstring temporary=savePath+L".tmp";
    {
        std::ofstream out(temporary.c_str(),std::ios::trunc);
        out<<"DISTRICT_WORLD 1 "<<seed<<'\n';
        for(const auto& p:explored) out<<"E "<<p.first<<' '<<p.second<<'\n';
        for(const auto& p:scouted) out<<"S "<<p.first<<' '<<p.second<<'\n';
        out.flush(); if(!out) { saveError=true; return; }
    }
    if(!MoveFileExW(temporary.c_str(),savePath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) { saveError=true; return; }
    dirty=false; saveError=false;
}
void RefreshWorld(bool force) {
    InitializeWorld();
    int x=int(std::floor(px/ChunkSize)),z=int(std::floor(pz/ChunkSize));
    int radius=int(std::ceil((13*(1+float(width)/Max(1,float(height))))/ChunkSize))+1;
    radius=static_cast<int>(Clamp(float(radius),2,4));
    if(!force && x==centerX && z==centerZ && radius==activeRadius) return;
    centerX=x; centerZ=z; activeRadius=radius;
    for(auto it=chunks.begin();it!=chunks.end();) {
        if(std::abs(it->first.first-x)>radius || std::abs(it->first.second-z)>radius) it=chunks.erase(it); else ++it;
    }
    for(int dz=-radius;dz<=radius;++dz) for(int dx=-radius;dx<=radius;++dx) {
        Coord key={x+dx,z+dz};
        if(std::abs(key.first)>MaxChunk || std::abs(key.second)>MaxChunk) continue;
        if(chunks.find(key)==chunks.end()) chunks.emplace(key,Generate(key.first,key.second));
    }
    if(explored.insert({x,z}).second) dirty=true;
    scene.clear(); portals.clear(); sites.clear();
    for(const auto& pair:chunks) {
        scene.insert(scene.end(),pair.second.geometry.begin(),pair.second.geometry.end());
        sites.insert(sites.end(),pair.second.sites.begin(),pair.second.sites.end());
    }
    portals.push_back({L"제9도시로 들어가기",16,6,MapId::City,14,5});
    SaveWorld();
}
void LeaveWorld() { SaveWorld(); chunks.clear(); sites.clear(); centerX=centerZ=100000; }
const std::vector<WorldSite>& ActiveWorldSites() { return sites; }
int NearbyWorldSite() {
    int result=-1; float best=2.5f;
    for(size_t i=0;i<sites.size();++i) {
        const auto& s=sites[i];
        if(s.kind==WorldSiteKind::City && s.cellX==0 && s.cellZ==0) continue;
        float distance=Dist(px,pz,s.x,s.kind==WorldSiteKind::City?s.z-10:s.z-4);
        if(distance<best) { best=distance; result=int(i); }
    }
    return result;
}
void InspectWorldSite() {
    int index=NearbyWorldSite(); if(index<0) return;
    const auto& s=sites[index]; description.clear();
    if(s.kind==WorldSiteKind::City) {
        const auto& p=Profile(s.corporation);
        description={std::wstring(L"도시 (")+std::to_wstring(s.cellX)+L", "+std::to_wstring(s.cellZ)+L") / "+p.name,
            std::wstring(L"주민 구상: ")+p.inhabitants,std::wstring(L"의뢰 구상: ")+p.contracts,
            L"도시 시드 "+std::to_wstring(s.seed)+L" / 내부 생성은 다음 단계입니다.",L"[E] 닫기"};
    } else {
        bool first=scouted.insert({s.cellX,s.cellZ}).second;
        if(first) { dirty=true; SaveWorld(); }
        description={first?L"무법자 야영지 발견":L"정찰했던 무법자 야영지",L"무장한 무법자들이 길 주변을 감시하고 있습니다.",
            L"정찰 기록을 남겼습니다. 우회할 수 있습니다.",L"이번 단계는 조우 표시만 구현하며 전투·추격은 아직 없습니다.",L"[E] 닫기"};
    }
    dialog=Dialog::WorldSite;
}
const std::vector<std::wstring>& WorldSiteDescription() { return description; }
std::wstring WorldStatus() {
    if(loadError) return L"월드 기록 형식 오류: 기존 파일을 보존하고 임시 월드로 진행합니다";
    if(saveError) return L"월드 탐색 기록 저장 실패: 실행 폴더의 쓰기 권한을 확인하세요";
    for(const auto& s:sites) if(s.kind==WorldSiteKind::OutlawCamp && Dist(px,pz,s.x,s.z)<18)
        return L"주의: 근처에 무법자 군집이 있습니다";
    return L"시드 "+std::to_wstring(seed)+L" / 탐색 청크 "+std::to_wstring(explored.size())+L" / 도로를 따라 도시를 찾으세요";
}
bool WorldQuestMarker(float& x,float& z) { x=16; z=6; return true; }
}
