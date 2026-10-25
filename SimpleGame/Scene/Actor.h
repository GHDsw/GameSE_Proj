#pragma once

#include "../World/WorldCoordinates.h"

class Renderer;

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
    virtual void Render(Renderer& renderer, const world::FloatingOrigin& origin,
        world::WorldPosition camera, float pixelsPerMeter, int viewportSize) const;

    world::WorldPosition Position() const { return position_; }
    void SetPosition(world::WorldPosition position) { position_ = position; }
    void SetRenderOffset(float x, float z) { renderOffsetX_ = x; renderOffsetZ_ = z; }
    float Size() const { return size_; }
    ActorColor Color() const { return color_; }
    float Elevation() const { return elevation_; }
    void SetElevation(float elevation) { elevation_ = elevation; }

private:
    world::WorldPosition position_;
    float size_;
    ActorColor color_;
    float elevation_ = 0.0f;
    float renderOffsetX_ = 0.0f;
    float renderOffsetZ_ = 0.0f;
};
