#include <cmath>
#include <iostream>
#include <limits>
#include "../SimpleGame/World/TerrainPresentation.h"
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
    if (failures == 0) std::cout << "Terrain presentation tests passed.\n";
    return failures != 0;
}
