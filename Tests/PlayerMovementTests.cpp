#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

#include "../SimpleGame/World/PlayerMovement.h"
#include "../SimpleGame/World/ViewProjection.h"
#include "../SimpleGame/World/WorldCoordinates.h"

namespace
{
int failures = 0;

void Check(bool condition, const char* description)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}

world::MovementStep MoveForOneSecond(world::MovementInput input,
    double pixelsPerMeter)
{
    world::MovementState state;
    world::MovementStep total;
    for (int frame = 0; frame < 60; ++frame)
    {
        const world::MovementStep step = world::AdvanceMovement(
            state, input, 1.0 / 60.0, pixelsPerMeter);
        total.x += step.x;
        total.z += step.z;
    }
    return total;
}

void TestContinuousInput()
{
    world::MovementState state;
    world::MovementInput input;
    input.forward = true;
    const world::MovementStep first = world::AdvanceMovement(
        state, input, 0.016, 4.0);
    Check(first.x > 0 && first.z > 0,
        "movement starts on the first sampled frame");

    input.forward = false;
    input.right = true;
    const world::MovementStep right = MoveForOneSecond(input, 4.0);
    Check(right.x > 0 && right.z < 0,
        "right input follows the quarter-view ground axis");

    input.forward = true;
    const world::MovementStep diagonal = MoveForOneSecond(input, 4.0);
    const world::MovementStep forward = MoveForOneSecond(
        world::MovementInput{ true, false, false, false, false }, 4.0);
    Check(diagonal.x > 0 && diagonal.z == 0,
        "simultaneous forward and right inputs move diagonally on screen");
    Check(std::abs(std::hypot(static_cast<double>(diagonal.x), diagonal.z)
        - std::hypot(static_cast<double>(forward.x), forward.z)) < 2.0,
        "diagonal movement is normalized to walking speed");

    input.backward = true;
    input.left = true;
    const world::MovementStep cancelled = MoveForOneSecond(input, 4.0);
    Check(cancelled.x == 0 && cancelled.z == 0,
        "opposite key pairs cancel without movement");
}

void TestSpeedAndFrameLimit()
{
    world::MovementInput input;
    input.forward = true;
    const world::MovementStep walk = MoveForOneSecond(input, 4.0);
    input.running = true;
    const world::MovementStep run = MoveForOneSecond(input, 4.0);
    Check(std::abs(run.x - 8 * walk.x) <= 4
        && std::abs(run.z - 8 * walk.z) <= 4,
        "Shift multiplies continuous movement speed by eight");

    input.running = false;
    const world::MovementStep zoomedOut = MoveForOneSecond(input, 0.5);
    Check(std::abs(zoomedOut.x - 8 * walk.x) <= 4,
        "world movement scales with map zoom");

    world::MovementState state;
    const world::MovementStep delayed = world::AdvanceMovement(
        state, input, 1.0, 4.0);
    Check(delayed.x < 3 && delayed.z < 3,
        "a delayed frame cannot cause a one-second movement jump");
}

void TestFractionalCamera()
{
    const auto maximum = (std::numeric_limits<std::int64_t>::max)();
    const auto minimum = (std::numeric_limits<std::int64_t>::min)();
    for (const world::WorldPosition start : { world::WorldPosition{ 127, -128 },
        world::WorldPosition{ maximum - 1024, minimum + 1024 } })
    {
        world::WorldPosition position = start;
        world::MovementState movement;
        world::FloatingOrigin origin;
        const auto project = [&](float zoom)
        {
            origin.Rebase(position);
            origin.SetCameraOffset(static_cast<float>(movement.remainderX),
                static_cast<float>(movement.remainderZ));
            float x = 0.0f, z = 0.0f, cx = 0.0f, cz = 0.0f;
            Check(origin.TryToLocal(start, x, z) && origin.TryCameraToLocal(position, cx, cz),
                "fractional camera remains local at chunk boundaries and int64 limits");
            const auto point = world::ProjectGround(x - cx, z - cz, zoom);
            float px = 0.0f, pz = 0.0f;
            Check(origin.TryToLocal(position, px, pz), "player render position is local");
            const auto ground = world::ProjectGround(x - px, z - pz, zoom,
                { static_cast<float>(movement.remainderX), static_cast<float>(movement.remainderZ) });
            Check(std::fabs(ground.x - point.x) < 0.01f && std::fabs(ground.y - point.y) < 0.01f,
                "terrain/road and Actor camera correction remain aligned");
            const auto player = world::ProjectGround(px + static_cast<float>(movement.remainderX) - cx,
                pz + static_cast<float>(movement.remainderZ) - cz, zoom);
            Check(std::fabs(player.x) < 0.001f && std::fabs(player.y) < 0.001f,
                "player and camera share the same fractional center");
            return point;
        };
        for (const float zoom : { 4.0f, 8.0f, 16.0f })
            for (const world::MovementInput input : {
                world::MovementInput{ false, false, false, true, false },
                world::MovementInput{ true, false, false, false, false },
                world::MovementInput{ false, false, true, false, false },
                world::MovementInput{ false, true, false, false, false },
                world::MovementInput{ true, false, false, true, false },
                world::MovementInput{ false, true, true, false, true } })
                for (int frame = 0; frame < 120; ++frame)
                {
                    const auto before = project(zoom);
                    const double dt = frame % 2 == 0 ? 0.016 : 0.017;
                    const auto step = world::AdvanceMovement(movement, input, dt, zoom);
                    world::WorldPosition next;
                    Check(world::TryMove(position, step.x, step.z, next), "movement fixture stays in range");
                    position = next;
                    const auto after = project(zoom);
                    const int forward = static_cast<int>(input.forward) - static_cast<int>(input.backward);
                    const int right = static_cast<int>(input.right) - static_cast<int>(input.left);
                    const double length = std::hypot(static_cast<double>(forward), static_cast<double>(right));
                    const double distance = 240.0 * (input.running ? 8.0 : 1.0) * dt / zoom;
                    const auto expected = world::ProjectGround(
                        static_cast<float>((forward + right) * distance / (std::sqrt(2.0) * length)),
                        static_cast<float>((forward - right) * distance / (std::sqrt(2.0) * length)), zoom);
                    Check(std::fabs((after.x - before.x) + expected.x) < 0.01f
                        && std::fabs((after.y - before.y) + expected.y) < 0.01f,
                        "fractional rendering eliminates quantized jumps and off-axis direction-change wobble");
                }
        const auto stopped = movement;
        const auto before = project(16.0f);
        const auto step = world::AdvanceMovement(movement, {}, 0.016, 16.0);
        const auto after = project(16.0f);
        Check(step.x == 0 && step.z == 0 && before.x == after.x && before.y == after.y
            && stopped.remainderX == movement.remainderX && stopped.remainderZ == movement.remainderZ,
            "releasing input retains fractional position without a snap");
        movement = {};
        origin.SetCameraOffset(0.0f, 0.0f);
        float x = 0.0f, z = 0.0f, cx = 0.0f, cz = 0.0f;
        Check(origin.TryToLocal(position, x, z) && origin.TryCameraToLocal(position, cx, cz)
            && x == cx && z == cz, "teleport/reset can explicitly clear the presentation offset");
    }
}
}

int main()
{
    TestContinuousInput();
    TestSpeedAndFrameLimit();
    TestFractionalCamera();
    if (failures == 0)
        std::cout << "Player movement tests passed.\n";
    return failures == 0 ? 0 : 1;
}
