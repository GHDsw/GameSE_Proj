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
    float previous = -world::kTerrainReliefLimit;
    for (int height = -5000; height <= 5000; ++height)
    {
        const float result = world::TerrainReliefHeight(static_cast<float>(height), 0.0f);
        check(std::isfinite(result) && std::fabs(result) <= world::kTerrainReliefLimit, "bounded finite displacement");
        check(result >= previous, "height order is preserved"); previous = result;
    }
    check(world::TerrainReliefHeight(500.0f, 400.0f) == world::TerrainReliefHeight(100.0f, 0.0f), "height reference invariance");
    const float sharedVertex = 24.0f;
    const float low = world::TerrainTerraceHeight(sharedVertex, 23.0f, false);
    const float high = world::TerrainTerraceHeight(sharedVertex, 25.0f, false);
    check(std::fabs(high - low - 16.8f) < 0.001f, "adjacent bands create a readable cliff height");
    check(world::TerrainTerraceHeight(12.0f, 1.0f, false) == world::TerrainTerraceHeight(12.0f, 23.0f, false),
        "shared vertices stay continuous within a terrace band");
    check(world::TerrainTerraceHeight(0.0f, -1.0f, true) == 0.0f, "water is not terraced");
    check(std::fabs(world::TerrainTerraceHeight(-1.0f, -1.0f, false) + 17.1f) < 0.001f,
        "negative elevations use floor bands rather than truncation");
    check(!world::TerrainVisibleCliff(1.0f, 2.0f, 1.0f, 2.0f).visible, "matching edges emit no wall");
    check(!world::TerrainVisibleCliff(1.0f, 2.0f, 3.0f, 4.0f).visible, "lower facing surface emits no reversed wall");
    const auto full = world::TerrainVisibleCliff(4.0f, 4.0f, 0.0f, 0.0f);
    check(full.visible && full.start == 0.0f && full.end == 1.0f, "entire cliff is retained");
    const auto crossed = world::TerrainVisibleCliff(2.0f, -2.0f, 0.0f, 0.0f);
    const auto reversed = world::TerrainVisibleCliff(-2.0f, 2.0f, 0.0f, 0.0f);
    check(crossed.visible && crossed.end == 0.5f && reversed.visible && reversed.start == 0.5f,
        "crossing edges clip at the intersection without an inverted quad");
    check(world::TerrainTerraceBlend(256.0f, 0.0f) == 0.0f
        && world::TerrainTerraceBlend(0.0f, 256.0f) == 0.0f && world::TerrainTerraceBlend(0.0f, 0.0f) == 1.0f,
        "ramp corridors restore original slopes along either axis");
    const float ramp = world::TerrainTerraceBlend(296.0f, 0.0f);
    check(ramp > 0.0f && ramp < 1.0f, "ramp shoulders blend smoothly into terraces");
    for (int x = -10; x <= 10; ++x) for (int z = -10; z <= 10; ++z)
    {
        const float light = world::TerrainSlopeLight(static_cast<float>(x), static_cast<float>(z));
        check(std::isfinite(light) && light >= 0.45f && light <= 1.00001f, "slope light stays in range");
    }
    const auto flat = world::ProjectGround(10.0f, 20.0f, 2.0f);
    const auto raised = world::ProjectElevated(10.0f, 20.0f, 30.0f, 2.0f);
    check(flat.x == raised.x && raised.y - flat.y == 60.0f, "height projects vertically at zoom scale");
    if (!failures) std::cout << "Terrain relief math tests passed.\n";
    return failures ? 1 : 0;
}
