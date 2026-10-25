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

// Sub-meter camera correction is applied before projection and culling.
inline ScreenPoint ProjectGround(float x, float z, float pixelsPerMeter,
    GroundOffset cameraOffset)
{
    return ProjectGround(x - cameraOffset.x, z - cameraOffset.z, pixelsPerMeter);
}

inline ScreenPoint ProjectElevated(float x, float z, float height,
    float pixelsPerMeter)
{
    ScreenPoint point = ProjectGround(x, z, pixelsPerMeter);
    point.y += height * pixelsPerMeter;
    return point;
}

// Conservative screen-space culling: overlapping bounds may still be outside
// a rotated quad, but a visible part of the quad is never rejected.
inline bool IntersectsViewport(const ScreenPoint (&corners)[4],
    int viewportWidth, int viewportHeight)
{
    float minimumX = corners[0].x;
    float maximumX = corners[0].x;
    float minimumY = corners[0].y;
    float maximumY = corners[0].y;
    for (const ScreenPoint& corner : corners)
    {
        if (corner.x < minimumX) minimumX = corner.x;
        if (corner.x > maximumX) maximumX = corner.x;
        if (corner.y < minimumY) minimumY = corner.y;
        if (corner.y > maximumY) maximumY = corner.y;
    }
    const float halfWidth = 0.5f * viewportWidth;
    const float halfHeight = 0.5f * viewportHeight;
    return maximumX >= -halfWidth && minimumX <= halfWidth
        && maximumY >= -halfHeight && minimumY <= halfHeight;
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
