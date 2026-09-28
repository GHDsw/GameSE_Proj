#pragma once
#include "Actor.h"
#include <functional>

namespace Tutorial {
class SceneGraph {
public:
    using Visitor=std::function<void(const Actor&,const Transform&)>;
    using Filter=std::function<bool(const Actor&,const Transform&)>;
    SceneGraph();
    Actor& Root() { return root_; }
    Actor& Geometry() { return root_.EnsureChild("Geometry",ActorKind::Group); }
    Actor& Presentation() { return root_.EnsureChild("Presentation",ActorKind::Group); }
    void ClearGeometry();
    Actor& AddBox(const Box& box,Actor* parent=nullptr);
    void Visit(const Visitor& visitor,bool collision=false,const Filter& filter={}) const;
    bool Intersects(float x,float z,float radius,bool occlusion=false) const;
private:
    Actor root_;
};
SceneGraph& GetScene();
Actor& PlayerActor();
void SyncSceneActors();
}
