#pragma once
#include <memory>
#include <string>
#include <vector>
#include "NpcSprite.h"

namespace Tutorial {
struct Color { float r,g,b; };
struct Box { float x,y,z,w,h,d; Color c; bool solid,glow; };
struct Transform {
    float x=0,y=0,z=0;
    float yaw=0;
    float scale=1;
};
enum class ActorKind { Group,Box,Person,Citizen,Ring,Label,Rain,Hud,Building };
// Actors own their children; parent links are non-owning and cannot form cycles.
class Actor {
public:
    explicit Actor(std::string name,ActorKind kind=ActorKind::Group);
    Actor(const Actor&)=delete;
    Actor& operator=(const Actor&)=delete;
    Actor& AddChild(const std::string& name,ActorKind kind=ActorKind::Group);
    Actor& EnsureChild(const std::string& name,ActorKind kind);
    Actor* FindChild(const std::string& name) const;
    bool RemoveChild(const std::string& name);
    void ClearChildren();
    void HideChildren();
    const std::vector<std::unique_ptr<Actor>>& Children() const { return children_; }
    Actor* Parent() const { return parent_; }
    const std::string& Name() const { return name_; }
    Transform WorldTransform() const;
    bool IsActive() const;
    std::weak_ptr<int> Lifetime() const { return lifetime_; }
    ActorKind kind;
    Transform local;
    bool enabled=true;
    bool present=true; // Runtime presence is separate from explicit enable/disable controls.
    bool visible=true;
    bool collisionEnabled=true;
    bool solid=false;
    bool glow=false;
    bool flicker=false;
    unsigned flickerSeed=0;
    Color color={1,1,1};
    float width=1,height=1,depth=1;
    int role=0;
    NpcAppearance appearance;
    bool spriteWalking=false;
    float spritePhase=0;
    std::wstring text;
private:
    std::string name_;
    Actor* parent_=nullptr;
    std::vector<std::unique_ptr<Actor>> children_;
    std::shared_ptr<int> lifetime_=std::make_shared<int>(0);
};
Transform Compose(const Transform& parent,const Transform& local);
}
