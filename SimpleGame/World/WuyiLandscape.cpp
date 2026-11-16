#include "stdafx.h"
#include "WuyiLandscape.h"
#include "TerrainPresentation.h"

namespace world
{
namespace
{
struct LandscapeColor { float r, g, b; };
LandscapeColor Shade(LandscapeColor c, float light) { return {c.r * light, c.g * light, c.b * light}; }
LandscapeColor Mix(LandscapeColor a, LandscapeColor b, float t)
{ return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
}

WuyiLandscape::WuyiLandscape(const std::filesystem::path& asset) : Actor({}, 0, {}), map_(asset)
{
    const auto vertex = [](float x, float z, float h, LandscapeColor color)
    { return Renderer::SurfaceVertex{ProjectElevated(x, z, h, 1), TerrainViewDepth(x, z, h), color.r, color.g, color.b, 1}; };
    const auto triangle = [&](Renderer::SurfaceVertex a, Renderer::SurfaceVertex b, Renderer::SurfaceVertex c)
    {
        surface_.vertices.push_back(a); surface_.vertices.push_back(b); surface_.vertices.push_back(c);
    };
    const auto quad = [&](Renderer::SurfaceVertex a, Renderer::SurfaceVertex b,
        Renderer::SurfaceVertex c, Renderer::SurfaceVertex d)
    { triangle(a, b, c); triangle(a, c, d); };
    constexpr float cell = WuyiMap::spacing;
    surface_.vertices.reserve((WuyiMap::side - 1) * (WuyiMap::side - 1) * 6);
    for (int z = 0; z < WuyiMap::extent; z += WuyiMap::spacing)
        for (int x = 0; x < WuyiMap::extent; x += WuyiMap::spacing)
        {
            const float fx = static_cast<float>(x), fz = static_cast<float>(z);
            const float a = map_.Height(fx, fz), b = map_.Height(fx + cell, fz);
            const float c = map_.Height(fx + cell, fz + cell), d = map_.Height(fx, fz + cell);
            const float dx = (b - a + c - d) / (2 * cell), dz = (d - a + c - b) / (2 * cell);
            const float slope = std::hypot(dx, dz);
            const float cx = fx + cell * 0.5f, cz = fz + cell * 0.5f;
            const float h = (a + b + c + d) * 0.25f;
            const auto forest = Mix({0.25f, 0.39f, 0.27f}, {0.18f, 0.30f, 0.26f},
                std::clamp((h - 210) / 440, 0.0f, 1.0f));
            auto color = Mix(forest, {0.53f, 0.50f, 0.41f}, std::clamp((slope - 0.55f) / 0.85f, 0.0f, 1.0f));
            const float light = std::clamp((0.82f + 0.45f * dx - 0.32f * dz) / std::sqrt(1 + dx * dx + dz * dz),
                0.36f, 1.15f);
            color = Shade(color, light);
            if (WuyiMap::DistanceSquared(cx, cz, WuyiMap::river) < 22 * 22)
                color = Mix(color, {0.16f, 0.43f, 0.46f}, 0.85f);
            if (WuyiMap::DistanceSquared(cx, cz, WuyiMap::trail) < 11 * 11)
                color = Mix(color, {0.71f, 0.53f, 0.32f}, 0.75f);
            quad(vertex(fx, fz, a, color), vertex(fx + cell, fz, b, color),
                vertex(fx + cell, fz + cell, c, color), vertex(fx, fz + cell, d, color));
        }

    const auto terrainVertices = static_cast<GLsizei>(surface_.vertices.size());
    const auto pavilion = [&](WorldPosition point, float halfWidth, float wallHeight)
    {
        const float x = static_cast<float>(point.x), z = static_cast<float>(point.z);
        const float base = map_.Height(point), depth = halfWidth * 0.66f;
        const float eave = base + wallHeight, ridge = eave + halfWidth * 0.4f;
        constexpr LandscapeColor wood{0.58f, 0.40f, 0.27f}, tile{0.24f, 0.20f, 0.18f}, trim{0.64f, 0.25f, 0.16f};
        const float l = x - halfWidth, r = x + halfWidth, n = z - depth, s = z + depth;
        const auto wall = [&](float ax, float az, float bx, float bz, LandscapeColor tint)
        {
            quad(vertex(ax, az, base - 3, tint), vertex(bx, bz, base - 3, tint),
                vertex(bx, bz, eave, tint), vertex(ax, az, eave, tint));
        };
        wall(l, n, r, n, wood); wall(r, n, r, s, Shade(wood, 0.75f));
        wall(r, s, l, s, wood); wall(l, s, l, n, Shade(wood, 0.85f));
        const auto roof = [&](float edge, LandscapeColor tint)
        {
            quad(vertex(l - 3, edge, eave, tint), vertex(r + 3, edge, eave, tint),
                vertex(r + 1, z, ridge, tint), vertex(l - 1, z, ridge, tint));
        };
        roof(n - 4, tile); roof(s + 4, Shade(tile, 1.2f));
        triangle(vertex(l - 1, n - 2, eave, trim), vertex(l - 1, s + 2, eave, trim), vertex(l - 1, z, ridge, trim));
        triangle(vertex(r + 1, n - 2, eave, trim), vertex(r + 1, s + 2, eave, trim), vertex(r + 1, z, ridge, trim));
    };
    pavilion(WuyiMap::village, 19, 13);
    pavilion({990, 1870}, 10, 8);
    pavilion({1046, 1910}, 10, 8);
    pavilion(WuyiMap::pass, 9, 11);
    pavilion(WuyiMap::gate, 21, 20);
    pavilion({1670, 846}, 13, 13);
    pavilion({1722, 848}, 13, 13);
    const auto totalVertices = static_cast<GLsizei>(surface_.vertices.size());
    terrainCounts_.push_back(terrainVertices);
    sceneryStarts_.push_back(terrainVertices);
    sceneryCounts_.push_back(totalVertices - terrainVertices);
    combinedCounts_.push_back(totalVertices);
}

float WuyiLandscape::GroundHeight(const CameraView& camera) const
{
    return map_.Height(static_cast<float>(camera.position.x) + camera.offset.x,
        static_cast<float>(camera.position.z) + camera.offset.z);
}

bool WuyiLandscape::GroundOccluded(const CameraView& camera) const
{
    return map_.GroundOccluded(static_cast<float>(camera.position.x) + camera.offset.x,
        static_cast<float>(camera.position.z) + camera.offset.z, GroundHeight(camera));
}

void WuyiLandscape::Render(Renderer& renderer, const FloatingOrigin&, const CameraView& camera) const
{
    const float height = GroundHeight(camera);
    const auto transform = MakeTerrainViewTransform({}, camera, height, 16384);
    if (GroundOccluded(camera))
    {
        // The player's contact point is at NDC depth 0.5, which maps to
        // window depth 0.75. Leave a small gap to preserve the ground at the feet.
        const Renderer::TerrainFade fade{0.75f - 2 * transform.depthScale, 48, 112, 0.28f};
        renderer.DrawRetainedSurface(surface_, sceneryStarts_, sceneryCounts_, transform, false);
        renderer.DrawRetainedSurface(surface_, terrainStarts_, terrainCounts_, transform, false, &fade);
    }
    else renderer.DrawRetainedSurface(surface_, terrainStarts_, combinedCounts_, transform, false);

    if (!destination_) return;
    const float x = LocalDifference(destination_->x, camera.position.x) - camera.offset.x;
    const float z = LocalDifference(destination_->z, camera.position.z) - camera.offset.z;
    const auto target = ProjectElevated(x, z, map_.Height(*destination_) - height, camera.pixelsPerMeter);
    const float mx = (std::max)(8.0f, camera.width * 0.5f - 24), my = (std::max)(8.0f, camera.height * 0.5f - 48);
    const float scale = (std::max)({1.0f, std::abs(target.x) / mx, std::abs(target.y) / my});
    const float px = target.x / scale, py = target.y / scale + 32;
    const ScreenPoint marker[]{{px - 7, py}, {px, py + 7}, {px + 7, py}, {px, py - 7}};
    renderer.DrawSolidQuad(marker, 1, 0.77f, 0.33f, 1);
}
}
