#pragma once

#include "../World/WorldCoordinates.h"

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

private:
    world::WorldPosition position_;
    float size_;
    ActorColor color_;
};
