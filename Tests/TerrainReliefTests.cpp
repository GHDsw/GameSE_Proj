#include <cmath>
#include <iostream>
#include "../SimpleGame/World/TerrainRelief.h"
#include "../SimpleGame/World/ViewProjection.h"

int main()
{
    int failures = 0;
    const auto check = [&](bool condition, const char* message)
    { if (!condition) { ++failures; std::cerr << message << '\n'; } };
    check(world::TerrainReliefHeight(400.0f, 400.0f) == 0.0f, "camera-relative zero");
    check(std::fabs(world::TerrainReliefHeight(401.0f, 400.0f) - 1.0f) < 0.001f, "nearby height retains meter scale");
    float previous = -5001.0f;
    for (int height = -5000; height <= 5000; ++height)
    {
        const float result = world::TerrainReliefHeight(static_cast<float>(height), 0.0f);
        check(std::isfinite(result) && result == height, "large elevations retain their full meter scale");
        check(result >= previous, "height order is preserved"); previous = result;
    }
    check(world::TerrainReliefHeight(500.0f, 400.0f) == world::TerrainReliefHeight(100.0f, 0.0f), "height reference invariance");
    check(world::TerrainReliefHeight(1600.0f, 300.0f) - world::TerrainReliefHeight(900.0f, 300.0f)
        == world::TerrainReliefHeight(1600.0f, 800.0f) - world::TerrainReliefHeight(900.0f, 800.0f),
        "camera movement never changes the height difference between vertices");
    const int radius = world::TerrainReliefRadius(250.0f, 3200.0f, 32.0f);
    check(radius > 60 && radius * 32.0f > 250.0f * 0.8f + 3200.0f,
        "expanded visibility has no old 60-tile cap");
    const float depthRange = world::TerrainReliefDepthRange(radius, 32.0f, 3200.0f);
    for (int sign : { -1, 1 })
        check(std::fabs(world::TerrainProjectionDepth(sign * radius * 32.0f,
            sign * radius * 32.0f, -sign * 3200.0f, depthRange)) < 1.0f,
            "highest and lowest candidate vertices fit the clip depth range");
    for (int x = -10; x <= 10; ++x) for (int z = -10; z <= 10; ++z)
    {
        const float light = world::TerrainSlopeLight(static_cast<float>(x), static_cast<float>(z));
        check(std::isfinite(light) && light >= 0.45f && light <= 1.00001f, "slope light stays in range");
    }
    const auto flat = world::ProjectGround(10.0f, 20.0f, 2.0f);
    const auto raised = world::ProjectElevated(10.0f, 20.0f, 30.0f, 2.0f);
    check(flat.x == raised.x && raised.y - flat.y == 60.0f, "height projects vertically at zoom scale");
    const auto sameRay = world::ProjectElevated(20.0f, 30.0f, -10.0f, 2.0f);
    check(std::fabs(sameRay.x - flat.x) < 0.0001f && std::fabs(sameRay.y - flat.y) < 0.0001f,
        "fixed-camera depth follows a constant screen ray");
    check(world::TerrainProjectionDepth(20.0f, 30.0f, -10.0f, 1000.0f)
        > world::TerrainProjectionDepth(10.0f, 20.0f, 0.0f, 1000.0f), "farther surfaces lose the depth test on the same ray");
    if (!failures) std::cout << "Terrain relief math tests passed.\n";
    return failures ? 1 : 0;
}
