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
            float x = 0.0f;
            float z = 0.0f;
            float cameraX = 0.0f;
            float cameraZ = 0.0f;
            if (origin.TryToLocal(actor_->Position(), x, z)
                && origin.TryToLocal(camera, cameraX, cameraZ))
            {
                const ActorColor color = actor_->Color();
                const world::ScreenPoint point = world::ProjectElevated(
                    x - cameraX, z - cameraZ, actor_->Elevation(), pixelsPerMeter);
                renderer.DrawSolidRect(point.x, point.y, 0.0f, actor_->Size(),
                    color.red, color.green, color.blue, color.alpha);
            }
        }

        for (const auto& child : children_)
            child->Render(renderer, origin, camera, pixelsPerMeter);
    }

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
        world::WorldPosition camera, float pixelsPerMeter) const
    {
        root_.Render(renderer, origin, camera, pixelsPerMeter);
    }

private:
    SceneNode root_;
};
