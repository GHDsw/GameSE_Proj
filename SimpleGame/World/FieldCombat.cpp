#include "stdafx.h"
#include "ModulePrototype.h"

#include <cmath>

namespace wuxia
{
namespace
{
using namespace combat;
constexpr double ResidentAggroRange = 8.0, ResidentDisengageRange = 12.0;
constexpr double ResidentHostileDisposition = -60.0;

Vec2 Relative(Point origin, Point target)
{
    return {static_cast<float>(target.x - origin.x), static_cast<float>(target.y - origin.y)};
}
}

combat::TrainingSkillset& ModulePrototype::FieldLoadout()
{
    auto& slots = fieldLoadouts_[static_cast<std::size_t>(fieldPlayer_.weapon)];
    if (!slots)
        slots = DefaultSkillset(fieldPlayer_.weapon, FindTrainingArt(TrainingSchools[0], fieldPlayer_.weapon));
    return *slots;
}

void ModulePrototype::ToggleManuals()
{
    if (manualsOpen_) { CloseSchoolPanel(); return; }
    if (!continuous_ || !MovementDebugAvailable()) return;
    selectedManual_ = 0;
    manualsOpen_ = true;
}

void ModulePrototype::BeginSeedEdit()
{
    if (!SchoolPanelOpen() && !destinationsOpen_ && !inventoryOpen_) editingSeed_ = true;
}

bool ModulePrototype::CombatDirection(int x, int y)
{
    if (!MovementDebugAvailable()) return false;
    if (x) attackLockX_ = attackLockX_ == x ? 0 : x;
    if (y) attackLockY_ = attackLockY_ == y ? 0 : y;
    return true;
}

bool ModulePrototype::FieldReachable(Point from, Point to) const
{
    const auto source = map_.Sample(from), target = map_.Sample(to);
    if (!source || !target || std::abs(source->elevation - target->elevation) > 0.75) return false;
    const Point delta{to.x - from.x, to.y - from.y};
    const auto reached = map_.Move(from, delta);
    return std::hypot(reached.x - to.x, reached.y - to.y) < 0.05;
}

bool ModulePrototype::ResidentHostile(const Resident& resident) const
{
    if (resident.health <= 0) return false;
    if (resident.attackedByPlayer) return true;
    const auto disposition = villageMap_.affinity.Evaluate(resident.npc.id).disposition;
    return disposition && *disposition <= ResidentHostileDisposition;
}

void ModulePrototype::DamageResident(Resident& resident)
{
    const bool firstHit = !resident.attackedByPlayer;
    resident.attackedByPlayer = true;
    resident.lastPlayerAttack = fieldAttack_;
    --resident.health;
    villageMap_.affinity.AdjustPersonal(resident.npc.id, -40);
    if (resident.health == 0) villageMap_.affinity.RecordPlayerKill(resident.npc.id);
    residentFeedback_ = {std::wstring(NpcRoleName(resident.npc.role)) + L" 체력 "
        + std::to_wstring(resident.health) + L"/3"};
    if (firstHit && resident.health > 0) residentFeedback_.push_back(L"공격받은 NPC가 반격합니다.");
}

void ModulePrototype::StartFieldAttack(int slot, MartialArtElement element, int manualDamage)
{
    if (slot < 0 || fieldPlayer_.action.slot >= 0 || fieldPlayer_.guarding) return;
    fieldPlayer_.facing = Relative({}, facing_);
    Vec2 aim{};
    if (attackLockX_ || attackLockY_)
    {
        const auto projected = world::UnprojectGround({static_cast<float>(attackLockX_), static_cast<float>(attackLockY_)}, 1);
        aim = {projected.x, projected.z};
    }
    else if (const auto ground = map_.Sample(player_))
    {
        float nearest = static_cast<float>(moduleSize * 2);
        const auto consider = [&](Point p)
        {
            const auto delta = Relative(player_, p);
            const float distance = Length(delta);
            if (distance > 0.0001f && distance < nearest && FieldReachable(player_, p))
            {
                nearest = distance;
                aim = delta;
            }
        };
        const auto enemyGround = map_.Sample(enemy_);
        if (fieldDummy_.fighter.health > 0 && enemyGround && enemyGround->module == ground->module) consider(enemy_);
        if (schoolTrial_) consider(schoolTrial_->target);
        if (bandits_)
            if (const auto* encounter = bandits_->At(map_, ground->module))
                for (const auto& bandit : encounter->bandits)
                    if (bandit.health > 0) consider(bandit.position);
        if (!schoolTrial_)
            for (const auto& [id, resident] : fieldResidents_)
            {
                const auto offset = resident.enemy.fighter.position;
                consider({player_.x + offset.x, player_.y + offset.z});
            }
    }
    if (!BeginAction(fieldPlayer_, slot, aim, static_cast<float>(manualDamage))) return;
    fieldElement_ = element;
    fieldManualDamage_ = manualDamage;
    fieldAuxHit_ = false;
    ++fieldAttack_;
}

void ModulePrototype::ResetFieldActions()
{
    playerLocomotion_ = NpcMotion::Idle;
    fieldPlayer_.action = {};
    fieldPlayer_.guarding = false;
    fieldContacts_.clear();
    fieldResidents_.clear();
    playerBurst_ = 0;
    fieldDummy_.fighter.action = {};
    fieldDummy_.burst = 0;
    fieldDummy_.moving = false;
    if (activeEncounter_)
        for (const auto& bandit : activeEncounter_->bandits)
            if (const auto found = fieldBandits_.find(&bandit); found != fieldBandits_.end())
            {
                found->second.fighter.action = {};
                found->second.burst = 0;
                found->second.moving = false;
            }
    activeEncounter_ = nullptr;
}

void ModulePrototype::UpdateFieldCombat(double seconds, bool guard)
{
    const auto ground = map_.Sample(player_);
    if (!ground) return;
    auto* encounter = bandits_ ? bandits_->At(map_, ground->module) : nullptr;
    if (activeEncounter_ != encounter)
    {
        if (activeEncounter_)
            for (const auto& bandit : activeEncounter_->bandits)
                if (const auto found = fieldBandits_.find(&bandit); found != fieldBandits_.end())
                {
                    found->second.fighter.action = {};
                    found->second.burst = 0;
                    found->second.moving = false;
                }
        activeEncounter_ = encounter;
    }

    fieldContacts_.clear();
    fieldPlayer_.guarding = guard && fieldPlayer_.action.slot < 0;
    playerBurst_ = (std::max)(0.0, playerBurst_ - seconds);
    AdvanceAction(fieldPlayer_, static_cast<float>(seconds));

    const auto advanceEnemy = [&](FieldEnemy& state, Point position, int slot, bool canAttack, float damageScale = 1.0f)
    {
        auto& fighter = state.fighter;
        if (state.playerAttack != fieldAttack_)
        {
            state.playerAttack = fieldAttack_;
            state.hitByPlayer = false;
        }
        state.burst = (std::max)(0.0, state.burst - seconds);
        fighter.position = Relative(player_, position);
        const float distance = Length(fighter.position);
        const bool reachable = distance <= 8.0f && FieldReachable(position, player_);
        const bool started = reachable && canAttack && distance <= Techniques[slot].reach
            && BeginAction(fighter, slot, fighter.position * -1.0f, damageScale);
        AdvanceAction(fighter, static_cast<float>(seconds));
        fieldContacts_.push_back({&fighter, &state.hitByPlayer, reachable});
        return started;
    };
    const auto dummyGround = map_.Sample(enemy_);
    const bool dummyPresent = fieldDummy_.fighter.health > 0 && dummyGround && dummyGround->module == ground->module;
    if (dummyPresent)
        advanceEnemy(fieldDummy_, enemy_, 0, true);
    else
    {
        fieldDummy_.fighter.action = {};
        fieldDummy_.burst = 0;
    }

    if (encounter)
        for (auto& bandit : encounter->bandits)
        {
            if (bandit.health <= 0) continue;
            const int slot = encounter->kind == BanditKind::Road ? 0 : encounter->kind == BanditKind::Mountain ? 4 : 9;
            auto [entry, inserted] = fieldBandits_.try_emplace(&bandit);
            auto& state = entry->second;
            state.moving = false;
            if (inserted)
            {
                state.fighter.health = bandit.health * FieldHealthUnit;
                state.fighter.guardAffinity = Techniques[slot].affinity;
                if (encounter->kind == BanditKind::Mountain) state.fighter.realm = Realm::SecondRate;
            }

            bandit.cooldown = (std::max)(0.0, bandit.cooldown - seconds);
            const auto offset = Relative(bandit.position, player_);
            const float distance = Length(offset);
            if (distance > 1.7f && CurrentPhase(state.fighter) == Phase::Ready)
            {
                const auto forward = combat::Direction(offset);
                const Vec2 side{-forward.z, forward.x};
                const double step = (std::min)(seconds * 3.4, static_cast<double>(distance) - 1.5);
                for (const auto direction : {forward, combat::Direction(forward + side), combat::Direction(forward - side)})
                {
                    const auto next = map_.Move(bandit.position, {direction.x * step, direction.z * step});
                    const auto sample = map_.Sample(next);
                    if (!sample || sample->module != encounter->tile || Length(Relative(bandit.position, next)) < step * 0.25) continue;
                    const bool blocked = std::any_of(encounter->bandits.begin(), encounter->bandits.end(), [&](const Bandit& other)
                    {
                        if (&other == &bandit || other.health <= 0) return false;
                        const auto gap = Length(Relative(next, other.position));
                        return gap < FighterRadius * 2 && gap <= Length(Relative(bandit.position, other.position));
                    });
                    if (blocked) continue;
                    bandit.position = next;
                    state.moving = true;
                    break;
                }
            }
            if (advanceEnemy(state, bandit.position, slot, bandit.cooldown == 0)) bandit.cooldown = 1.25;
        }

    const auto firstResidentContact = fieldContacts_.size();
    std::vector<Resident*> engaged;
    for (auto& [id, state] : fieldResidents_) state.engaged = false;
    if (!schoolTrial_)
        for (auto* resident : NearbyResidents(*ground, ResidentDisengageRange))
        {
            const auto id = resident->npc.id;
            const auto offset = Relative(resident->position, player_);
            const auto distance = Length(offset);
            const bool pursuing = fieldResidents_.contains(id);
            if ((!pursuing && distance > ResidentAggroRange) || !ResidentHostile(*resident)) continue;
            if (!pursuing && !FieldReachable(resident->position, player_)) continue;

            auto [entry, inserted] = fieldResidents_.try_emplace(id);
            auto& state = entry->second;
            state.engaged = true;
            state.cooldown = (std::max)(0.0, state.cooldown - seconds);
            auto& enemy = state.enemy;
            enemy.fighter.health = resident->health * FieldHealthUnit;
            if (inserted)
            {
                enemy.playerAttack = fieldAttack_;
                enemy.hitByPlayer = resident->attackedByPlayer && resident->lastPlayerAttack == fieldAttack_;
            }
            enemy.moving = false;
            resident->walking = false;
            const bool trained = IsMartialRole(resident->npc.role);
            if (inserted && !trained)
            {
                enemy.fighter.innerPower = 0;
                enemy.fighter.innerPowerCapacity = 0;
            }
            const int slot = trained ? 0 : 2;
            const float attackDistance = Techniques[slot].reach - 0.25f;
            if (distance > attackDistance && CurrentPhase(enemy.fighter) == Phase::Ready)
            {
                const auto step = (std::min)(seconds * (trained ? 3.1 : 2.5), static_cast<double>(distance - attackDistance));
                const auto direction = combat::Direction(offset);
                const auto position = map_.Move(resident->position, {direction.x * step, direction.z * step});
                if (const auto sample = map_.Sample(position); sample && Length(Relative(resident->position, position)) > 0.001f)
                {
                    resident->position = position;
                    resident->elevation = sample->elevation;
                    resident->facing = {direction.x, direction.z};
                    enemy.moving = true;
                }
            }
            if (advanceEnemy(enemy, resident->position, slot, state.cooldown == 0, trained ? 0.85f : 0.45f))
                state.cooldown = trained ? 1.25 : 1.6;
            engaged.push_back(resident);
        }

    ResolveContacts(fieldPlayer_, fieldContacts_);
    bool contacted = false;
    const auto report = [&](FieldEnemy& enemy, const StepResult& result)
    {
        contacted |= result.opponentHit != Hit::None || result.clash != Clash::None;
        if (result.clash == Clash::OpponentWins || result.clash == Clash::MutualBreak) playerBurst_ = FieldClashDuration;
        if (result.clash == Clash::PlayerWins || result.clash == Clash::MutualBreak) enemy.burst = FieldClashDuration;
        if (result.clash == Clash::MutualBreak) residentFeedback_ = {L"상호 파훼"};
        else if (result.clash == Clash::PlayerWins) residentFeedback_ = {L"적 초식 파훼"};
        else if (result.clash == Clash::OpponentWins) residentFeedback_ = {L"플레이어 초식 파훼"};
        else if (result.playerHit == Hit::Guarded) residentFeedback_ = {L"방어 성공"};
        else if (result.playerHit == Hit::GuardBroken) residentFeedback_ = {L"방어 붕괴"};
        else if (result.playerHit != Hit::None) residentFeedback_ = {L"피격"};
    };
    std::size_t index = 0;
    if (dummyPresent) report(fieldDummy_, fieldContacts_[index++].result);
    if (encounter)
    {
        for (auto& bandit : encounter->bandits)
        {
            if (bandit.health <= 0) continue;
            auto& state = fieldBandits_.at(&bandit);
            report(state, fieldContacts_[index++].result);
            bandit.health = static_cast<int>(std::ceil(state.fighter.health / FieldHealthUnit));
        }
        const auto& tile = map_.Modules()[encounter->tile];
        if (encounter->Remaining() == 0 && ContinuousWorld::Cell{tile.x, tile.y} == BanditEncounters::ferryDeck)
            ferryCleared_ = true;
    }
    for (std::size_t i = 0; i < engaged.size(); ++i)
    {
        auto& resident = *engaged[i];
        auto& state = fieldResidents_.at(resident.npc.id);
        report(state.enemy, fieldContacts_[firstResidentContact + i].result);
        if (state.enemy.fighter.health < resident.health * FieldHealthUnit) DamageResident(resident);
        if (resident.health == 0) state.engaged = false;
    }
    fieldContacts_.clear();
    std::erase_if(fieldResidents_, [](const auto& entry) { return !entry.second.engaged; });

    fieldAuxHit_ |= contacted;
    if (!fieldAuxHit_ && CurrentPhase(fieldPlayer_) == Phase::Active)
    {
        const auto form = Techniques[fieldPlayer_.action.slot].form;
        const auto strike = form == Form::Slash ? Strike::Slash : form == Form::Pierce ? Strike::Pierce : Strike::Hit;
        if (schoolTrial_) fieldAuxHit_ = StrikeSchoolTrial(strike, fieldManualDamage_);
        else if (auto* resident = FindResident(*ground, 4.5, &fieldPlayer_))
        {
            fieldAuxHit_ = true;
            DamageResident(*resident);
        }
    }
    if (fieldPlayer_.health <= 0)
    {
        if (continuous_)
        {
            const auto& city = GetCity(CityId::kaifeng);
            MoveToContinuousCell(ContinuousWorld::At(city.latitude, city.longitude));
        }
        else
        {
            const auto start = map_.Center(map_.Start());
            player_ = {start.x - 6, start.y};
            ResetFieldActions();
            PrepareNearby();
        }
        fieldPlayer_.health = MaxHealth;
        fieldPlayer_.innerPower = fieldPlayer_.innerPowerCapacity;
        residentFeedback_ = {continuous_ ? L"전투에서 패배해 개봉으로 돌아왔습니다." : L"전투에서 패배해 출발 지점으로 돌아왔습니다."};
    }
}
}
