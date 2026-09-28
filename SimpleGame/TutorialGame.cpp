#include "stdafx.h"
#include <windows.h>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "TutorialGame.h"
#include "ProceduralWorld.h"
#include "CityGenerator.h"
#include <algorithm>
#include <cmath>
#include <cctype>
namespace Tutorial {
bool keys[256]={};
int width=1280,height=800,lastTime=0,credits=200,reputation=0,relation=0;
float cx=-12,cz=0,elapsed=0,clockTime=0,walk=0;
bool doorOpen=false,hasModule=false,rewarded=false,moved=false;
Stage stage=Stage::Home;
Dialog dialog=Dialog::None;
Method method=Method::None;
float Min(float a,float b) { return a<b?a:b; }
float Max(float a,float b) { return a>b?a:b; }
float Clamp(float v,float a,float b) { return Max(a,Min(b,v)); }
float Dist(float x,float z,float a,float b) { return std::sqrt((x-a)*(x-a)+(z-b)*(z-b)); }
void Reset() {
    std::fill(keys,keys+256,false);
    PlayerX()=cx=-12; PlayerZ()=cz=0; stage=Stage::Home; dialog=Dialog::None; method=Method::None;
    credits=200; reputation=relation=0; elapsed=walk=0;
    doorOpen=hasModule=rewarded=moved=false; lastTime=glutGet(GLUT_ELAPSED_TIME);
    ResetMaps();
}
bool InWalkArea(float x,float z) {
    const auto& map=GetMapInfo(currentMap);
    return x>map.minX && x<map.maxX && z>map.minZ && z<map.maxZ;
}
bool Blocked(float x,float z) {
    const float radius=.25f;
    if(!InWalkArea(x,z)) return true;
    return GetScene().Intersects(x,z,radius);
}
bool Visible(float x,float z) {
    for(int i=1;i<10;++i) {
        float t=i/10.f, sx=PlayerX()+(x-PlayerX())*t, sz=PlayerZ()+(z-PlayerZ())*t;
        if(GetScene().Intersects(sx,sz,0,true)) return false;
    }
    return true;
}
Target Nearby() {
    if(currentMap==MapId::World && NearbyWorldSite()>=0) return Target::WorldSite;
    Target result=Target::None; float best=1.65f;
    auto offer=[&](Target id,float x,float z) {
        float d=Dist(PlayerX(),PlayerZ(),x,z);
        if(d<best && Visible(x,z)) { best=d; result=id; }
    };
    for(const auto& portal:portals) {
        if(portal.actor && portal.actorLifetime.expired()) continue;
        if(portal.actor && !portal.actor->IsActive()) continue;
        const auto position=portal.actor?portal.actor->WorldTransform():Transform{};
        offer(Target::Portal,portal.actor?position.x:portal.x,portal.actor?position.z:portal.z);
    }
    if(currentMap==MapId::Interior) {
        const auto* building=InteriorBuilding();
        const Actor* characters=GetScene().Presentation().FindChild("Characters");
        const Actor* service=characters?characters->FindChild("Service"):nullptr;
        const Actor* terminal=characters?characters->FindChild("Terminal"):nullptr;
        auto offerActor=[&](Target target,const Actor* actor) {
            if(!actor || !actor->IsActive()) return;
            const auto position=actor->WorldTransform();
            offer(target,position.x,position.z);
        };
        if(building) switch(building->use) {
        case BuildingUse::Apartment: offerActor(Target::Terminal,terminal); break;
        case BuildingUse::ContractOffice: offerActor(Target::Fixer,service); break;
        case BuildingUse::Workshop: offerActor(Target::Mechanic,service); break;
        default: offerActor(Target::CityService,service); break;
        }
    }
    return result;
}
void Interact() {
    switch(Nearby()) {
    case Target::WorldSite: InspectWorldSite(); break;
    case Target::Portal: {
        int index=NearbyPortal();
        if(index>=0) {
            const Portal portal=portals[index]; // Copy before EnterMap rebuilds the vector.
            if(currentMap==MapId::Interior && stage==Stage::Home) { doorOpen=true; stage=Stage::Fixer; }
            if(portal.destination==MapId::Interior) OpenBuilding(portal.buildingId);
            else EnterMap(portal.destination,portal.arrivalX,portal.arrivalZ);
        }
        break;
    }
    case Target::Terminal: dialog=Dialog::Terminal; break;
    case Target::CityService: SetCityServiceDialog(); break;
    case Target::Fixer:
        if(stage==Stage::Fixer) dialog=Dialog::Intro;
        else if(stage==Stage::Return && hasModule && !rewarded && CanDeliverContract()) {
            hasModule=false; rewarded=true; credits+=300; ++reputation;
            stage=Stage::Done; dialog=Dialog::Payment;
        } else if(stage==Stage::Done) dialog=Dialog::Result;
        else dialog=Dialog::Reminder;
        break;
    case Target::Mechanic:
        if(stage==Stage::Module && IsContractCity()) dialog=Dialog::Mechanic;
        else if(method==Method::Paid) dialog=Dialog::Thanks;
        else if(method==Method::Forced) dialog=Dialog::Angry;
        else dialog=Dialog::Reminder;
        break;
    default: break;
    }
}
void Acquire(Method value) {
    if(stage!=Stage::Module || hasModule) return;
    if(value==Method::Paid) { if(credits<120) return; credits-=120; relation=1; }
    else relation=-1;
    method=value; hasModule=true; stage=Stage::Return;
    dialog=value==Method::Paid?Dialog::Thanks:Dialog::Angry;
}
void KeyDown(unsigned char k,int,int) {
    k=static_cast<unsigned char>(std::tolower(k));
    if(keys[k]) return;
    keys[k]=true;
    if(k=='p' && dialog==Dialog::None && renderer) { renderer->TogglePost(); return; }
    if(k==27) {
        if(dialog==Dialog::Result || dialog==Dialog::Payment) return;
        dialog=dialog==Dialog::None?Dialog::Pause:Dialog::None; return;
    }
    switch(dialog) {
    case Dialog::None: if(k=='e') Interact(); break;
    case Dialog::Intro: if(k=='e') dialog=Dialog::Offer; break;
    case Dialog::Offer:
        if(k=='1') { BindContract(); stage=Stage::Module; dialog=Dialog::None; }
        if(k=='2') dialog=Dialog::None;
        break;
    case Dialog::Mechanic:
        if(k=='1') Acquire(Method::Paid);
        if(k=='2') dialog=Dialog::Confirm;
        if(k=='3') dialog=Dialog::None;
        break;
    case Dialog::Confirm:
        if(k=='1') Acquire(Method::Forced);
        if(k=='2') dialog=Dialog::Mechanic;
        break;
    case Dialog::Payment: if(k=='e') dialog=Dialog::Result; break;
    case Dialog::Result:
        if(k=='1') Reset();
        if(k=='2') glutLeaveMainLoop();
        break;
    case Dialog::Pause:
        if(k=='1') dialog=Dialog::None;
        if(k=='2') Reset();
        if(k=='3') glutLeaveMainLoop();
        break;
    default: if(k=='e') dialog=Dialog::None; break;
    }
}
void KeyUp(unsigned char k,int,int) { keys[static_cast<unsigned char>(std::tolower(k))]=false; }
void Entry(int state) { if(state==GLUT_LEFT) std::fill(keys,keys+256,false); }
void Update(int) {
    int now=glutGet(GLUT_ELAPSED_TIME);
    float realDt=Max((now-lastTime)*.001f,0);
    float dt=Min(realDt,.05f); lastTime=now;
    const bool focused=GetActiveWindow()!=nullptr && GetActiveWindow()==GetForegroundWindow();
    if(!focused) std::fill(keys,keys+256,false);
    const bool running=focused && (GetAsyncKeyState(VK_SHIFT)&0x8000)!=0;
    const float moveSpeed=running?6.4f:3.2f;
    // Physics is capped after a hitch; the play-time counter measures actual time.
    if(dialog!=Dialog::Pause && stage!=Stage::Done) elapsed+=realDt;
    if(dialog!=Dialog::Pause) clockTime+=dt;
    if(dialog==Dialog::None && stage!=Stage::Done) {
        float side=float(keys['d'])-float(keys['a']), forward=float(keys['w'])-float(keys['s']);
        float len=std::sqrt(side*side+forward*forward);
        if(len>0) {
            // Ground-plane directions derived from the fixed -45 degree camera yaw.
            float dx=(side-forward)*.70710678f/len, dz=(-side-forward)*.70710678f/len;
            PlayerFacing()=std::atan2(dx,dz)*57.29578f;
            for(int i=0;i<4;++i) {
                float nx=PlayerX()+dx*moveSpeed*dt/4; if(!Blocked(nx,PlayerZ())) PlayerX()=nx;
                float nz=PlayerZ()+dz*moveSpeed*dt/4; if(!Blocked(PlayerX(),nz)) PlayerZ()=nz;
            }
            moved=true; walk+=dt*(running?16:10);
        }
    }
    float follow=1-std::exp(-7*dt); cx+=(PlayerX()-cx)*follow; cz+=(PlayerZ()-cz)*follow;
    if(currentMap==MapId::World) RefreshWorld();
    SyncSceneActors();
    glutPostRedisplay(); glutTimerFunc(16,Update,0);
}

}
