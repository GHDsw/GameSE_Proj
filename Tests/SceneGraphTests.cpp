// Standalone tests; intentionally not part of the game executable.
#include "../SimpleGame/SceneGraph.h"
#include <cassert>
#include <cmath>

using namespace Tutorial;
namespace {
bool Near(float a,float b) { return std::fabs(a-b)<.0001f; }
}
int main() {
    SceneGraph graph;
    Actor& building=graph.Geometry().AddChild("Building");
    building.local.x=10;
    building.local.z=20;
    building.local.yaw=90;
    building.local.scale=2;
    Actor& mesh=graph.AddBox({1,0,0,2,3,4,{1,1,1},true,false},&building);
    const Transform world=mesh.WorldTransform();
    assert(Near(world.x,10) && Near(world.z,18) && Near(world.scale,2));
    assert(graph.Intersects(13.9f,18,.1f));
    assert(!graph.Intersects(14.5f,18,.1f));
    assert(graph.Intersects(10,18,0,true));
    bool visited=false;
    graph.Visit([&](const Actor& actor,const Transform& transform) {
        if(&actor==&mesh) { visited=true; assert(Near(transform.z,world.z)); }
    });
    assert(visited);
    building.visible=false;
    visited=false;
    graph.Visit([&](const Actor& actor,const Transform&) { if(&actor==&mesh) visited=true; });
    assert(!visited && graph.Intersects(10,18,.1f));
    building.collisionEnabled=false;
    assert(!graph.Intersects(10,18,.1f));
    building.collisionEnabled=true;
    building.enabled=false;
    assert(!mesh.IsActive() && !graph.Intersects(10,18,.1f));
    building.enabled=true;
    building.present=false;
    assert(!graph.Intersects(10,18,.1f));
    building.present=true;
    building.visible=true;
    assert(&building.EnsureChild("Anchor",ActorKind::Group)==&building.EnsureChild("Anchor",ActorKind::Group));
    assert(building.RemoveChild("Anchor") && !building.RemoveChild("Missing"));
    Actor& persistent=graph.Presentation().AddChild("Persistent");
    const auto lifetime=mesh.Lifetime();
    graph.ClearGeometry();
    assert(lifetime.expired());
    assert(graph.Geometry().Children().empty());
    assert(graph.Presentation().FindChild("Persistent")==&persistent);
    assert(!graph.Intersects(10,18,.1f));
    return 0;
}
