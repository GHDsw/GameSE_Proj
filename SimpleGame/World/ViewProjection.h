#pragma once

namespace world
{
struct ScreenPoint
{
    float x = 0.0f;
    float y = 0.0f;
};

struct GroundOffset
{
    float x = 0.0f;
    float z = 0.0f;
};

// Fixed quarter-view projection of the ground plane. Height is drawn separately
// by the renderer; world-generation coordinates never depend on the camera.
inline ScreenPoint ProjectGround(float x, float z, float pixelsPerMeter)
{
    constexpr float kHorizontal = 0.8660254f;
    constexpr float kVertical = 0.5f;
    return { (x - z) * kHorizontal * pixelsPerMeter,
        (x + z) * kVertical * pixelsPerMeter };
}

inline ScreenPoint ProjectElevated(float x, float z, float height,
    float pixelsPerMeter)
{
    ScreenPoint point = ProjectGround(x, z, pixelsPerMeter);
    point.y += height * pixelsPerMeter;
    return point;
}

inline GroundOffset UnprojectGround(ScreenPoint point, float pixelsPerMeter)
{
    constexpr float kHorizontal = 0.8660254f;
    constexpr float kVertical = 0.5f;
    const float difference = point.x / (kHorizontal * pixelsPerMeter);
    const float sum = point.y / (kVertical * pixelsPerMeter);
    return { (sum + difference) * 0.5f, (sum - difference) * 0.5f };
}
}
