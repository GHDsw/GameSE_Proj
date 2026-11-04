#include <cmath>
#include <iostream>
#include <limits>
#include "../SimpleGame/World/PlayerMovement.h"
#include "../SimpleGame/World/GridView.h"

namespace
{
int failures = 0;
void Check(bool condition, const char* name)
{ if (!condition) { ++failures; std::cerr << "FAIL: " << name << '\n'; } }
world::ScreenPoint Simulate(world::MovementInput input, int frames, double zoom)
{
    world::MovementState state;
    double x = 0, z = 0;
    for (int i = 0; i < frames; ++i)
    {
        const auto step = world::AdvanceMovement(state, input, 1.0 / frames, zoom);
        x += step.x; z += step.z;
    }
    return world::ProjectGround(static_cast<float>(x + state.remainderX),
        static_cast<float>(z + state.remainderZ), static_cast<float>(zoom));
}
void TestMovement()
{
    for (const double zoom : { 0.0078125, 4.0, 16.0 })
        for (const int frames : { 30, 60, 144 })
        {
            const auto up = Simulate({ true }, frames, zoom);
            const auto right = Simulate({ false, false, false, true }, frames, zoom);
            const auto diagonal = Simulate({ true, false, false, true }, frames, zoom);
            Check(std::abs(up.x) < 0.001 && std::abs(up.y - 240) < 0.001, "W stays vertical at every zoom and frame rate");
            Check(std::abs(right.y) < 0.001 && std::abs(right.x - 240) < 0.001, "D stays horizontal");
            Check(std::abs(std::hypot(diagonal.x, diagonal.y) - 240) < 0.001, "diagonal speed is normalized in screen space");
        }
    const auto run = Simulate({ true, false, false, false, true }, 60, 16);
    Check(std::abs(run.y - 1920) < 0.001, "Shift multiplies speed by eight");
    world::MovementState state;
    const auto initial = world::AdvanceMovement(state, { false, false, false, true }, 1.0 / 144, 16);
    Check(initial.x == 0 && initial.z == 0 && std::abs(state.remainderX) > 0,
        "first sub-meter movement survives instead of waiting for a key repeat");
    const auto previous = state;
    const auto idle = world::AdvanceMovement(state, {}, 1.0 / 60, 16);
    Check(idle.x == 0 && idle.z == 0 && state.remainderX == previous.remainderX
        && state.remainderZ == previous.remainderZ, "releasing input preserves fractional position");
    Check(world::AdvanceMovement(state, { true, true, true, true }, 0.01, 16).x == 0,
        "opposite directions cancel");
    world::MovementState slow, clamped;
    const auto a = world::AdvanceMovement(slow, { true }, 5, 4);
    const auto b = world::AdvanceMovement(clamped, { true }, 0.05, 4);
    Check(a.x == b.x && a.z == b.z, "long frame does not teleport the player");

    world::WorldPosition position{ 127, -129 };
    state = {};
    world::FloatingOrigin origin;
    double lastY = 0;
    for (int frame = 1; frame <= 300; ++frame)
    {
        const auto step = world::AdvanceMovement(state, { true }, 1.0 / 144, 16);
        Check(world::TryMove(position, step.x, step.z, position), "movement coordinate remains representable");
        origin.Rebase(position);
        const auto screen = world::ProjectGround(static_cast<float>(position.x - 127 + state.remainderX),
            static_cast<float>(position.z + 129 + state.remainderZ), 16);
        Check(std::abs(screen.x) < 0.001 && std::abs((screen.y - lastY) - 240.0 / 144) < 0.002,
            "continuous rendering has no lateral shake across chunk and negative-coordinate boundaries");
        lastY = screen.y;
    }
}
void TestGrid()
{
    for (const float zoom : { 0.0078125f, 0.03125f, 0.125f, 4.0f, 16.0f })
        for (const auto position : { world::WorldPosition{ 0, 0 }, world::WorldPosition{ -129, 127 },
            world::WorldPosition{ 9000000000000LL, -9000000000000LL } })
            for (const auto size : { world::ScreenPoint{ 800, 800 }, world::ScreenPoint{ 1920, 1080 } })
            {
                world::CameraView camera{ position, { -0.49f, 0.49f }, zoom,
                    static_cast<int>(size.x), static_cast<int>(size.y) };
                const auto bounds = world::VisibleGrid(camera);
                const auto candidates = (bounds.maximumX - bounds.minimumX + 1)
                    * (bounds.maximumZ - bounds.minimumZ + 1);
                Check(candidates > 0 && candidates < 20000, "zoomed-out diagnostic grid has bounded work");
                for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
                {
                    const auto ground = world::UnprojectGround({ x * size.x * 0.5f, y * size.y * 0.5f }, zoom);
                    const int tileX = static_cast<int>(std::floor((ground.x + world::FloorMod(position.x, bounds.spacing) + camera.offset.x) / bounds.spacing));
                    const int tileZ = static_cast<int>(std::floor((ground.z + world::FloorMod(position.z, bounds.spacing) + camera.offset.z) / bounds.spacing));
                    Check(tileX >= bounds.minimumX && tileX <= bounds.maximumX
                        && tileZ >= bounds.minimumZ && tileZ <= bounds.maximumZ,
                        "viewport corners and edges remain covered at every zoom and aspect ratio");
                }
            }
}
}
int main()
{
    TestMovement(); TestGrid();
    if (failures == 0) std::cout << "V3 movement and viewport tests passed.\n";
    return failures != 0;
}
