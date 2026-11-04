#pragma once
#include <algorithm>
#include <cmath>
#include "WorldCoordinates.h"

namespace world
{
struct MovementInput { bool left = false, right = false, up = false, down = false, sprint = false; };
struct MovementVelocity { double x = 0, z = 0; };

inline MovementVelocity ScreenMovementVelocity(MovementInput input, double pixelsPerMeter)
{
    double horizontal = static_cast<int>(input.right) - static_cast<int>(input.left);
    double vertical = static_cast<int>(input.up) - static_cast<int>(input.down);
    const double length = std::hypot(horizontal, vertical);
    if (length == 0 || !(pixelsPerMeter > 0)) return {};
    const double speed = 180.0 * (input.sprint ? 8.0 : 1.0) / (length * pixelsPerMeter);
    horizontal *= speed; vertical *= speed;
    return { (horizontal / 0.8660254 + vertical / 0.5) * 0.5,
        (-horizontal / 0.8660254 + vertical / 0.5) * 0.5 };
}

class ContinuousMovement
{
public:
    void Reset(WorldPosition position) { position_ = position; fractionX_ = fractionZ_ = 0; }
    WorldPosition Position() const { return position_; }
    float FractionX() const { return static_cast<float>(fractionX_); }
    float FractionZ() const { return static_cast<float>(fractionZ_); }
    bool Advance(MovementVelocity velocity, double seconds)
    {
        if (!std::isfinite(seconds) || seconds <= 0 || !std::isfinite(velocity.x) || !std::isfinite(velocity.z)) return false;
        const double x = fractionX_ + velocity.x * seconds, z = fractionZ_ + velocity.z * seconds;
        // Keep individual movement steps representable without converting huge
        // absolute world coordinates to floating point.
        if (!std::isfinite(x) || !std::isfinite(z) || std::fabs(x) > 1000000 || std::fabs(z) > 1000000) return false;
        const auto dx = static_cast<std::int64_t>(std::floor(x)), dz = static_cast<std::int64_t>(std::floor(z));
        WorldPosition moved;
        if (!TryMove(position_, dx, dz, moved)) return false;
        position_ = moved; fractionX_ = x - dx; fractionZ_ = z - dz;
        return velocity.x != 0 || velocity.z != 0;
    }
private:
    WorldPosition position_{};
    double fractionX_ = 0, fractionZ_ = 0;
};
}
