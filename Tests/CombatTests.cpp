#include "../SimpleGame/Combat/Combat.h"
#include "../SimpleGame/Combat/TrainingArts.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace
{
using namespace wuxia::combat;
constexpr Vec2 TowardOpponent{1.0f, -1.0f};
constexpr Vec2 TowardPlayer{-1.0f, 1.0f};

void Check(bool matched, const char* message)
{
    if (matched) return;
    std::cerr << message << '\n';
    std::exit(1);
}

bool Near(float actual, float expected) { return std::abs(actual - expected) < 0.001f; }

void Wait(Duel& duel, int frames, Input player = {}, Input opponent = {})
{
    for (int i = 0; i < frames; ++i) duel.Step(player, opponent);
}

void Approach(Duel& duel, int frames = 75)
{
    Wait(duel, frames, {TowardOpponent}, {TowardPlayer});
}

void CheckCompatibilityAndDirection()
{
    constexpr bool table[5][3] = {{true, true, false}, {true, false, false}, {true, false, true},
        {false, true, true}, {false, false, true}};
    for (int weapon = 0; weapon < 5; ++weapon)
        for (int form = 0; form < 3; ++form)
            Check(Supports(static_cast<Weapon>(weapon), static_cast<Form>(form)) == table[weapon][form], "Weapon form mismatch");

    Duel duel;
    Approach(duel);
    duel.Step({{}, 2}, {});
    Check(CurrentPhase(duel.Player()) == Phase::Ready, "Sword accepted Strike");
    duel.Step({TowardPlayer, 0, false, false, TowardPlayer}, {});
    Check(duel.Player().action.direction.x < 0, "Attack did not use the locked direction");
    Wait(duel, 120, {TowardOpponent}, {TowardPlayer});
    Check(Near(duel.Opponent().health, MaxHealth), "Attack changed its locked direction during startup");
    Check(Length(duel.Player().position - duel.Opponent().position) >= 2 * FighterRadius, "Fighters overlapped");

    Duel aimed;
    Approach(aimed);
    aimed.Step({TowardPlayer, 0}, {});
    Check(aimed.Player().action.direction.x > 0, "Auto-aim did not use opponent position");
    Wait(aimed, 70);
    Check(Near(aimed.Opponent().health, MaxHealth - 9.0f), "Auto-aim did not hit once");

    Duel strike(Weapon::Staff);
    Approach(strike, 80);
    strike.Step({TowardPlayer, 2, false, false, TowardPlayer}, {});
    Wait(strike, 70);
    Check(Near(strike.Opponent().health, MaxHealth - 8.25f), "Circular Strike failed to hit behind the caster");
}

void CheckGroupAim()
{
    const std::array<OpponentSetup, 2> opponents{};
    const std::array<Input, 2> idle{};
    for (std::size_t i = 0; i < Techniques.size(); ++i)
    {
        const auto weapon = Techniques[i].form == Form::Strike ? Weapon::Staff : Weapon::Sword;
        Duel duel({weapon}, opponents);
        const auto closest = duel.ClosestOpponent();
        Check(closest == 1, "Group aim fixture did not put the nearer enemy second");
        const Vec2 target = Direction(duel.Opponent(closest).position - duel.Player().position);
        duel.StepGroup({TowardPlayer, static_cast<int>(i)}, idle);
        Check(Length(duel.Player().action.direction - target) < 0.001f,
            "A technique did not default to the closest enemy");
    }
}

void CheckClashes()
{
    Check(Compare(Affinity::Quick, Affinity::Feint) == 1 && Compare(Affinity::Feint, Affinity::Heavy) == 1
        && Compare(Affinity::Heavy, Affinity::Quick) == 1 && Compare(Affinity::Quick, Affinity::Heavy) == -1,
        "Affinity order mismatch");

    const OpponentSetup feintSpear{Weapon::Spear, Affinity::Feint, Affinity::Heavy};
    Duel duel(Weapon::Sword, Affinity::Quick, feintSpear);
    Approach(duel, 53);
    duel.Step({}, {{}, 9});
    Wait(duel, 15);
    duel.Step({{}, 1}, {});
    bool brokeTechnique = false;
    for (int i = 0; i < 28; ++i) brokeTechnique |= duel.Step({}, {}).clash == Clash::PlayerWins;
    Check(brokeTechnique, "Overlapping attack areas failed to clash beyond body range");
    Check(Near(duel.Player().health, MaxHealth) && Near(duel.Opponent().health, MaxHealth), "Clash within empty space produced a body hit");

    Duel residual(Weapon::Staff, Affinity::Heavy, feintSpear);
    Approach(residual, 53);
    residual.Step({{}, 6}, {});
    Wait(residual, 12);
    residual.Step({}, {{}, 9});
    bool dealtResidual = false;
    for (int i = 0; i < 50; ++i)
    {
        const auto result = residual.Step({}, {});
        dealtResidual |= result.clash == Clash::OpponentWins && result.opponentHit == Hit::ClashDamage;
    }
    Check(dealtResidual && Near(residual.Opponent().health, MaxHealth - 5.0f), "Canceled Strike failed to deal residual damage once");

    Duel apart;
    apart.Step({{}, 1}, {{}, 1});
    Wait(apart, 120);
    Check(Near(apart.Player().innerPower, MaxInnerPower) && Near(apart.Opponent().innerPower, MaxInnerPower),
        "Matching affinities spent inner power without overlapping");

    Duel neutral(Weapon::Staff);
    Approach(neutral, 80);
    for (int attempt = 1; attempt <= 7; ++attempt)
    {
        neutral.Step({{}, 2}, {{}, 2});
        int breaks = 0;
        for (int i = 0; i < 90; ++i)
        {
            const auto result = neutral.Step({}, {});
            if (result.clash != Clash::MutualBreak) continue;
            ++breaks;
            Check(CurrentPhase(neutral.Player()) == Phase::Recovery && CurrentPhase(neutral.Opponent()) == Phase::Recovery,
                "Equal attacks did not both enter recovery");
        }
        const float remaining = attempt < 6 ? MaxInnerPower - attempt * 10.0f : 0.0f;
        Check(breaks == 1, "Equal attacks did not break exactly once");
        Check(Near(neutral.Player().innerPower, remaining) && Near(neutral.Opponent().innerPower, remaining),
            "Equal attacks did not drain inner power or clamp it at zero");
        Check(Near(neutral.Player().health, MaxHealth) && Near(neutral.Opponent().health, MaxHealth),
            "Equal Strikes dealt health damage");
    }
}

void CheckGuard()
{
    Duel duel(Weapon::Sword, Affinity::Heavy, {Weapon::Spear, Affinity::Heavy, Affinity::Heavy});
    Approach(duel);
    const Input guard{{}, -1, true};
    for (int i = 0; i < 3; ++i)
    {
        duel.Step(guard, {{}, 5});
        Wait(duel, 145, guard);
    }
    Check(Near(duel.Player().innerPower, MaxInnerPower - 3 * 23.0f * 0.75f), "Heavy defender guard cost mismatch");
    Check(Near(duel.Player().health, MaxHealth), "Full guard caused health damage");
    duel.Step(guard, {{}, 5});
    Wait(duel, 145, guard);
    Check(Near(duel.Player().innerPower, 0.0f) && Near(duel.Player().health, MaxHealth - 23.0f * 0.30f),
        "Partial inner power failed to drain and deal guard-break damage");
}

void CheckStartupClashes()
{
    const Input quickPierce{{}, 1};
    Duel early(Weapon::Sword, Affinity::Quick, {Weapon::Spear, Affinity::Feint, Affinity::Heavy});
    Approach(early, 53);
    early.Step(quickPierce, {{}, 10});
    for (int tick = 0; tick < 20; ++tick)
        Check(early.Step({}, {}).clash == Clash::None, "Two startup areas must not clash");
    Check(CurrentPhase(early.Opponent()) == Phase::Startup, "The opponent left startup too early");
    bool brokeStartup = false;
    for (int tick = 0; tick < 16; ++tick)
    {
        const auto result = early.Step({}, {});
        if (result.clash == Clash::None) continue;
        Check(result.clash == Clash::PlayerWins && CurrentPhase(early.Opponent()) == Phase::Recovery,
            "Active Quick attack did not break the Feint startup");
        brokeStartup = true;
    }
    Check(brokeStartup && Near(early.Player().health, MaxHealth) && Near(early.Opponent().health, MaxHealth),
        "A Strike broken during startup dealt damage or failed to clash");

    Duel late(Weapon::Sword, Affinity::Quick, {Weapon::Spear, Affinity::Heavy, Affinity::Heavy});
    Approach(late);
    late.Step(quickPierce, {{}, 5});
    bool startupWon = false;
    for (int tick = 0; tick < 35; ++tick)
    {
        const auto result = late.Step({}, {});
        if (result.clash == Clash::None) continue;
        Check(result.clash == Clash::OpponentWins && CurrentPhase(late.Opponent()) == Phase::Startup
            && CurrentPhase(late.Player()) == Phase::Recovery, "Heavy startup did not break the active Quick attack");
        startupWon = true;
    }
    Check(startupWon && Near(late.Player().health, MaxHealth) && Near(late.Opponent().health, MaxHealth),
        "The canceled attack or the winning startup dealt an early hit");
    Wait(late, 40);
    Check(Near(late.Player().health, MaxHealth - 28.75f) && Near(late.Opponent().health, MaxHealth),
        "Winning Heavy attack did not hit after its startup");

    Duel neutral(Weapon::Staff);
    Approach(neutral, 80);
    neutral.Step({{}, 2}, {});
    Wait(neutral, 12);
    neutral.Step({}, quickPierce);
    Wait(neutral, 90);
    Check(Near(neutral.Player().innerPower, MaxInnerPower - 10.0f)
        && Near(neutral.Opponent().innerPower, MaxInnerPower - 10.0f)
        && Near(neutral.Player().health, MaxHealth) && Near(neutral.Opponent().health, MaxHealth),
        "Matching attacks across startup and active phases must only spend inner power");
}

void CheckUnequalInnerPowerClash()
{
    const Input strike{{}, 2};
    const Input guard{{}, -1, true};
    Duel prepared(Weapon::Staff, Affinity::Heavy);
    Approach(prepared, 80);
    for (int i = 0; i < 5; ++i)
    {
        prepared.Step(strike, strike);
        Wait(prepared, 90);
    }
    Check(Near(prepared.Player().innerPower, 10.0f) && Near(prepared.Opponent().innerPower, 10.0f),
        "Both fighters should start at the exact clash cost");

    for (const bool playerLow : {true, false})
    {
        Duel duel = prepared;
        const Input playerInput = playerLow ? guard : strike;
        const Input opponentInput = playerLow ? strike : guard;
        duel.Step(playerInput, opponentInput);
        Wait(duel, 90, playerLow ? guard : Input{}, playerLow ? Input{} : guard);

        const Fighter& winner = playerLow ? duel.Opponent() : duel.Player();
        const Fighter& loser = playerLow ? duel.Player() : duel.Opponent();
        Check(Near(winner.innerPower, 10.0f) && loser.innerPower > 0.0f && loser.innerPower < 10.0f,
            "Guard did not put only one fighter below the clash cost");

        duel.Step(strike, strike);
        int clashes = 0;
        for (int tick = 0; tick < 90; ++tick)
        {
            const auto result = duel.Step({}, {});
            if (result.clash == Clash::None) continue;
            ++clashes;
            Check(result.clash == (playerLow ? Clash::OpponentWins : Clash::PlayerWins),
                "Fighter with enough inner power lost the clash");
            Check(CurrentPhase(winner) == Phase::Active && CurrentPhase(loser) == Phase::Recovery,
                "Only the attack with enough inner power should stay active");
        }
        Check(clashes == 1 && Near(winner.innerPower, 0.0f) && Near(loser.innerPower, 0.0f),
            "Inner power was not spent once or did not stop at zero");
        Check(Near(winner.health, MaxHealth) && Near(loser.health, MaxHealth - 8.25f),
            "Only the attack with enough inner power should deal damage");
    }
}

void CheckRealmClashes()
{
    constexpr int quickStrike = 2;
    constexpr int feintStrike = 10;
    struct Scenario
    {
        Realm playerRealm;
        Realm opponentRealm;
        int playerSlot;
        int opponentSlot;
        int playerPower;
        int opponentPower;
        Clash expectedClash;
        int expectedPlayerPower;
        int expectedOpponentPower;
    };
    constexpr Scenario scenarios[] = {
        {Realm::ThirdRate, Realm::ThirdRate, quickStrike, feintStrike, 0, 30, Clash::PlayerWins, 0, 30},
        {Realm::ThirdRate, Realm::SecondRate, quickStrike, feintStrike, 10, 30, Clash::PlayerWins, 0, 30},
        {Realm::ThirdRate, Realm::SecondRate, quickStrike, feintStrike, 9, 30, Clash::OpponentWins, 9, 30},
        {Realm::ThirdRate, Realm::FirstRate, quickStrike, feintStrike, 20, 30, Clash::PlayerWins, 0, 30},
        {Realm::FirstRate, Realm::ThirdRate, feintStrike, quickStrike, 30, 20, Clash::OpponentWins, 30, 0},
        {Realm::FirstRate, Realm::ThirdRate, feintStrike, quickStrike, 0, 19, Clash::PlayerWins, 0, 19},
        {Realm::FirstRate, Realm::ThirdRate, quickStrike, feintStrike, 0, 60, Clash::PlayerWins, 0, 60},
        {Realm::ThirdRate, Realm::Peak, quickStrike, feintStrike, 60, 0, Clash::OpponentWins, 60, 0},
        {Realm::Transformation, Realm::ThirdRate, feintStrike, quickStrike, 0, 60, Clash::PlayerWins, 0, 60},
        {Realm::ThirdRate, Realm::SecondRate, quickStrike, quickStrike, 15, 0, Clash::MutualBreak, 0, 0},
        {Realm::SecondRate, Realm::ThirdRate, quickStrike, quickStrike, 60, 60, Clash::MutualBreak, 60, 45},
        {Realm::ThirdRate, Realm::SecondRate, quickStrike, quickStrike, 14, 60, Clash::OpponentWins, 0, 60},
        {Realm::FirstRate, Realm::ThirdRate, quickStrike, quickStrike, 0, 60, Clash::PlayerWins, 0, 60},
        {Realm::ThirdRate, Realm::Peak, quickStrike, quickStrike, 60, 0, Clash::OpponentWins, 60, 0},
    };
    for (const auto& scenario : scenarios)
    {
        Duel duel({Weapon::Staff, Affinity::Quick, scenario.playerPower, scenario.playerRealm},
            {Weapon::Staff, Techniques[scenario.opponentSlot].affinity, Affinity::Quick,
                scenario.opponentPower, scenario.opponentRealm});
        Approach(duel, 80);
        duel.Step({{}, scenario.playerSlot}, {{}, scenario.opponentSlot});
        int clashes = 0;
        for (int tick = 0; tick < 120; ++tick)
        {
            const auto result = duel.Step({}, {});
            if (result.clash == Clash::None) continue;
            ++clashes;
            Check(result.clash == scenario.expectedClash, "Realm gap produced the wrong clash result");
            const bool playerStopped = CurrentPhase(duel.Player()) == Phase::Recovery;
            const bool opponentStopped = CurrentPhase(duel.Opponent()) == Phase::Recovery;
            Check(playerStopped == (result.clash != Clash::PlayerWins)
                && opponentStopped == (result.clash != Clash::OpponentWins),
                "Realm clash did not stop the correct attack");
        }
        Check(clashes == 1, "Realm clash resolved the wrong number of times");
        Check(Near(duel.Player().innerPower, static_cast<float>(scenario.expectedPlayerPower))
            && Near(duel.Opponent().innerPower, static_cast<float>(scenario.expectedOpponentPower)),
            "Realm clash spent the wrong amount of inner power");
        if (scenario.expectedClash == Clash::PlayerWins)
            Check(duel.Opponent().health < MaxHealth, "Surviving player attack failed to hit");
        else if (scenario.expectedClash == Clash::OpponentWins)
            Check(duel.Player().health < MaxHealth, "Surviving opponent attack failed to hit");
        else
            Check(Near(duel.Player().health, MaxHealth) && Near(duel.Opponent().health, MaxHealth),
                "Mutually broken attacks dealt damage");
    }
}

void CheckOpponentSetup()
{
    for (int weaponIndex = 0; weaponIndex < 5; ++weaponIndex)
    {
        const auto weapon = static_cast<Weapon>(weaponIndex);
        for (int affinityIndex = 0; affinityIndex < 3; ++affinityIndex)
        {
            const auto attack = static_cast<Affinity>(affinityIndex);
            const auto guard = static_cast<Affinity>((affinityIndex + 1) % 3);
            int available = 0;
            for (std::size_t i = 0; i < Techniques.size(); ++i)
            {
                Duel duel(Weapon::Sword, Affinity::Quick, {weapon, attack, guard});
                Check(duel.Opponent().weapon == weapon && duel.Opponent().guardAffinity == guard,
                    "Opponent did not equip the selected weapon and guard");

                const int slot = static_cast<int>(i);
                const auto& technique = Techniques[i];
                const bool eligible = technique.affinity == attack && Supports(weapon, technique.form);
                Check(duel.CanOpponentUse(slot) == eligible, "Opponent move list ignored affinity or weapon");
                duel.Step({}, {{}, slot});
                Check(duel.Opponent().action.slot == (eligible ? slot : -1),
                    "Duel did not enforce the opponent's loadout");
                if (eligible) ++available;
            }
            Check(available > 0, "Opponent loadout has no usable attacks");
        }
    }
}

void CheckTrainingStats()
{
    const FighterSetup player{Weapon::Sword, Affinity::Quick, 0, Realm::FirstRate};
    const OpponentSetup opponent{Weapon::Staff, Affinity::Feint, Affinity::Heavy, 135, Realm::Transformation};
    const Duel duel(player, opponent);
    Check(Near(duel.Player().innerPower, 0.0f) && Near(duel.Player().innerPowerCapacity, 0.0f)
        && duel.Player().realm == Realm::FirstRate, "Player training stats were not applied");
    Check(Near(duel.Opponent().innerPower, 135.0f) && Near(duel.Opponent().innerPowerCapacity, 135.0f)
        && duel.Opponent().realm == Realm::Transformation, "Opponent training stats were not applied");
}

void CheckEnemyRoster()
{
    const OpponentSetup quick{Weapon::Staff, Affinity::Quick, Affinity::Quick};
    const OpponentSetup heavy{Weapon::Staff, Affinity::Heavy, Affinity::Quick, 145, Realm::SecondRate};
    const std::array mixed{quick, heavy};
    const Duel roster({}, mixed);
    Check(roster.OpponentCount() == 2 && roster.LivingOpponents() == 2,
        "The roster did not spawn both enemies");
    Check(roster.CanOpponentUse(2, 0) && !roster.CanOpponentUse(6, 0)
        && !roster.CanOpponentUse(2, 1) && roster.CanOpponentUse(6, 1),
        "An enemy did not keep its own attack affinity");
    Check(Near(roster.Opponent(1).innerPower, 145.0f) && roster.Opponent(1).realm == Realm::SecondRate,
        "An enemy did not keep its own training settings");
    const Duel empty({}, std::span<const OpponentSetup>{});
    Check(empty.Finished() && empty.OpponentCount() == 0, "An empty roster was not handled");

    const std::array opponents{quick, quick};
    const std::array<Input, 2> idle{};
    const Input strike{{}, 2};
    Duel fight({Weapon::Staff, Affinity::Quick}, opponents);
    const Vec2 center = (fight.Opponent(0).position + fight.Opponent(1).position) * 0.5f;
    for (int i = 0; i < 240 && Length(center - fight.Player().position) > 1.15f; ++i)
        fight.StepGroup({center - fight.Player().position}, idle);
    fight.StepGroup(strike, idle);
    for (int i = 0; i < 85; ++i) fight.StepGroup({}, idle);
    for (std::size_t i = 0; i < opponents.size(); ++i)
        Check(Near(fight.Opponent(i).health, MaxHealth - Techniques[2].damage),
            "One player attack must hit each enemy once");

    const std::array enemyStrikes{strike, strike};
    fight.StepGroup({}, enemyStrikes);
    for (int i = 0; i < 85; ++i) fight.StepGroup({}, idle);
    Check(Near(fight.Player().health, MaxHealth - 2 * Techniques[2].damage),
        "Two enemies did not independently hit the player");
    for (std::size_t i = 0; i < opponents.size(); ++i)
        Check(Near(fight.Opponent(i).health, MaxHealth - Techniques[2].damage),
            "Enemies damaged each other");

    const Vec2 retreat = fight.Opponent(1).position - fight.Player().position;
    const std::array<Input, 2> separate{Input{}, Input{retreat}};
    for (int i = 0; i < 110; ++i) fight.StepGroup({}, separate);
    for (int repeat = 0; repeat < 10 && fight.Opponent(0).health > 0.0f; ++repeat)
    {
        fight.StepGroup(strike, idle);
        for (int i = 0; i < 85; ++i) fight.StepGroup({}, idle);
    }
    Check(fight.Opponent(0).health == 0.0f && fight.LivingOpponents() == 1 && !fight.Finished(),
        "Defeating one enemy must not end group combat");
}

void CheckEnemyApproach()
{
    const std::array<OpponentSetup, 2> setups{};
    Duel duel({}, setups);
    const Vec2 front = duel.Opponent(0).position;
    const Vec2 target = duel.Player().position;
    const Vec2 rear = Direction(front - target);
    const Vec2 behind = front + rear * 1.45f;
    const Vec2 lateral{-rear.z, rear.x};
    const Vec2 startOffset = duel.Opponent(1).position - front;
    const float side = startOffset.x * lateral.x + startOffset.z * lateral.z;
    const Vec2 detour = lateral * (side < 0.0f ? -1.35f : 1.35f);
    std::array<Input, 2> inputs{};
    for (const Vec2 waypoint : {front + detour, behind + detour, behind})
    {
        for (int i = 0; i < 120 && Length(waypoint - duel.Opponent(1).position) > 0.03f; ++i)
        {
            inputs[1].movement = waypoint - duel.Opponent(1).position;
            duel.StepGroup({}, inputs);
        }
        Check(Length(waypoint - duel.Opponent(1).position) <= 0.03f, "Could not line up the enemies for the avoidance test");
    }
    for (int i = 0; i < 60; ++i)
    {
        inputs[1].movement = target - duel.Opponent(1).position;
        duel.StepGroup({}, inputs);
    }
    Check(Length(duel.Opponent(1).position - front) < 0.86f
        && Length(duel.Opponent(1).position - target) > Length(front - target),
        "Direct pursuit did not reach the blocked position");

    for (int i = 0; i < 150; ++i)
    {
        inputs[1].movement = duel.OpponentApproach(1);
        duel.StepGroup({}, inputs);
        Check(Length(duel.Opponent(1).position - duel.Opponent(0).position) >= 2.0f * FighterRadius - 0.001f,
            "Sidestepping overlapped the blocking enemy");
    }
    Check(Length(duel.Opponent(1).position - target) < Length(front - target) - 1.0f,
        "The blocked enemy did not go around its ally");
    Check(Length(duel.Opponent(0).position - front) < 0.001f, "Avoidance moved the stationary enemy");
}

void CheckSprint()
{
    Duel normal;
    Duel sprint;
    const Vec2 start = sprint.Player().position;
    normal.Step({TowardPlayer}, {});
    sprint.Step({TowardPlayer, -1, false, true}, {});
    const float normalStep = Length(normal.Player().position - start);
    Check(Near(Length(sprint.Player().position - start), normalStep * SprintMultiplier),
        "Sprint did not increase movement speed");
    const Vec2 runningPosition = sprint.Player().position;
    sprint.Step({{}, -1, false, true}, {});
    Check(Near(Length(sprint.Player().position - runningPosition), 0.0f),
        "Sprint moved the player without a direction");
    sprint.Step({TowardPlayer}, {});
    Check(Near(Length(sprint.Player().position - runningPosition), normalStep),
        "Movement did not return to normal speed after releasing sprint");
}

void CheckTrainingArts()
{
    for (const auto& school : TrainingSchools)
    {
        const auto& art = school.art;
        const auto* selected = FindTrainingArt(school, art.weapon);
        if (art.moves.empty())
        {
            Check(selected == nullptr && FindNamedMove(selected, 'J').empty(), "Empty school did not use the common effect");
            continue;
        }
        Check(selected == &art && !art.name.empty(), "School did not load its art for the selected weapon");
        const auto otherWeapon = art.weapon == Weapon::Staff ? Weapon::Sword : Weapon::Staff;
        const auto* mismatched = FindTrainingArt(school, otherWeapon);
        Check(mismatched == nullptr && FindNamedMove(mismatched, 'J').empty(), "Wrong weapon did not use the common effect");
        Check(FindNamedMove(selected, '?').empty(), "Unassigned technique did not use the common effect");
        for (const auto& move : art.moves)
        {
            const auto slot = std::find_if(Techniques.begin(), Techniques.end(), [&](const Technique& tech)
            {
                return tech.key == move.key;
            });
            Check(slot != Techniques.end() && Supports(art.weapon, slot->form), "Named move is bound to an unusable technique");
            Check(!move.name.empty() && FindNamedMove(selected, move.key) == move.name, "Named move mapping is invalid");
        }
    }
}
}

int main()
{
    CheckCompatibilityAndDirection();
    CheckGroupAim();
    CheckClashes();
    CheckStartupClashes();
    CheckGuard();
    CheckUnequalInnerPowerClash();
    CheckRealmClashes();
    CheckOpponentSetup();
    CheckTrainingStats();
    CheckEnemyRoster();
    CheckEnemyApproach();
    CheckSprint();
    CheckTrainingArts();
    std::cout << "Combat tests passed.\n";
}
