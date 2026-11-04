#include <cmath>
#include <iostream>
#include <limits>
#include "../SimpleGame/World/ContinuousMovement.h"
#include "../SimpleGame/World/ViewProjection.h"

int main()
{
    int failures = 0;
    const auto check = [&](bool value, const char* message)
    { if (!value) { ++failures; std::cerr << message << '\n'; } };
    const auto pixels = [](world::MovementVelocity v) { return world::ProjectGround(static_cast<float>(v.x), static_cast<float>(v.z), 1); };
    for (int mask = 1; mask < 16; ++mask)
    {
        const world::MovementInput input{ (mask & 1) != 0, (mask & 2) != 0, (mask & 4) != 0, (mask & 8) != 0, false };
        const auto v = world::ScreenMovementVelocity(input, 1);
        const auto point = pixels(v);
        const bool cancelled = input.left == input.right && input.up == input.down;
        check(cancelled ? std::hypot(point.x, point.y) < 0.001f : std::fabs(std::hypot(point.x, point.y) - 180) < 0.001f,
            "opposing keys cancel; diagonals have the same screen speed");
    }
    const auto up = world::ScreenMovementVelocity({ false, false, true, false, false }, 4);
    const auto right = world::ScreenMovementVelocity({ false, true, false, false, false }, 4);
    check(std::fabs(pixels(up).x) < 0.00001f && std::fabs(pixels(right).y) < 0.00001f,
        "cardinal input never drifts off its screen axis");
    const auto sprint = world::ScreenMovementVelocity({ false, false, true, false, true }, 4);
    check(sprint.x == up.x * 8 && sprint.z == up.z * 8, "holding shift multiplies speed by eight");
    world::ContinuousMovement first, second;
    first.Reset({ -1000, 2000 }); second.Reset({ -1000, 2000 });
    for (int i = 0; i < 60; ++i) first.Advance(up, 1.0 / 60);
    for (int i = 0; i < 144; ++i) second.Advance(up, 1.0 / 144);
    const double a = first.Position().x + first.FractionX(), b = second.Position().x + second.FractionX();
    check(std::fabs(a - b) < 0.0001, "movement distance is independent of update rate");
    const auto before = first.Position();
    const float fraction = first.FractionX();
    check(!first.Advance({}, 0.1) && first.Position().x == before.x && first.FractionX() == fraction,
        "releasing all input stops immediately without residual movement");
    world::ContinuousMovement tiny;
    tiny.Reset({ 0, 0 }); tiny.Advance({ 0.1, -0.1 }, 0.01);
    check(tiny.Position().x == 0 && tiny.FractionX() > 0 && tiny.Position().z == -1 && tiny.FractionZ() > 0,
        "submeter positive and negative movement is retained rather than rounded away");
    world::ContinuousMovement edge;
    edge.Reset({ (std::numeric_limits<std::int64_t>::max)(), 0 });
    check(!edge.Advance({ 10, 0 }, 1) && edge.Position().x == (std::numeric_limits<std::int64_t>::max)(),
        "overflowing movement leaves the position unchanged");
    if (!failures) std::cout << "Continuous movement tests passed.\n";
    return failures ? 1 : 0;
}
