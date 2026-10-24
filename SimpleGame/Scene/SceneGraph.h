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
        world::WorldPosition camera, float pixelsPerMeter, int viewportSize) const
    {
        if (actor_)
            actor_->Render(renderer, origin, camera, pixelsPerMeter, viewportSize);

        for (const auto& child : children_)
            child->Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
    }
    void ClearChildren() { children_.clear(); }

private:
    std::unique_ptr<Actor> actor_;
    std::vector<std::unique_ptr<SceneNode>> children_;
};

class SceneGraph
{
public:
    Actor& AddRootActor(std::unique_ptr<Actor> actor)
    {
        return root_.AddChild(std::move(actor));
    }

    void Render(Renderer& renderer, const world::FloatingOrigin& origin,
        world::WorldPosition camera, float pixelsPerMeter, int viewportSize = 800) const
    {
        root_.Render(renderer, origin, camera, pixelsPerMeter, viewportSize);
    }
    void Clear() { root_.ClearChildren(); }

private:
    SceneNode root_;
};
