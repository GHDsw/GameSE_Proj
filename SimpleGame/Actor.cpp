#include "stdafx.h"
#include "Actor.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace Tutorial {
Transform Compose(const Transform& parent,const Transform& local) {
    const float angle=parent.yaw*.01745329252f;
    const float c=std::cos(angle),s=std::sin(angle);
    Transform result;
    result.x=parent.x+parent.scale*(c*local.x+s*local.z);
    result.y=parent.y+parent.scale*local.y;
    result.z=parent.z+parent.scale*(-s*local.x+c*local.z);
    result.yaw=parent.yaw+local.yaw;
    result.scale=parent.scale*local.scale;
    return result;
}
Actor::Actor(std::string name,ActorKind type):kind(type),name_(std::move(name)) {}
Actor& Actor::AddChild(const std::string& name,ActorKind type) {
    auto child=std::make_unique<Actor>(name,type);
    child->parent_=this;
    children_.push_back(std::move(child));
    return *children_.back();
}
Actor& Actor::EnsureChild(const std::string& name,ActorKind type) {
    if(Actor* child=FindChild(name)) return *child;
    return AddChild(name,type);
}
Actor* Actor::FindChild(const std::string& name) const {
    for(const auto& child:children_) if(child->Name()==name) return child.get();
    return nullptr;
}
bool Actor::RemoveChild(const std::string& name) {
    const auto it=std::find_if(children_.begin(),children_.end(),
        [&](const std::unique_ptr<Actor>& child) { return child->Name()==name; });
    if(it==children_.end()) return false;
    children_.erase(it);
    return true;
}
void Actor::ClearChildren() { children_.clear(); }
void Actor::HideChildren() { for(auto& child:children_) child->present=false; }
Transform Actor::WorldTransform() const {
    return parent_?Compose(parent_->WorldTransform(),local):local;
}
bool Actor::IsActive() const { return enabled && present && (!parent_ || parent_->IsActive()); }
}
