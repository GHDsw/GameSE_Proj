#include <algorithm>
#include <cmath>
#include <iostream>
#include <queue>
#include <vector>
#include "../SimpleGame/World/Terrain.h"
#include "../SimpleGame/World/TerrainSurvey.h"

int main()
{
    int failures = 0;
    const auto check = [&](bool value, const char* text)
    { if (!value) { ++failures; std::cerr << "FAIL: " << text << '\n'; } };
    world::TerrainShapeFields fields;
    fields.continentalness = 0.4f; fields.erosion = 0.2f; fields.peaksAndValleys = 0.9f;
    const float plain = world::EvaluateContinentalHeight(fields);
    fields.largeDetail = 1; fields.smallDetail = -1;
    check(world::EvaluateContinentalHeight(fields) == plain, "detail cannot add hills outside mountain zones");
    fields.mountainZone = 1;
    check(world::EvaluateContinentalHeight(fields) > plain + 300, "mountains rise inside their assigned zone");
    fields.continentalness = -0.1f;
    const float shore = world::EvaluateContinentalHeight(fields);
    fields.largeDetail = -1; fields.smallDetail = 1; fields.peaksAndValleys = -1;
    check(world::EvaluateContinentalHeight(fields) == shore, "local relief cannot fragment the continental coastline");

    world::TerrainGenerator terrain;
    constexpr int side = 128;
    std::vector<unsigned char> land(side * side), visited(side * side);
    int landCount = 0, plains = 0, mountain = 0;
    for (int z = 0; z < side; ++z) for (int x = 0; x < side; ++x)
    {
        const world::WorldPosition p{ (x - side / 2) * 16384LL + 233, (z - side / 2) * 16384LL + 547 };
        const auto sample = terrain.Sample(p);
        const auto center = world::TerrainCellCenter(p);
        const auto shape = terrain.SampleShapeFields(center);
        const float expected = world::TerraceTerrainHeight(world::EvaluateContinentalHeight(shape), terrain.WaterLevel());
        check(expected == sample.elevationMeters && expected == terrain.ElevationAt(p), "height queries share the continental terrace data");
        check(terrain.ElevationAt({ center.x - 15, center.z - 15 }) == expected
            && terrain.ElevationAt({ center.x + 15, center.z + 15 }) == expected, "canonical cell tops remain flat");
        check(std::isfinite(expected) && std::fabs(expected) < terrain.ElevationMagnitudeBound(), "visibility envelope covers the new terrain");
        if (!sample.ocean)
        {
            land[z * side + x] = 1; ++landCount;
            if (sample.mountainZone < 0.01f) ++plains;
            if (sample.mountainZone > 0.05f) ++mountain;
        }
    }
    int largest = 0, largestWidth = 0, largestDepth = 0, components = 0;
    for (int start = 0; start < side * side; ++start)
    {
        if (!land[start] || visited[start]) continue;
        ++components;
        std::queue<int> queue; queue.push(start); visited[start] = 1;
        int count = 0, xmin = side, xmax = 0, zmin = side, zmax = 0;
        while (!queue.empty())
        {
            const int at = queue.front(); queue.pop(); ++count;
            const int x = at % side, z = at / side;
            xmin = (std::min)(xmin, x); xmax = (std::max)(xmax, x);
            zmin = (std::min)(zmin, z); zmax = (std::max)(zmax, z);
            constexpr int dx[] = { -1, 1, 0, 0 }, dz[] = { 0, 0, -1, 1 };
            for (int i = 0; i < 4; ++i)
            {
                const int nx = x + dx[i], nz = z + dz[i];
                if (nx < 0 || nz < 0 || nx >= side || nz >= side) continue;
                const int next = nz * side + nx;
                if (!land[next] || visited[next]) continue;
                visited[next] = 1; queue.push(next);
            }
        }
        if (count > largest) { largest = count; largestWidth = xmax - xmin + 1; largestDepth = zmax - zmin + 1; }
    }
    check(landCount > side * side / 5 && landCount < side * side * 4 / 5, "survey contains both substantial land and ocean");
    check(largest * 10 > landCount * 3 && largestWidth >= 16 && largestDepth >= 16, "survey contains a broad connected continent");
    check(plains * 2 > landCount, "most sampled land is outside mountain zones");
    check(mountain > 0 && mountain * 100 < landCount * 40, "mountain zones occupy a limited portion of sampled land");
    const auto landmarks = world::SurveyTerrain(terrain);
    check(landmarks[0].found && landmarks[1].found && landmarks[3].found && landmarks[4].found,
        "actual-world survey finds a plain, mountain zone, coast and ocean");
    std::cout << "Continental survey | land " << landCount << '/' << side * side << " | plains " << plains
        << " | mountain-zone " << mountain << " | components " << components << " | largest " << largest
        << " | span km " << largestWidth * 16.384 << 'x' << largestDepth * 16.384 << '\n';
    for (std::size_t i = 0; i < landmarks.size(); ++i)
        if (landmarks[i].found) std::cout << "Landmark " << i << " | " << landmarks[i].position.x << ',' << landmarks[i].position.z << '\n';
    if (!failures) std::cout << "Continental terrain tests passed.\n";
    return failures ? 1 : 0;
}
