#pragma once

#include <memory>
#include <utility>
#include <vector>
#include "Actor.h"

class SceneNode
{
public:
    explicit SceneNode(std::unique_ptr<Actor> actor = nullptr) : actor_(std::move(actor)) {}
    Actor& AddChild(std::unique_ptr<Actor> actor)
    {
        children_.push_back(std::make_unique<SceneNode>(std::move(actor)));
        return *children_.back()->actor_;
    }
    void Render(Renderer& renderer, const world::FloatingOrigin& origin, const world::CameraView& camera) const
    {
        if (actor_ && actor_->Visible()) actor_->Render(renderer, origin, camera);
        for (const auto& child : children_) child->Render(renderer, origin, camera);
    }
private:
    std::unique_ptr<Actor> actor_;
    std::vector<std::unique_ptr<SceneNode>> children_;
};
class SceneGraph
{
public:
    Actor& AddRootActor(std::unique_ptr<Actor> actor) { return root_.AddChild(std::move(actor)); }
    void Render(Renderer& renderer, const world::FloatingOrigin& origin, const world::CameraView& camera) const
    { root_.Render(renderer, origin, camera); }
private:
    SceneNode root_;
};
