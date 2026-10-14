#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>

#include "../SimpleGame/World/PlayerMovement.h"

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
}

int main()
{
    TestContinuousInput();
    TestSpeedAndFrameLimit();
    if (failures == 0)
        std::cout << "Player movement tests passed.\n";
    return failures == 0 ? 0 : 1;
}
