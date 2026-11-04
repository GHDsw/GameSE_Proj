#pragma once

#include "../Renderer.h"
#include "../World/GridView.h"

struct ActorColor { float red = 1.0f, green = 1.0f, blue = 1.0f, alpha = 1.0f; };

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
    void SetOffset(world::GroundOffset offset) { offset_ = offset; }
    bool Visible() const { return visible_; }
    void SetVisible(bool visible) { visible_ = visible; }

    virtual void Render(Renderer& renderer, const world::FloatingOrigin& origin,
        const world::CameraView& camera) const
    {
        float x = 0, z = 0, cameraX = 0, cameraZ = 0;
        if (!origin.TryToLocal(position_, x, z)
            || !origin.TryToLocal(camera.position, cameraX, cameraZ)) return;
        const auto point = world::ProjectElevated(x - cameraX + offset_.x - camera.offset.x,
            z - cameraZ + offset_.z - camera.offset.z, elevation_, camera.pixelsPerMeter);
        const float half = size_ * 0.5f;
        if (point.x + half < -camera.width * 0.5f || point.x - half > camera.width * 0.5f
            || point.y + half < -camera.height * 0.5f || point.y - half > camera.height * 0.5f) return;
        renderer.DrawSolidRect(point.x, point.y, 0, size_, color_.red, color_.green, color_.blue, color_.alpha);
    }
private:
    world::WorldPosition position_;
    world::GroundOffset offset_;
    float size_, elevation_ = 0.0f;
    ActorColor color_;
    bool visible_ = true;
};
