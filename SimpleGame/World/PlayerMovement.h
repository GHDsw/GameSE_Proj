#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include "ViewProjection.h"

namespace world
{
struct MovementInput
{
    bool forward = false, backward = false, left = false, right = false, running = false;
};
struct MovementState { double remainderX = 0.0, remainderZ = 0.0; };
struct MovementStep { std::int64_t x = 0, z = 0; };
struct MovementTuning { double walkSpeed = 240.0, runMultiplier = 8.0; };

// Normalize in screen space, then invert the fixed quarter-view projection.
// Keep sub-meter displacement instead of rounding each frame independently.
inline MovementStep AdvanceMovement(MovementState& state, MovementInput input,
    double elapsedSeconds, double pixelsPerMeter, MovementTuning tuning = {})
{
    const double horizontal = static_cast<int>(input.right) - static_cast<int>(input.left);
    const double vertical = static_cast<int>(input.forward) - static_cast<int>(input.backward);
    const double length = std::hypot(horizontal, vertical);
    if (length == 0.0 || !std::isfinite(pixelsPerMeter) || pixelsPerMeter <= 0.0
        || !std::isfinite(elapsedSeconds) || elapsedSeconds <= 0.0) return {};
    constexpr double kMaximumFrameSeconds = 0.05;
    const double distance = tuning.walkSpeed * (input.running ? tuning.runMultiplier : 1.0)
        * (std::min)(elapsedSeconds, kMaximumFrameSeconds) / length / pixelsPerMeter;
    constexpr double kHorizontalProjection = 0.8660254;
    constexpr double kVerticalProjection = 0.5;
    const double difference = horizontal * distance / kHorizontalProjection;
    const double sum = vertical * distance / kVerticalProjection;
    const double x = state.remainderX + (sum + difference) * 0.5;
    const double z = state.remainderZ + (sum - difference) * 0.5;
    const MovementStep step{ static_cast<std::int64_t>(std::llround(x)),
        static_cast<std::int64_t>(std::llround(z)) };
    state.remainderX = x - step.x;
    state.remainderZ = z - step.z;
    return step;
}
}
