#pragma once

#include "../World/WorldCoordinates.h"
#include "../Renderer.h"

struct ActorColor
{
    float red = 1.0f;
    float green = 1.0f;
    float blue = 1.0f;
    float alpha = 1.0f;
};

class Actor
{
public:
    explicit Actor(world::WorldPosition position, float size, ActorColor color)
        : position_(position), size_(size), color_(color) {}

    virtual ~Actor() = default;

    world::WorldPosition Position() const { return position_; }
    void SetPosition(world::WorldPosition position) { position_ = position; }
    float Size() const { return size_; }
    ActorColor Color() const { return color_; }
    float Elevation() const { return elevation_; }
    void SetElevation(float elevation) { elevation_ = elevation; }
    virtual void Render(Renderer& renderer, const world::FloatingOrigin& origin,
        world::WorldPosition camera, float scale) const
    {
        float x, z, cx, cz;
        if (!origin.TryToLocal(position_, x, z) || !origin.TryToLocal(camera, cx, cz)) return;
        const auto point = world::ProjectElevated(x - cx, z - cz, elevation_, scale);
        renderer.DrawSolidRect(point.x, point.y, 0, size_, color_.red, color_.green, color_.blue, color_.alpha);
    }

private:
    world::WorldPosition position_;
    float size_;
    ActorColor color_;
    float elevation_ = 0.0f;
};
