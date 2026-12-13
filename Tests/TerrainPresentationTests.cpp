#include <cmath>
#include <iostream>
#include <limits>
#include "../SimpleGame/World/TerrainPresentation.h"
#include "../SimpleGame/World/TerrainOcclusion.h"
#include "../SimpleGame/World/NationalAtlas.h"
#include "../SimpleGame/World/ViewProjection.h"
int main()
{
    int failures = 0;
    const auto check = [&](bool condition, const char* message)
    { if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; } };
    check(world::TerraceHeight(7.99f) == 4 && world::TerraceHeight(-0.01f) == -4,
        "positive and negative elevations use the same step contract");
    check(world::TerraceHeight(13, 1) == 13, "steps are relative to sea level");
    const world::EnvironmentGenerator terrain;
    for (const auto point : { world::WorldPosition{ 1, 1 }, world::WorldPosition{ -16, -16 },
        world::WorldPosition{ 9000000000000LL, -9000000000000LL } })
    {
        const auto center = world::TerraceCellCenter(point);
        check(world::PresentedGroundHeight(terrain, point) == world::PresentedGroundHeight(terrain, center),
            "height inside a canonical cell is constant and independent of camera");
        check(world::FloorMod(center.x, world::kTerraceCellMeters) == world::kTerraceCellMeters / 2,
            "negative and distant cells share the same world lattice");
        check(world::PresentedGroundSample(terrain, point).height == world::PresentedGroundHeight(terrain, point),
            "camera and top geometry use the same height contract");
    }
    const auto wall = world::TerraceWall(0, 0, 16, 0, 4, 12);
    check(wall[0].height == 4 && wall[1].height == 4 && wall[2].height == 12 && wall[3].height == 12,
        "wall spans the entire height difference");
    check(wall[0].x == wall[3].x && wall[0].z == wall[3].z
        && wall[1].x == wall[2].x && wall[1].z == wall[2].z,
        "wall sides are vertical rather than sloped triangles");
    const auto nearPoint = world::ProjectElevated(-4, -4, 4, 1);
    const auto farPoint = world::ProjectElevated(0, 0, 0, 1);
    check(std::abs(nearPoint.x - farPoint.x) < 0.001 && std::abs(nearPoint.y - farPoint.y) < 0.001
        && world::TerrainViewDepth(-4, -4, 4) < world::TerrainViewDepth(0, 0, 0),
        "foreground high terrain occludes a background point on the same view ray");
    const world::OcclusionTriangle tile{{{0,0}, 20}, {{16,0}, 20}, {{0,16}, 20}};
    const world::OcclusionTriangle nearEdge{{{-2,13}, 16}, {{5,13}, 16}, {{-2,15}, 16}};
    const world::OcclusionTriangle rearEdge{{{-2,13}, 25}, {{5,13}, 25}, {{-2,15}, 25}};
    const world::OcclusionTriangle touching{{{0,16}, 16}, {{16,0}, 16}, {{16,16}, 16}};
    const world::OcclusionTriangle coplanar{{{0,0}, 20}, {{16,0}, 20}, {{0,16}, 20}};
    const world::OcclusionTriangle slope{{{0,0}, 24}, {{16,0}, 20}, {{0,16}, 16}};
    const world::OcclusionTriangle nearSlope{{{1,12}, 18.5f}, {{2,12}, 18.5f}, {{1,14}, 18.5f}};
    const world::OcclusionTriangle farSlope{{{1,1}, 17}, {{2,1}, 17}, {{1,3}, 17}};
    check(world::CoversFooting(nearEdge, tile), "a foreground cliff can cover only the edge of the footing tile");
    check(!world::CoversFooting(rearEdge, tile), "overlap behind the footing keeps terrain opaque");
    check(!world::CoversFooting(touching, tile) && !world::CoversFooting(coplanar, tile),
        "shared edges and planes do not trigger fading");
    check(world::CoversFooting(farSlope, slope) && !world::CoversFooting(nearSlope, slope),
        "footing visibility compares depth along a ramp");
    for (const auto& [width, height] : {std::pair{800.0f, 800.0f}, std::pair{1400.0f, 540.0f}, std::pair{480.0f, 900.0f}})
    {
        const auto fit = wuxia::FitNationalAtlas(width, height);
        const float marker = 6.0f;
        const auto visible = [&](wuxia::AtlasGeoPoint location)
        {
            const auto point = fit.Project(location);
            return std::abs(point.x) + marker < width * 0.5f &&
                point.y - marker > -height * 0.5f && point.y + marker < height * 0.5f;
        };
        for (const auto& city : wuxia::citySites)
            check(visible({city.longitude, city.latitude}), "the entire city marker is within the atlas viewport");
        check(std::all_of(std::begin(wuxia::mainlandOutline), std::end(wuxia::mainlandOutline), visible) &&
            std::all_of(std::begin(wuxia::hainanOutline), std::end(wuxia::hainanOutline), visible),
            "the complete mainland and Hainan outlines are inside the atlas frame");
    }
    if (failures == 0) std::cout << "Terrain presentation tests passed.\n";
    return failures != 0;
}
