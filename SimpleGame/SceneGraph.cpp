#include "stdafx.h"
#include "SceneGraph.h"
#include <algorithm>
#include <cmath>

namespace Tutorial {
namespace {
void Traverse(const Actor& actor,const Transform& parent,const SceneGraph::Visitor& visitor,bool collision,const SceneGraph::Filter& filter) {
    if(!actor.enabled || !actor.present || (collision?!actor.collisionEnabled:!actor.visible)) return;
    const Transform world=Compose(parent,actor.local);
    if(filter && !filter(actor,world)) return;
    visitor(actor,world);
    for(const auto& child:actor.Children()) Traverse(*child,world,visitor,collision,filter);
}
}
SceneGraph::SceneGraph():root_("Scene") {
    Geometry();
    Presentation();
}
SceneGraph& GetScene() { static SceneGraph graph; return graph; }
Actor& PlayerActor() {
    return GetScene().Presentation().EnsureChild("Characters",ActorKind::Group).EnsureChild("Player",ActorKind::Person);
}
void SceneGraph::ClearGeometry() { Geometry().ClearChildren(); }
Actor& SceneGraph::AddBox(const Box& box,Actor* parent) {
    Actor& owner=parent?*parent:Geometry();
    Actor& actor=owner.AddChild("Mesh"+std::to_string(owner.Children().size()),ActorKind::Box);
    actor.local.x=box.x; actor.local.y=box.y; actor.local.z=box.z;
    actor.width=box.w; actor.height=box.h; actor.depth=box.d;
    actor.color=box.c; actor.solid=box.solid; actor.glow=box.glow;
    return actor;
}
void SceneGraph::Visit(const Visitor& visitor,bool collision,const Filter& filter) const {
    Traverse(root_,Transform{},visitor,collision,filter);
}
bool SceneGraph::Intersects(float x,float z,float radius,bool occlusion) const {
    bool hit=false;
    Visit([&](const Actor& actor,const Transform& world) {
        if(hit || !actor.solid || world.scale==0) return;
        const float scale=std::fabs(world.scale);
        if(occlusion && (actor.kind!=ActorKind::Box || actor.height*scale<=1.1f)) return;
        const float angle=world.yaw*.01745329252f;
        const float dx=x-world.x,dz=z-world.z;
        const float localX=std::cos(angle)*dx-std::sin(angle)*dz;
        const float localZ=std::sin(angle)*dx+std::cos(angle)*dz;
        const float halfWidth=actor.width*scale*.5f,halfDepth=actor.depth*scale*.5f;
        const float ex=std::max(std::fabs(localX)-halfWidth,0.f);
        const float ez=std::max(std::fabs(localZ)-halfDepth,0.f);
        hit=occlusion?(std::fabs(localX)<halfWidth && std::fabs(localZ)<halfDepth):
            ex*ex+ez*ez<radius*radius;
    },true);
    return hit;
}
}
