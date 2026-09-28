#include "stdafx.h"
#include "TutorialGame.h"
#include "CityGenerator.h"
#include <cmath>

namespace Tutorial {
namespace {
Actor& Place(Actor& parent,const std::string& name,ActorKind kind,float x,float y,float z,Color color) {
    Actor& actor=parent.EnsureChild(name,kind);
    actor.present=true;
    actor.local.x=x; actor.local.y=y; actor.local.z=z;
    actor.color=color;
    return actor;
}
void Marker(Actor& parent,const std::string& name,float x,float z,Color color,float radius) {
    Place(parent,name,ActorKind::Ring,x,0,z,color).width=radius;
}
void Sign(Actor& parent,const std::string& name,float x,float y,float z,const std::wstring& text,Color color) {
    Place(parent,name,ActorKind::Label,x,y,z,color).text=text;
}
}
void SyncSceneActors() {
    Actor& root=GetScene().Presentation();
    Actor& characters=root.EnsureChild("Characters",ActorKind::Group);
    Actor& markers=root.EnsureChild("Markers",ActorKind::Group);
    Actor& signs=root.EnsureChild("Signs",ActorKind::Group);
    characters.HideChildren(); markers.HideChildren(); signs.HideChildren();

    Actor& player=Place(characters,"Player",ActorKind::Person,PlayerX(),0,PlayerZ(),{.1f,.48f,.55f});
    player.role=0; player.local.yaw=PlayerFacing();
    Marker(player,"Selection",0,0,Cyan,.44f);
    if(currentMap==MapId::City) {
        const auto citizens=CityPopulation();
        for(size_t i=0;i<citizens.size();++i) {
            const auto& citizen=citizens[i];
            Actor& actor=Place(characters,"Citizen"+std::to_string(i),ActorKind::Citizen,citizen.x,0,citizen.z,Cyan);
            actor.role=static_cast<int>(citizen.role); actor.local.yaw=citizen.facing;
            const DistrictKind district=DistrictAt(citizen.x,citizen.z);
            OutfitGroup outfit=district==DistrictKind::Corporate?OutfitGroup::Corporate:
                district==DistrictKind::Government?OutfitGroup::Security:
                district==DistrictKind::Slum?OutfitGroup::Outlaw:OutfitGroup::Civilian;
            if(district==DistrictKind::Corporate && CurrentCity().site.corporation==Corporation::Military)
                outfit=OutfitGroup::Security;
            actor.appearance=MakeNpcAppearance(CurrentCity().site.seed+unsigned(i)*991,outfit,citizen.role==CitizenRole::Robot);
            actor.spriteWalking=true; actor.spritePhase=float(i);
        }
    }
    if(currentMap==MapId::Interior) {
        const auto* building=InteriorBuilding();
        if(building && building->use==BuildingUse::Apartment)
            Place(characters,"Terminal",ActorKind::Group,4,0,-1.8f,Cyan);
        if(building && building->use!=BuildingUse::Apartment) {
            const bool mechanic=building->use==BuildingUse::Workshop;
            Actor& actor=Place(characters,"Service",ActorKind::Citizen,0,0,0,mechanic?Gold:Cyan);
            actor.role=mechanic?2:1;
            const OutfitGroup outfit=building->use==BuildingUse::Hospital?OutfitGroup::Medical:
                building->district==DistrictKind::Slum?OutfitGroup::Outlaw:OutfitGroup::Corporate;
            actor.appearance=MakeNpcAppearance(CurrentCity().site.seed+unsigned(building->id)*997,outfit);
            actor.spriteWalking=false; actor.local.yaw=0;
            actor.solid=true; actor.width=actor.depth=.6f;
        }
        if(building && building->use==BuildingUse::Workshop && method==Method::None && IsContractCity()) {
            Actor& module=Place(characters,"Module",ActorKind::Box,0,1.18f,-2.5f,Cyan);
            module.width=.6f; module.height=.3f; module.depth=.4f; module.glow=true;
        }
        Sign(signs,"Interior",0,2.8f,-5.8f,CityInteriorName(),Cyan);
    }
    if(currentMap==MapId::City)
        Sign(signs,"Corporation",0,3,0,Profile(CurrentCity().site.corporation).name,Gold);
    for(size_t i=0;i<portals.size();++i) {
        auto& portal=portals[i];
        const std::string name="Portal"+std::to_string(i);
        if(!portal.actor) {
            portal.actor=&GetScene().Geometry().AddChild(name);
            portal.actorLifetime=portal.actor->Lifetime();
            portal.actor->local.x=portal.x; portal.actor->local.z=portal.z;
        }
        if(portal.actorLifetime.expired()) continue;
        Marker(*portal.actor,"Marker",0,0,Cyan,.5f);
        Sign(*portal.actor,"Label",0,1.9f,0,portal.label,Cyan);
    }
    float gx=0,gz=0;
    if(QuestMarker(gx,gz)) {
        Marker(markers,"Objective",gx,gz,Gold,.7f+std::sin(clockTime*3)*.08f);
        const float distance=Dist(PlayerX(),PlayerZ(),gx,gz);
        int index=0;
        for(float t=1;t<Min(distance,5);t+=.7f) {
            Actor& dot=Place(markers,"Route"+std::to_string(index++),ActorKind::Box,
                PlayerX()+(gx-PlayerX())*t/distance,.04f,PlayerZ()+(gz-PlayerZ())*t/distance,Gold);
            dot.width=dot.depth=.075f; dot.height=.025f; dot.glow=true;
        }
    }
    if(currentMap==MapId::World) {
        size_t index=0;
        size_t campNpc=0;
        for(const auto& site:ActiveWorldSites()) {
            if(site.kind==WorldSiteKind::OutlawCamp) for(int i=0;i<2;++i) {
                Actor& actor=Place(characters,"CampNpc"+std::to_string(campNpc++),ActorKind::Citizen,
                    site.x-1+i*2,0,site.z-2,Pink);
                actor.appearance=MakeNpcAppearance(site.seed+unsigned(i),OutfitGroup::Outlaw);
                actor.local.yaw=i?180.f:0.f; actor.spriteWalking=false;
                actor.solid=true; actor.width=.45f; actor.depth=.4f;
            }
            if(Dist(PlayerX(),PlayerZ(),site.x,site.z)>45) continue;
            const std::string name="Site"+std::to_string(index++);
            if(site.kind==WorldSiteKind::City) {
                const auto& profile=Profile(site.corporation);
                Sign(signs,name,site.x,4,site.z-10,profile.name,{profile.r,profile.g,profile.b});
                Marker(markers,name,site.x,site.z-10,Cyan,.65f);
            } else {
                Sign(signs,name,site.x,2.5f,site.z,L"무법자 야영지",Pink);
                Marker(markers,name,site.x,site.z-4,Pink,.6f);
            }
        }
    }
    root.EnsureChild("Weather",ActorKind::Rain).present=GetMapInfo(currentMap).rain;
    root.EnsureChild("HUD",ActorKind::Hud);
}
}
