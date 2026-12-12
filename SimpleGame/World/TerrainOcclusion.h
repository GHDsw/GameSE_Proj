#pragma once

#include "ViewProjection.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace world
{
struct OcclusionVertex { ScreenPoint point; float depth; };
struct OcclusionBounds
{
    float left, right, bottom, top;

    bool Overlaps(const OcclusionBounds& other) const
    { return left < other.right && right > other.left && bottom < other.top && top > other.bottom; }

    void Include(ScreenPoint point)
    {
        left = (std::min)(left, point.x);
        right = (std::max)(right, point.x);
        bottom = (std::min)(bottom, point.y);
        top = (std::max)(top, point.y);
    }
};

struct OcclusionTriangle
{
    std::array<OcclusionVertex, 3> vertices{};
    OcclusionBounds bounds{};

    OcclusionTriangle() = default;
    OcclusionTriangle(OcclusionVertex a, OcclusionVertex b, OcclusionVertex c)
        : vertices{a, b, c}, bounds{a.point.x, a.point.x, a.point.y, a.point.y}
    {
        bounds.Include(b.point);
        bounds.Include(c.point);
    }
};

inline float OrientedArea(ScreenPoint a, ScreenPoint b, ScreenPoint c)
{ return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

// Projected overlap must have area in front of the footing, including where a sloped face crosses its depth.
inline bool CoversFooting(const OcclusionTriangle& foreground, const OcclusionTriangle& footing)
{
    if (!foreground.bounds.Overlaps(footing.bounds)) return false;
    const auto [a, b, c] = footing.vertices;
    const float winding = OrientedArea(a.point, b.point, c.point);
    if (std::abs(winding) < 1e-5f) return false;
    const float sign = winding < 0 ? -1.0f : 1.0f;

    // A triangle clipped by the target's three edges and one depth plane has at most seven vertices.
    std::array<OcclusionVertex, 7> polygon{}, clipped{};
    std::copy(foreground.vertices.begin(), foreground.vertices.end(), polygon.begin());
    std::size_t count = foreground.vertices.size();
    const auto clip = [&](const auto& distance)
    {
        if (!count) return;
        std::size_t nextCount = 0;
        auto previous = polygon[count - 1];
        float previousDistance = distance(previous);
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto current = polygon[i];
            const float currentDistance = distance(current);
            if ((previousDistance < 0 && currentDistance > 0) || (previousDistance > 0 && currentDistance < 0))
            {
                const float t = previousDistance / (previousDistance - currentDistance);
                clipped[nextCount++] = {{previous.point.x + (current.point.x - previous.point.x) * t,
                    previous.point.y + (current.point.y - previous.point.y) * t},
                    previous.depth + (current.depth - previous.depth) * t};
            }
            if (currentDistance >= 0) clipped[nextCount++] = current;
            previous = current;
            previousDistance = currentDistance;
        }
        polygon.swap(clipped);
        count = nextCount;
    };
    for (std::size_t i = 0; i < footing.vertices.size() && count >= 3; ++i)
    {
        const auto start = footing.vertices[i].point, end = footing.vertices[(i + 1) % 3].point;
        clip([&](const auto& vertex) { return sign * OrientedArea(start, end, vertex.point); });
    }
    clip([&](const auto& vertex)
    {
        const float u = OrientedArea(a.point, vertex.point, c.point) / winding;
        const float v = OrientedArea(a.point, b.point, vertex.point) / winding;
        const float depth = a.depth + u * (b.depth - a.depth) + v * (c.depth - a.depth);
        return depth - vertex.depth - 0.12f;
    });
    float twiceArea = 0;
    for (std::size_t i = 2; i < count; ++i)
        twiceArea += OrientedArea(polygon[0].point, polygon[i - 1].point, polygon[i].point);
    return std::abs(twiceArea) > 0.08f;
}
}
