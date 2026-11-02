#pragma once

#include <memory>
#include <utility>
#include <vector>

#include "Actor.h"
#include "../Renderer.h"
#include "../World/ViewProjection.h"

class SceneNode
{
public:
    explicit SceneNode(std::unique_ptr<Actor> actor = nullptr)
        : actor_(std::move(actor)) {}

    Actor& AddChild(std::unique_ptr<Actor> actor)
    {
        children_.push_back(std::unique_ptr<SceneNode>(new SceneNode(std::move(actor))));
        return *children_.back()->actor_;
    }

    void Render(Renderer& renderer, const world::FloatingOrigin& origin,
        world::WorldPosition camera, float pixelsPerMeter) const
    {
        if (actor_)
        {
            actor_->Render(renderer, origin, camera, pixelsPerMeter);
        }

        for (const auto& child : children_)
            child->Render(renderer, origin, camera, pixelsPerMeter);
    }

    void Clear() { children_.clear(); }

private:
    std::unique_ptr<Actor> actor_;
    std::vector<std::unique_ptr<SceneNode>> children_;
};

class SceneGraph
{
public:
    void Clear() { root_.Clear(); }
    Actor& AddRootActor(std::unique_ptr<Actor> actor)
    {
        return root_.AddChild(std::move(actor));
    }

    void Render(Renderer& renderer, const world::FloatingOrigin& origin,
        world::WorldPosition camera, float pixelsPerMeter) const
    {
        root_.Render(renderer, origin, camera, pixelsPerMeter);
    }

private:
    SceneNode root_;
};
