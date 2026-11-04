#include "stdafx.h"

#include "TerrainDebugView.h"
#include "CityPlacement.h"

#include <algorithm>
#include <cstdint>

#include "ViewProjection.h"

namespace world
{
namespace
{
struct Color
{
    float r;
    float g;
    float b;
};

float Clamp01(float value)
{
    return (std::max)(0.0f, (std::min)(1.0f, value));
}

Color BiomeColor(const TerrainSample& sample)
{
    if (sample.ocean || sample.river)
        return { 0.04f, 0.25f, 0.55f };
    switch (sample.biome)
    {
    case BiomeType::Desert: return { 0.55f, 0.42f, 0.25f };
    case BiomeType::DryPlain: return { 0.42f, 0.37f, 0.25f };
    case BiomeType::Grassland: return { 0.24f, 0.49f, 0.28f };
    case BiomeType::Forest: return { 0.10f, 0.36f, 0.22f };
    case BiomeType::Mountain: return { 0.48f, 0.48f, 0.49f };
    case BiomeType::Wetland: return { 0.14f, 0.39f, 0.39f };
    case BiomeType::Coastal: return { 0.50f, 0.53f, 0.40f };
    }
    return { 1.0f, 0.0f, 1.0f };
}

Color SampleColor(const TerrainSample& sample, TerrainViewMode mode)
{
    if (mode == TerrainViewMode::MountainZone)
        return { sample.mountainZone, sample.mountainZone, sample.mountainZone };
    if (mode == TerrainViewMode::Continentalness || mode == TerrainViewMode::Erosion
        || mode == TerrainViewMode::PeaksAndValleys)
    {
        const float value = mode == TerrainViewMode::Continentalness ? 0.5f + 0.5f * sample.continentalness
            : mode == TerrainViewMode::Erosion ? sample.erosion : 0.5f + 0.5f * sample.peaksAndValleys;
        const float gray = Clamp01(value);
        return { gray, gray, gray };
    }
    if (mode == TerrainViewMode::Elevation)
    {
        if (sample.ocean)
            return { 0.04f, 0.12f, 0.35f };
        const float height = Clamp01((sample.elevationMeters + 80.0f) / 1100.0f);
        return { 0.12f + 0.78f * height,
            0.12f + 0.78f * height, 0.12f + 0.78f * height };
    }
    if (mode == TerrainViewMode::Moisture)
    {
        if (sample.ocean || sample.river)
            return { 0.02f, 0.25f, 0.62f };
        return { 0.45f * (1.0f - sample.moisture),
            0.20f + 0.50f * sample.moisture,
            0.12f + 0.47f * sample.moisture };
    }
    if (mode == TerrainViewMode::Temperature)
        return { 0.08f + 0.75f * sample.temperature,
            0.25f + 0.30f * (1.0f - sample.temperature),
            0.75f * (1.0f - sample.temperature) };
    if (mode == TerrainViewMode::Resources)
        return { 0.10f + 0.75f * sample.resources,
            0.12f + 0.53f * sample.resources, 0.11f };
    if (mode == TerrainViewMode::Hazard)
        return { 0.10f + 0.85f * sample.hazard,
            0.37f * (1.0f - sample.hazard),
            0.20f * (1.0f - sample.hazard) };
    if (mode == TerrainViewMode::HumanEnvironment)
    {
        if (sample.ocean)
            return { 0.04f, 0.12f, 0.35f };
        switch (sample.environment)
        {
        case EnvironmentType::IndustrialPolluted: return { 0.42f, 0.40f, 0.32f };
        case EnvironmentType::NuclearWasteland: return { 0.70f, 0.12f, 0.16f };
        case EnvironmentType::AbandonedAgriculture: return { 0.57f, 0.50f, 0.15f };
        case EnvironmentType::MegaLandfill: return { 0.36f, 0.22f, 0.42f };
        case EnvironmentType::CorporateTerritory: return { 0.12f, 0.55f, 0.67f };
        case EnvironmentType::Natural: break;
        }
    }
    return BiomeColor(sample);
}

void DrawGroundQuad(Renderer& renderer, float x0, float z0, float x1, float z1,
    float pixelsPerMeter, int viewportSize, Color color, GroundOffset cameraOffset)
{
    const ScreenPoint corners[4] = {
        ProjectGround(x0, z0, pixelsPerMeter, cameraOffset),
        ProjectGround(x1, z0, pixelsPerMeter, cameraOffset),
        ProjectGround(x1, z1, pixelsPerMeter, cameraOffset),
        ProjectGround(x0, z1, pixelsPerMeter, cameraOffset)
    };
    if (IntersectsViewport(corners, viewportSize, viewportSize))
        renderer.DrawSolidQuad(corners, color.r, color.g, color.b, 1.0f);
}

void DrawMacroBoundary(Renderer& renderer, WorldPosition focus,
    float pixelsPerMeter, int viewportSize, GroundOffset cameraOffset)
{
    if (pixelsPerMeter > 0.1f)
        return;

    const float originX = static_cast<float>(FloorMod(focus.x, kMacroRegionSize));
    const float originZ = static_cast<float>(FloorMod(focus.z, kMacroRegionSize));
    const float size = static_cast<float>(kMacroRegionSize);
    const float width = 2.0f / pixelsPerMeter;
    const Color line = { 0.58f, 0.78f, 0.87f };
    for (int i = -1; i <= 2; ++i)
    {
        const float x = i * size - originX;
        const float z = i * size - originZ;
        DrawGroundQuad(renderer, x, -size - originZ, x + width,
            2.0f * size - originZ, pixelsPerMeter, viewportSize, line, cameraOffset);
        DrawGroundQuad(renderer, -size - originX, z,
            2.0f * size - originX, z + width, pixelsPerMeter, viewportSize,
            line, cameraOffset);
    }
}
}

void TerrainDebugView::Render(Renderer& renderer, const TerrainGenerator& terrain,
    WorldPosition focus, float pixelsPerMeter, int viewportSize,
    TerrainViewMode mode, const CityGenerator* cities, GroundOffset cameraOffset) const
{
    std::int64_t tileSize = 128;
    while (tileSize > 32 && tileSize * pixelsPerMeter > 64.0f)
        tileSize /= 2;
    while (tileSize < 16384 && tileSize * pixelsPerMeter < 20.0f)
        tileSize *= 2;
    if (mode == TerrainViewMode::CityScore)
        tileSize = (std::max)(tileSize, std::int64_t{ 2048 });

    const GridCoordinate tile = GridAt(focus, tileSize);
    const std::int64_t offsetX = FloorMod(focus.x, tileSize);
    const std::int64_t offsetZ = FloorMod(focus.z, tileSize);
    const int radius = (std::min)(60, static_cast<int>(
        viewportSize * 0.80f / (tileSize * pixelsPerMeter)) + 2);

    for (int dz = -radius; dz <= radius; ++dz)
    {
        for (int dx = -radius; dx <= radius; ++dx)
        {
            const std::int64_t localX = dx * tileSize - offsetX;
            const std::int64_t localZ = dz * tileSize - offsetZ;
            const float x0 = static_cast<float>(localX);
            const float z0 = static_cast<float>(localZ);
            const float x1 = static_cast<float>(localX + tileSize);
            const float z1 = static_cast<float>(localZ + tileSize);
            const ScreenPoint corners[4] = {
                ProjectGround(x0, z0, pixelsPerMeter, cameraOffset),
                ProjectGround(x1, z0, pixelsPerMeter, cameraOffset),
                ProjectGround(x1, z1, pixelsPerMeter, cameraOffset),
                ProjectGround(x0, z1, pixelsPerMeter, cameraOffset)
            };
            if (!IntersectsViewport(corners, viewportSize, viewportSize))
                continue;

            WorldPosition position;
            if (!TryAdd(focus.x, localX + tileSize / 2, position.x)
                || !TryAdd(focus.z, localZ + tileSize / 2, position.z))
                continue;

            Color color;
            if (mode == TerrainViewMode::CityScore && cities)
            {
                const CityScore site = cities->EvaluateSite(position);
                color = site.viable
                    ? Color{ 0.62f * (1.0f - site.total),
                        0.10f + 0.75f * site.total, 0.12f }
                    : Color{ 0.08f, 0.09f, 0.12f };
            }
            else
                color = SampleColor(terrain.Sample(position), mode);
            renderer.DrawSolidQuad(corners, color.r, color.g, color.b, 1.0f);
        }
    }
    DrawMacroBoundary(renderer, focus, pixelsPerMeter, viewportSize, cameraOffset);
}
}
