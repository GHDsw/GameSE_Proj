#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace world
{
struct MovementInput
{
    bool forward = false;
    bool backward = false;
    bool left = false;
    bool right = false;
    bool running = false;
};

struct MovementState
{
    double remainderX = 0.0;
    double remainderZ = 0.0;
};

struct MovementStep
{
    std::int64_t x = 0;
    std::int64_t z = 0;
};

// Screen-aligned WASD is rotated onto the quarter-view ground plane. The
// normalized input keeps diagonal movement at the same world-space speed.
inline MovementStep AdvanceMovement(MovementState& state,
    MovementInput input, double elapsedSeconds, double pixelsPerMeter)
{
    const int forward = static_cast<int>(input.forward)
        - static_cast<int>(input.backward);
    const int right = static_cast<int>(input.right)
        - static_cast<int>(input.left);
    if ((forward == 0 && right == 0) || pixelsPerMeter <= 0.0)
        return {};

    constexpr double kWalkPixelsPerSecond = 240.0;
    constexpr double kRunMultiplier = 8.0;
    constexpr double kMaximumFrameSeconds = 0.05;
    constexpr double kInverseSquareRootTwo = 0.7071067811865475;
    const double frameSeconds = (std::min)(kMaximumFrameSeconds,
        (std::max)(0.0, elapsedSeconds));
    const double speed = kWalkPixelsPerSecond / pixelsPerMeter
        * (input.running ? kRunMultiplier : 1.0);
    const double normalizer = kInverseSquareRootTwo
        / std::hypot(static_cast<double>(forward),
            static_cast<double>(right));
    const double x = state.remainderX
        + (forward + right) * normalizer * speed * frameSeconds;
    const double z = state.remainderZ
        + (forward - right) * normalizer * speed * frameSeconds;
    const MovementStep step = { static_cast<std::int64_t>(std::llround(x)),
        static_cast<std::int64_t>(std::llround(z)) };
    state.remainderX = x - step.x;
    state.remainderZ = z - step.z;
    return step;
}
}
