#include "Combat.h"

#include <algorithm>
#include <cmath>

namespace wuxia::combat
{
// The training values are shared by the simulation and the skill UI.
const std::array<Technique, 12> Techniques{{
    {'U', Affinity::Quick, Form::Slash,  12, 2.65f, 0.18f, 0.14f, 0.30f},
    {'I', Affinity::Quick, Form::Pierce, 13, 3.30f, 0.20f, 0.13f, 0.28f},
    {'O', Affinity::Quick, Form::Strike, 11, 2.00f, 0.21f, 0.17f, 0.31f},
    {'P', Affinity::Quick, Form::Slash,  12, 2.65f, 0.22f, 0.14f, 0.34f},
    {'J', Affinity::Heavy, Form::Slash,  21, 3.00f, 0.43f, 0.18f, 0.46f},
    {'K', Affinity::Heavy, Form::Pierce, 23, 3.75f, 0.47f, 0.16f, 0.46f},
    {'L', Affinity::Heavy, Form::Strike, 20, 2.45f, 0.44f, 0.20f, 0.48f},
    {';', Affinity::Heavy, Form::Pierce, 22, 3.55f, 0.48f, 0.17f, 0.48f},
    {'N', Affinity::Feint, Form::Slash,  16, 3.15f, 0.31f, 0.17f, 0.39f},
    {'M', Affinity::Feint, Form::Pierce, 16, 3.45f, 0.33f, 0.15f, 0.38f},
    {',', Affinity::Feint, Form::Strike, 15, 2.25f, 0.34f, 0.19f, 0.40f},
    {'.', Affinity::Feint, Form::Slash,  16, 3.15f, 0.37f, 0.17f, 0.40f},
}};

Vec2 operator+(Vec2 left, Vec2 right) { return {left.x + right.x, left.z + right.z}; }
Vec2 operator-(Vec2 left, Vec2 right) { return {left.x - right.x, left.z - right.z}; }
Vec2 operator*(Vec2 vector, float scale) { return {vector.x * scale, vector.z * scale}; }

namespace
{
constexpr float Pi = 3.14159265f;
constexpr float MoveSpeed = 4.2f;
constexpr float MoveStep = MoveSpeed * StepSeconds;
constexpr float BodyDiameter = 2.0f * FighterRadius;
constexpr float BodyDiameterSquared = BodyDiameter * BodyDiameter;
constexpr float AffinityDamageBonus = 0.25f;
constexpr float GuardBreakDamage = 0.30f;
constexpr float HeavyGuardCost = 0.75f;
constexpr float StrikeClashDamage = 0.25f;
constexpr float BaseClashCost = 10.0f;

float Dot(Vec2 left, Vec2 right) { return left.x * right.x + left.z * right.z; }
Vec2 Perpendicular(Vec2 vector) { return {-vector.z, vector.x}; }

Vec2 BoundedPosition(Vec2 position)
{
    constexpr float limit = ArenaRadius - FighterRadius;
    return {std::clamp(position.x, -limit, limit), std::clamp(position.z, -limit, limit)};
}

void ReadInput(Fighter& fighter, Input input, Vec2 opponentPosition)
{
    const Vec2 direction = Direction(input.movement);
    if (Length(direction) > 0.0f) fighter.facing = direction;
    fighter.guarding = input.guard && fighter.action.slot < 0;
    if (!fighter.guarding && fighter.action.slot < 0 && input.slot >= 0
        && static_cast<std::size_t>(input.slot) < Techniques.size())
    {
        const auto& move = Techniques[input.slot];
        if (Supports(fighter.weapon, move.form))
        {
            const Vec2 lockedDirection = Direction(input.attackDirection);
            const Vec2 targetDirection = Direction(opponentPosition - fighter.position);
            const Vec2 aim = Dot(lockedDirection, lockedDirection) > 0.0f ? lockedDirection : targetDirection;
            const Vec2 attackDirection = Dot(aim, aim) > 0.0f ? aim : fighter.facing;
            BeginAction(fighter, input.slot, attackDirection);
        }
    }

    const float step = input.sprint ? MoveStep * SprintMultiplier : MoveStep;
    fighter.position = BoundedPosition(fighter.position + direction * step);
}

bool SeparatedByEdges(const AttackArea& edges, const AttackArea& other)
{
    for (std::size_t i = 0; i < edges.count; ++i)
    {
        const Vec2 start = edges.points[i];
        const Vec2 normal = Perpendicular(edges.points[(i + 1) % edges.count] - start);
        bool allOutside = true;
        for (std::size_t j = 0; j < other.count; ++j)
        {
            if (Dot(other.points[j] - start, normal) >= 0.0f)
            {
                allOutside = false;
                break;
            }
        }
        if (allOutside) return true;
    }
    return false;
}

bool TouchesFighter(const AttackArea& area, Vec2 center)
{
    bool inside = true;
    for (std::size_t i = 0; i < area.count; ++i)
    {
        const Vec2 start = area.points[i];
        const Vec2 edge = area.points[(i + 1) % area.count] - start;
        const Vec2 relative = center - start;
        if (Dot(relative, Perpendicular(edge)) < 0.0f) inside = false;
        const float alongEdge = std::clamp(Dot(relative, edge) / Dot(edge, edge), 0.0f, 1.0f);
        const Vec2 distance = relative - edge * alongEdge;
        if (Dot(distance, distance) <= FighterRadius * FighterRadius) return true;
    }
    return inside;
}

Hit ApplyHit(const Fighter& attacker, Fighter& defender, bool clashDamage)
{
    const auto& move = Techniques[attacker.action.slot];
    const float damage = move.damage * attacker.action.damageMultiplier
        * (1.0f + AffinityDamageBonus * Compare(move.affinity, defender.guardAffinity));
    float healthDamage = damage;
    Hit result = Hit::Damaged;
    if (clashDamage)
    {
        healthDamage *= StrikeClashDamage;
        result = Hit::ClashDamage;
    }
    else if (defender.guarding)
    {
        const float cost = damage * (defender.guardAffinity == Affinity::Heavy ? HeavyGuardCost : 1.0f);
        if (defender.innerPower >= cost)
        {
            defender.innerPower -= cost;
            return Hit::Guarded;
        }
        defender.innerPower = 0.0f;
        healthDamage *= GuardBreakDamage;
        result = Hit::GuardBroken;
    }
    defender.health = std::max(0.0f, defender.health - healthDamage);
    return result;
}

void StartRecovery(Fighter& fighter)
{
    const auto& move = Techniques[fighter.action.slot];
    fighter.action.elapsed = move.startup + move.active;
}

Hit Cancel(Fighter& loser, Fighter& winner, bool allowStrikeDamage)
{
    const auto& move = Techniques[loser.action.slot];
    StartRecovery(loser);
    if (allowStrikeDamage && move.form == Form::Strike && !loser.action.hit) return ApplyHit(loser, winner, true);
    return Hit::None;
}

bool SpendClashPower(Fighter& fighter, float cost)
{
    const bool canPay = fighter.innerPower >= cost;
    fighter.innerPower = std::max(0.0f, fighter.innerPower - cost);
    return canPay;
}

Clash ResolveClash(Fighter& player, Fighter& opponent, int advantage)
{
    const int realmDifference = static_cast<int>(player.realm) - static_cast<int>(opponent.realm);
    if (realmDifference == 0)
    {
        if (advantage > 0) return Clash::PlayerWins;
        if (advantage < 0) return Clash::OpponentWins;
        const bool playerCanPay = SpendClashPower(player, BaseClashCost);
        const bool opponentCanPay = SpendClashPower(opponent, BaseClashCost);
        if (playerCanPay == opponentCanPay) return Clash::MutualBreak;
        return playerCanPay ? Clash::PlayerWins : Clash::OpponentWins;
    }

    const int realmGap = std::abs(realmDifference);
    const bool playerIsHigher = realmDifference > 0;
    const Clash higherWins = playerIsHigher ? Clash::PlayerWins : Clash::OpponentWins;
    Fighter& lower = playerIsHigher ? opponent : player;
    if (realmGap >= 3) return higherWins;

    if (advantage == 0)
    {
        if (realmGap == 1 && SpendClashPower(lower, BaseClashCost * 1.5f)) return Clash::MutualBreak;
        return higherWins;
    }

    const bool lowerHasAdvantage = playerIsHigher ? advantage < 0 : advantage > 0;
    const float cost = BaseClashCost * realmGap;
    if (!lowerHasAdvantage || lower.innerPower < cost) return higherWins;
    lower.innerPower -= cost;
    return playerIsHigher ? Clash::OpponentWins : Clash::PlayerWins;
}
}

float Length(Vec2 vector) { return std::sqrt(Dot(vector, vector)); }

Vec2 Direction(Vec2 vector)
{
    const float length = Length(vector);
    return length > 0.00001f ? vector * (1.0f / length) : Vec2{};
}

bool Supports(Weapon weapon, Form form)
{
    switch (weapon)
    {
    case Weapon::Sword: return form == Form::Slash || form == Form::Pierce;
    case Weapon::Saber: return form == Form::Slash;
    case Weapon::Halberd: return form == Form::Slash || form == Form::Strike;
    case Weapon::Spear: return form == Form::Pierce || form == Form::Strike;
    case Weapon::Staff: return form == Form::Strike;
    }
    return false;
}

int Compare(Affinity attack, Affinity other)
{
    if (attack == other) return 0;
    const bool wins = (attack == Affinity::Quick && other == Affinity::Feint)
        || (attack == Affinity::Feint && other == Affinity::Heavy)
        || (attack == Affinity::Heavy && other == Affinity::Quick);
    return wins ? 1 : -1;
}

Phase CurrentPhase(const Fighter& fighter)
{
    if (fighter.action.slot < 0) return Phase::Ready;
    const auto& move = Techniques[fighter.action.slot];
    if (fighter.action.elapsed < move.startup) return Phase::Startup;
    if (fighter.action.elapsed < move.startup + move.active) return Phase::Active;
    return Phase::Recovery;
}

AttackArea Area(const Fighter& fighter)
{
    AttackArea area;
    if (fighter.action.slot < 0) return area;
    const auto& move = Techniques[fighter.action.slot];
    const Vec2 forward = fighter.action.direction;
    const Vec2 side = Perpendicular(forward);
    const Vec2 origin = fighter.position;
    switch (move.form)
    {
    case Form::Slash:
    {
        static const auto arc = [] {
            std::array<Vec2, 13> directions;
            for (std::size_t i = 0; i < directions.size(); ++i)
            {
                const float angle = (-0.35f + 0.70f * i / (directions.size() - 1)) * Pi;
                directions[i] = {std::cos(angle), std::sin(angle)};
            }
            return directions;
        }();
        area.count = arc.size() + 1;
        area.points[0] = origin;
        for (std::size_t i = 1; i < area.count; ++i)
        {
            const Vec2 direction = arc[i - 1];
            area.points[i] = origin + (forward * direction.x + side * direction.z) * move.reach;
        }
        break;
    }
    case Form::Pierce:
    {
        const Vec2 width = side * 0.33f;
        const Vec2 tip = origin + forward * move.reach;
        area.count = 4;
        area.points = {origin - width, tip - width, tip + width, origin + width};
        break;
    }
    case Form::Strike:
    {
        static const auto circle = [] {
            decltype(AttackArea::points) directions;
            for (std::size_t i = 0; i < directions.size(); ++i)
            {
                const float angle = 2.0f * Pi * i / directions.size();
                directions[i] = {std::cos(angle), std::sin(angle)};
            }
            return directions;
        }();
        area.count = circle.size();
        for (std::size_t i = 0; i < area.count; ++i) area.points[i] = origin + circle[i] * move.reach;
        break;
    }
    }
    return area;
}

bool Reaches(const Fighter& fighter, Vec2 target)
{
    const auto area = Area(fighter);
    return area.count != 0 && TouchesFighter(area, target);
}

bool BeginAction(Fighter& fighter, int slot, Vec2 direction, float damageMultiplier)
{
    if (fighter.health <= 0.0f || fighter.guarding || fighter.action.slot >= 0 || slot < 0
        || static_cast<std::size_t>(slot) >= Techniques.size()) return false;
    const Vec2 aim = Direction(direction);
    if (Length(aim) > 0.0f) fighter.facing = aim;
    fighter.action = {slot, fighter.facing, 0.0f, false, damageMultiplier};
    return true;
}

void AdvanceAction(Fighter& fighter, float seconds)
{
    if (fighter.action.slot < 0) return;
    const auto& move = Techniques[fighter.action.slot];
    fighter.action.elapsed += seconds;
    if (fighter.action.elapsed >= move.startup + move.active + move.recovery) fighter.action = {};
}

void ResolveContacts(Fighter& player, std::span<Contact> contacts)
{
    for (auto& contact : contacts) contact.result = {};
    // Resolve clashes before applying direct hits. A canceled attack cannot hit another target.
    const auto phase = CurrentPhase(player);
    const AttackArea playerArea = phase == Phase::Active || phase == Phase::Startup ? Area(player) : AttackArea{};
    for (auto& contact : contacts)
    {
        const Phase playerPhase = CurrentPhase(player);
        if (playerPhase != Phase::Active && playerPhase != Phase::Startup) break;
        if (!contact.reachable) continue;
        auto& opponent = *contact.opponent;
        if (opponent.health <= 0.0f) continue;
        const Phase opponentPhase = CurrentPhase(opponent);
        const bool playerActive = playerPhase == Phase::Active;
        const bool opponentActive = opponentPhase == Phase::Active;
        if (!(playerActive && (opponentActive || opponentPhase == Phase::Startup))
            && !(playerPhase == Phase::Startup && opponentActive)) continue;
        const auto opponentArea = Area(opponent);
        if (SeparatedByEdges(playerArea, opponentArea) || SeparatedByEdges(opponentArea, playerArea)) continue;

        auto& result = contact.result;
        const int advantage = Compare(Techniques[player.action.slot].affinity, Techniques[opponent.action.slot].affinity);
        result.clash = ResolveClash(player, opponent, advantage);
        switch (result.clash)
        {
        case Clash::MutualBreak:
            StartRecovery(player);
            StartRecovery(opponent);
            break;
        case Clash::PlayerWins:
            result.playerHit = Cancel(opponent, player, advantage != 0 && opponentActive);
            break;
        case Clash::OpponentWins:
            result.opponentHit = Cancel(player, opponent, advantage != 0 && playerActive);
            break;
        case Clash::None:
            break;
        }
    }

    const bool playerActive = CurrentPhase(player) == Phase::Active;
    for (auto& contact : contacts)
    {
        if (!contact.reachable) continue;
        auto& opponent = *contact.opponent;
        auto& result = contact.result;
        if (opponent.health <= 0.0f && result.clash == Clash::None) continue;
        const bool opponentActive = CurrentPhase(opponent) == Phase::Active;
        if (playerActive && !*contact.hitByPlayer && TouchesFighter(playerArea, opponent.position))
        {
            result.opponentHit = ApplyHit(player, opponent, false);
            *contact.hitByPlayer = true;
            player.action.hit = true;
        }
        if (opponentActive && !opponent.action.hit && TouchesFighter(Area(opponent), player.position))
        {
            result.playerHit = ApplyHit(opponent, player, false);
            opponent.action.hit = true;
        }
    }
}

Duel::Duel(Weapon weapon, Affinity guard, OpponentSetup opponent)
    : Duel(FighterSetup{weapon, guard}, opponent)
{
}

Duel::Duel(FighterSetup player, OpponentSetup opponent)
    : Duel(player, std::span<const OpponentSetup>(&opponent, 1))
{
}

Duel::Duel(FighterSetup player, std::span<const OpponentSetup> opponents)
    : player_{{-2.7f, 2.7f}, Direction({1, -1}), player.weapon, player.guard},
      results_(std::min(opponents.size(), MaxTrainingOpponents)), contacts_(results_.size())
{
    player_.innerPowerCapacity = static_cast<float>(std::clamp(player.innerPower, 0, TrainingInnerPowerLimit));
    player_.innerPower = player_.innerPowerCapacity;
    player_.realm = player.realm;

    static const auto spawnPoints = [] {
        std::array<Vec2, MaxTrainingOpponents> points{};
        std::size_t index = 0;
        for (int x = -4; x <= 4; ++x)
            for (int z = -4; z <= 4; ++z)
                if (x != -2 || z != 2) points[index++] = {x * 1.35f, z * 1.35f};
        constexpr Vec2 first{2.7f, -2.7f};
        std::stable_sort(points.begin(), points.end(), [first](Vec2 left, Vec2 right) {
            const Vec2 a = left - first, b = right - first;
            return Dot(a, a) < Dot(b, b);
        });
        return points;
    }();
    opponents_.reserve(results_.size());
    for (std::size_t i = 0; i < results_.size(); ++i)
    {
        const auto& setup = opponents[i];
        const Vec2 position = spawnPoints[i];
        Fighter fighter{position, Direction(player_.position - position), setup.weapon, setup.guard};
        fighter.innerPowerCapacity = static_cast<float>(std::clamp(setup.innerPower, 0, TrainingInnerPowerLimit));
        fighter.innerPower = fighter.innerPowerCapacity;
        fighter.realm = setup.realm;
        opponents_.push_back({fighter, setup.attack, position});
    }
}

std::size_t Duel::LivingOpponents() const
{
    return std::count_if(opponents_.begin(), opponents_.end(),
        [](const OpponentState& opponent) { return opponent.fighter.health > 0.0f; });
}

bool Duel::CanOpponentUse(int slot, std::size_t opponentIndex) const
{
    if (slot < 0 || static_cast<std::size_t>(slot) >= Techniques.size() || opponentIndex >= opponents_.size())
        return false;
    const auto& technique = Techniques[slot];
    const auto& opponent = opponents_[opponentIndex];
    return technique.affinity == opponent.attack && Supports(opponent.fighter.weapon, technique.form);
}

Vec2 Duel::OpponentApproach(std::size_t index) const
{
    const Vec2 position = Opponent(index).position;
    const Vec2 goal = player_.position - position;
    const Vec2 forward = Direction(goal);
    const Vec2 side = Perpendicular(forward);
    float nearest = std::min(Length(goal), 1.55f);
    float blockerSide = 0.0f;
    bool blocked = false;
    for (std::size_t i = 0; i < opponents_.size(); ++i)
    {
        const auto& other = Opponent(i);
        if (i == index || other.health <= 0.0f) continue;
        const Vec2 offset = other.position - position;
        const float ahead = Dot(offset, forward);
        const float across = Dot(offset, side);
        if (ahead > 0.0f && ahead < nearest && std::abs(across) < BodyDiameter + 0.08f)
        {
            nearest = ahead;
            blockerSide = across;
            blocked = true;
        }
    }
    if (!blocked) return forward;

    const auto canStep = [&](Vec2 direction) {
        const Vec2 next = BoundedPosition(position + direction * MoveStep);
        if (Dot(next - position, direction) < MoveStep * 0.5f) return false;
        const Vec2 relativeToPlayer = next - player_.position;
        if (Dot(relativeToPlayer, relativeToPlayer) < BodyDiameterSquared) return false;
        for (std::size_t i = 0; i < opponents_.size(); ++i)
        {
            const auto& other = Opponent(i);
            if (i == index || other.health <= 0.0f) continue;
            const Vec2 gap = next - other.position;
            if (Dot(gap, gap) < BodyDiameterSquared) return false;
        }
        return true;
    };
    const Vec2 preferred = side * (blockerSide > 0.0f ? -1.0f : 1.0f);
    // Go around the blocker on the open side, staying mostly lateral near contact.
    for (const float turn : {1.0f, -1.0f})
    {
        const Vec2 lateral = preferred * turn;
        const Vec2 diagonal = Direction(lateral + forward * 0.30f);
        if (canStep(diagonal)) return diagonal;
        if (canStep(lateral)) return lateral;
    }
    return forward;
}

StepResult Duel::Step(Input playerInput, Input opponentInput)
{
    const auto results = StepGroup(playerInput, std::span<const Input>(&opponentInput, 1));
    return results.empty() ? StepResult{} : results.front();
}

std::size_t Duel::ClosestOpponent() const
{
    std::size_t target = OpponentCount();
    float closestDistance = 0.0f;
    for (std::size_t i = 0; i < opponents_.size(); ++i)
    {
        const auto& opponent = opponents_[i].fighter;
        if (opponent.health <= 0.0f) continue;
        const Vec2 delta = opponent.position - player_.position;
        const float distance = Dot(delta, delta);
        if (target == OpponentCount() || distance < closestDistance)
        {
            target = i;
            closestDistance = distance;
        }
    }
    return target;
}

std::span<const StepResult> Duel::StepGroup(Input playerInput, std::span<const Input> opponentInputs)
{
    std::fill(results_.begin(), results_.end(), StepResult{});
    if (player_.health <= 0.0f) return results_;
    const auto target = ClosestOpponent();
    if (target == OpponentCount()) return results_;

    const Vec2 playerPosition = player_.position;
    const bool playerWasReady = player_.action.slot < 0;
    ReadInput(player_, playerInput, Opponent(target).position);
    for (std::size_t i = 0; i < opponents_.size(); ++i)
    {
        auto& state = opponents_[i];
        auto& opponent = state.fighter;
        if (playerWasReady && player_.action.slot >= 0) state.hitByPlayer = false;
        if (opponent.health <= 0.0f) continue;
        state.previousPosition = opponent.position;
        Input input = i < opponentInputs.size() ? opponentInputs[i] : Input{};
        if (!CanOpponentUse(input.slot, i)) input.slot = -1;
        ReadInput(opponent, input, playerPosition);
        AdvanceAction(opponent, StepSeconds);
    }

    // A rollback can put a fighter back in the path of another fighter.
    const auto overlaps = [](Vec2 a, Vec2 b) {
        const Vec2 delta = a - b;
        return Dot(delta, delta) < BodyDiameterSquared;
    };
    const auto resolveOverlap = [&](Fighter& a, Vec2 previousA, Fighter& b, Vec2 previousB, bool teammates) {
        if (!overlaps(a.position, b.position)) return false;
        const bool moved = a.position.x != previousA.x || a.position.z != previousA.z
            || b.position.x != previousB.x || b.position.z != previousB.z;
        if (!moved) return false;
        if (teammates && !overlaps(previousA, b.position))
        {
            a.position = previousA;
            return true;
        }
        if (teammates && !overlaps(a.position, previousB))
        {
            b.position = previousB;
            return true;
        }
        a.position = previousA;
        b.position = previousB;
        return true;
    };
    bool rolledBack;
    do
    {
        rolledBack = false;
        for (std::size_t i = 0; i < opponents_.size(); ++i)
        {
            auto& a = opponents_[i];
            if (a.fighter.health <= 0.0f) continue;
            rolledBack |= resolveOverlap(player_, playerPosition, a.fighter, a.previousPosition, false);
            for (std::size_t j = 0; j < i; ++j)
            {
                auto& b = opponents_[j];
                if (b.fighter.health > 0.0f)
                    rolledBack |= resolveOverlap(a.fighter, a.previousPosition, b.fighter, b.previousPosition, true);
            }
        }
    } while (rolledBack && opponents_.size() > 1);
    AdvanceAction(player_, StepSeconds);
    for (std::size_t i = 0; i < opponents_.size(); ++i)
        contacts_[i] = {&opponents_[i].fighter, &opponents_[i].hitByPlayer};
    ResolveContacts(player_, contacts_);
    for (std::size_t i = 0; i < opponents_.size(); ++i) results_[i] = contacts_[i].result;
    return results_;
}
}
