#include "stdafx.h"
#include "CityRouteOverlay.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <utility>

namespace world
{
void CityRouteOverlay::SetSurvey(const CitySiteSurvey& survey)
{
    lines_.clear();
    strips_.clear();
    using PlotKey = std::pair<std::int64_t, std::int64_t>;
    constexpr ActorColor boundary{0.30f, 0.95f, 0.46f, 1};
    constexpr ActorColor lotBoundary{0.84f, 0.54f, 1, 1};
    constexpr int half = kCityPlotMeters / 2;
    constexpr int inset = half - 1;
    for (const auto& site : survey.sites)
    {
        for (const auto& lot : site.lots)
        {
            const auto a = lot.minimum;
            const WorldPosition c{lot.maximum.x - 1, lot.maximum.z - 1};
            const WorldPosition b{c.x, a.z}, d{a.x, c.z};
            AddLine({a, b, lotBoundary});
            AddLine({b, c, lotBoundary});
            AddLine({c, d, lotBoundary});
            AddLine({d, a, lotBoundary});
        }
        std::set<PlotKey> plots;
        for (const auto point : site.plots)
        {
            const auto cell = GridAt(point, kCityPlotMeters);
            plots.emplace(cell.x, cell.z);
        }
        for (const auto point : site.plots)
        {
            const auto cell = GridAt(point, kCityPlotMeters);
            constexpr std::array<std::pair<int, int>, 4> directions{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
            for (const auto& [dx, dz] : directions)
            {
                if (plots.count({cell.x + dx, cell.z + dz})) continue;
                WorldPosition from, to;
                if (TryMove(point, dx * inset - dz * half, dz * inset - dx * half, from)
                    && TryMove(point, dx * inset + dz * half, dz * inset + dx * half, to))
                    AddLine({from, to, boundary});
            }
        }
    }
    const auto addRoad = [&](const CityConnection& connection)
    {
        auto strips = BuildCityRoadStrips(connection);
        strips_.insert(strips_.end(), strips.begin(), strips.end());
    };
    for (const auto& connection : survey.connections) addRoad(connection);
    for (const auto& site : survey.sites)
        for (const auto& road : site.internalRoads) addRoad(road);
}

void CityRouteOverlay::AddLine(Line line)
{
    const auto dx = line.to.x - line.from.x, dz = line.to.z - line.from.z;
    line.cuts = {0, 1};
    // Split at cell edges and at the diagonal between the two ground triangles.
    for (const auto& [start, delta] : {std::pair{line.from.x, dx}, std::pair{line.from.z, dz},
        std::pair{FloorMod(line.from.x, kTerraceCellMeters) - FloorMod(line.from.z, kTerraceCellMeters), dx - dz}})
    {
        if (!delta) continue;
        const auto low = delta > 0 ? start : start + delta;
        const auto span = std::abs(delta);
        for (auto distance = kTerraceCellMeters - FloorMod(low, kTerraceCellMeters);
            distance < span; distance += kTerraceCellMeters)
        {
            const auto along = static_cast<double>(distance) / span;
            line.cuts.push_back(delta > 0 ? along : 1 - along);
        }
    }
    std::sort(line.cuts.begin(), line.cuts.end());
    line.cuts.erase(std::unique(line.cuts.begin(), line.cuts.end()), line.cuts.end());
    lines_.push_back(std::move(line));
}

void CityRouteOverlay::Render(Renderer& renderer, const FloatingOrigin&, const CameraView& camera) const
{
    if (!environment_.Visible() || (lines_.empty() && strips_.empty())) return;
    const auto transform = environment_.SurfaceTransform(camera.position, camera);
    const float cameraHeight = environment_.CameraHeight();
    const auto vertex = [&](WorldPosition position, float elevation, ActorColor color)
    {
        const float x = LocalDifference(position.x, camera.position.x) - camera.offset.x;
        const float z = LocalDifference(position.z, camera.position.z) - camera.offset.z;
        const auto point = ProjectElevated(x, z, elevation - cameraHeight, camera.pixelsPerMeter);
        constexpr float depthBias = 0.25f;
        const float depth = (TerrainViewDepth(x, z, elevation - cameraHeight) - depthBias)
            * transform.depthScale + 0.5f;
        return Renderer::SurfaceVertex{point, depth, color.red, color.green, color.blue, color.alpha};
    };
    const auto draw = [&](Renderer::SurfaceVertex a, Renderer::SurfaceVertex b, float width)
    {
        const float dx = b.point.x - a.point.x, dy = b.point.y - a.point.y;
        const float length = std::hypot(dx, dy);
        if (length < 0.001f) return;
        const float x = -dy / length * width * 0.5f, y = dx / length * width * 0.5f;
        auto a2 = a, b2 = b;
        a.point.x += x; a.point.y += y;
        b.point.x += x; b.point.y += y;
        a2.point.x -= x; a2.point.y -= y;
        b2.point.x -= x; b2.point.y -= y;
        const ScreenPoint bounds[]{a.point, b.point, b2.point, a2.point};
        if (IntersectsView(bounds, camera)) renderer.DrawSurfaceQuad({a, b, b2, a2});
    };

    const auto range = static_cast<std::int64_t>(
        (camera.width + camera.height) / camera.pixelsPerMeter + 1152);
    for (const auto& strip : strips_)
    {
        if (!TerrainWindowContains(camera.position, range, strip.corners.front(), 0)
            && !TerrainWindowContains(camera.position, range, strip.corners[1], 0)) continue;
        std::array<Renderer::SurfaceVertex, 4> vertices;
        constexpr ActorColor road{0.23f, 0.86f, 1, 1}, ramp{1, 0.53f, 0.24f, 1}, deck{1, 0.86f, 0.28f, 1};
        const bool bridge = strip.kind == CityConnectionKind::Bridge;
        const auto color = bridge ? deck : strip.kind == CityConnectionKind::Ramp ? ramp : road;
        bool loaded = true;
        for (std::size_t i = 0; i < vertices.size(); ++i)
        {
            EnvironmentSample ground;
            if (!environment_.TrySample(strip.corners[i], ground))
            {
                loaded = false;
                break;
            }
            const float height = strip.heights[i == 1 || i == 2] + (bridge ? 0 : ground.height);
            vertices[i] = vertex(strip.corners[i], height, color);
        }
        if (!loaded) continue;
        const ScreenPoint bounds[]{vertices[0].point, vertices[1].point, vertices[2].point, vertices[3].point};
        if (IntersectsView(bounds, camera)) renderer.DrawSurfaceQuad(vertices);
    }
    for (const auto& line : lines_)
    {
        if (!TerrainWindowContains(camera.position, range, line.from, 0)
            && !TerrainWindowContains(camera.position, range, line.to, 0)) continue;
        // Split at cell boundaries so an annotation follows each flat terrace independently.
        const auto dx = line.to.x - line.from.x, dz = line.to.z - line.from.z;
        const auto& cuts = line.cuts;
        const auto pointAt = [&](double t)
        { return WorldPosition{line.from.x + std::llround(dx * t), line.from.z + std::llround(dz * t)}; };
        for (std::size_t i = 1; i < cuts.size(); ++i)
        {
            const auto from = pointAt(cuts[i - 1]), to = pointAt(cuts[i]);
            EnvironmentSample a, b;
            if (environment_.Terraced())
            {
                if (!environment_.TrySample(pointAt((cuts[i - 1] + cuts[i]) * 0.5), a)) continue;
                b = a;
            }
            else if (!environment_.TrySample(from, a) || !environment_.TrySample(to, b)) continue;
            draw(vertex(from, a.height, line.color), vertex(to, b.height, line.color), line.width);
        }
    }
}
}
