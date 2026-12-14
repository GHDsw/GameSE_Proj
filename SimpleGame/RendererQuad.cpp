#include "stdafx.h"
#include "Renderer.h"

void Renderer::DrawSolidQuad(const world::ScreenPoint (&corners)[4], float r, float g, float b, float a)
{
    ++quadCount_;
    constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
    for (const int index : indices)
        vertices_.push_back({ corners[index].x * 2.0f / width_, corners[index].y * 2.0f / height_,
            -1.0f, r, g, b, a });
}
void Renderer::DrawSurfaceQuad(const std::array<SurfaceVertex, 4>& corners)
{
    ++quadCount_;
    constexpr int indices[] = { 0, 1, 2, 0, 2, 3 };
    for (const int index : indices)
    {
        const auto& vertex = corners[index];
        vertices_.push_back({ vertex.point.x * 2.0f / width_, vertex.point.y * 2.0f / height_,
            vertex.depth, vertex.r, vertex.g, vertex.b, vertex.a });
    }
}
void Renderer::DrawSolidRect(float x, float y, float, float size, float r, float g, float b, float a)
{
    const float half = size * 0.5f;
    const world::ScreenPoint corners[4] = {
        { x - half, y - half }, { x + half, y - half }, { x + half, y + half }, { x - half, y + half }
    };
    DrawSolidQuad(corners, r, g, b, a);
}

void Renderer::DrawSurfaceTriangles(const std::vector<SurfaceVertex>& triangles, SurfaceTransform transform)
{
    for (const auto& vertex : triangles)
        vertices_.push_back({vertex.point.x * transform.scaleX + transform.offsetX,
            vertex.point.y * transform.scaleY + transform.offsetY, vertex.depth * transform.depthScale + transform.depthOffset,
            vertex.r, vertex.g, vertex.b, vertex.a});
}
