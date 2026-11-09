#include <cmath>
#include <iostream>
#include <limits>
#include "../SimpleGame/World/EnvironmentSampleCache.h"
#include "../SimpleGame/World/TerrainCacheMath.h"
int main()
{
    int failures = 0;
    const auto check = [&](bool ok, const char* message)
    { if (!ok) { ++failures; std::cerr << "FAIL: " << message << '\n'; } };
    world::EnvironmentSampleCache cache(42, 2);
    const world::EnvironmentGenerator original(42);
    cache.Get({0,0}, false); cache.Get({16,0}, false); cache.Get({0,0}, false);
    cache.Get({32,0}, false); cache.Get({0,0}, false);
    const auto rebuilt = cache.Get({16,0}, false);
    check(cache.Hits() == 2 && cache.Misses() == 4, "LRU retains recently used samples and evicts older ones");
    check(rebuilt.height == original.Sample({16,0}).height && rebuilt.moisture == original.Sample({16,0}).moisture,
        "eviction changes performance, not terrain output");
    world::EnvironmentSampleCache cellCache(42, 4);
    const auto a = cellCache.Get({1,1}, true), b = cellCache.Get({15,15}, true);
    check(a.height == b.height && cellCache.Hits() == 1 && cellCache.Misses() == 1,
        "presented cells share a global cache key");
    cellCache.Get({8,8}, false);
    check(cellCache.Misses() == 2, "continuous and terraced samples cannot alias");
    check(world::TerrainWindowContains({}, 2000, {256,0}, 1700), "covered tile boundary reuses the same window");
    check(!world::TerrainWindowContains({}, 2000, {301,0}, 1700), "new terrain starts before its margin is exhausted");
    check(!world::TerrainWindowContains({(std::numeric_limits<std::int64_t>::min)(),0}, 8192,
        {(std::numeric_limits<std::int64_t>::max)(),0}, 0), "window distance does not overflow");
    for (const auto anchor : { world::WorldPosition{}, world::WorldPosition{-9000000000000LL,9000000000000LL} })
        for (const float zoom : { 0.0625f, 1.0f, 16.0f })
        {
            world::CameraView camera;
            camera.position = {anchor.x + 257, anchor.z - 31}; camera.offset = {0.25f,-0.49f};
            camera.width = 1280; camera.height = 720; camera.pixelsPerMeter = zoom;
            constexpr float cameraHeight = 12, height = 20, range = 10000;
            const auto transform = world::MakeTerrainViewTransform(anchor, camera, cameraHeight, range);
            const auto vertex = world::ProjectElevated(280,-16,height,1);
            const world::ScreenPoint transformed{ (vertex.x * transform.scaleX + transform.offsetX) * camera.width / 2,
                (vertex.y * transform.scaleY + transform.offsetY) * camera.height / 2 };
            const auto expected = world::ProjectElevated(23-camera.offset.x,15-camera.offset.z,height-cameraHeight,zoom);
            check(std::fabs(transformed.x - expected.x) < 0.001 && std::fabs(transformed.y - expected.y) < 0.001,
                "retained GPU transform matches projection including large coordinates and fractions");
        }
    if (!failures) std::cout << "Terrain cache tests passed.\n";
    return failures != 0;
}
