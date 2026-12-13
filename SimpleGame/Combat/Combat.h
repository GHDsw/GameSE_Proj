#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace wuxia::combat
{
struct Vec2
{
    float x = 0.0f;
    float z = 0.0f;
};

Vec2 operator+(Vec2 left, Vec2 right);
Vec2 operator-(Vec2 left, Vec2 right);
Vec2 operator*(Vec2 vector, float scale);
float Length(Vec2 vector);
Vec2 Direction(Vec2 vector);

enum class Affinity { Quick, Heavy, Feint };
enum class Form { Slash, Pierce, Strike };
enum class Weapon { Sword, Saber, Halberd, Spear, Staff };
enum class Realm { ThirdRate, SecondRate, FirstRate, Peak, Transcendent, Transformation };

inline constexpr float ArenaRadius = 7.0f;
inline constexpr float FighterRadius = 0.4f;
inline constexpr float MaxHealth = 100.0f;
inline constexpr float MaxInnerPower = 60.0f;
inline constexpr int TrainingInnerPowerLimit = 200;
inline constexpr float StepSeconds = 1.0f / 120.0f;
inline constexpr float SprintMultiplier = 1.5f;
// A 9 by 9 spawn grid reserves one position for the player.
inline constexpr std::size_t MaxTrainingOpponents = 80;

struct Technique
{
    char key;
    Affinity affinity;
    Form form;
    float damage;
    float reach;
    float startup;
    float active;
    float recovery;
};

extern const std::array<Technique, 12> Techniques;
bool Supports(Weapon weapon, Form form);
int Compare(Affinity attack, Affinity other);

enum class Phase { Ready, Startup, Active, Recovery };
enum class Hit { None, Damaged, Guarded, GuardBroken, ClashDamage };
enum class Clash { None, PlayerWins, OpponentWins, MutualBreak };

struct Action
{
    int slot = -1;
    Vec2 direction;
    float elapsed = 0.0f;
    bool hit = false;
    float damageMultiplier = 1.0f;
};

struct Fighter
{
    Vec2 position;
    Vec2 facing;
    Weapon weapon;
    Affinity guardAffinity;
    float health = MaxHealth;
    float innerPower = MaxInnerPower;
    bool guarding = false;
    Action action;
    Realm realm = Realm::ThirdRate;
    float innerPowerCapacity = MaxInnerPower;
};

struct Input
{
    Vec2 movement;
    int slot = -1;
    bool guard = false;
    bool sprint = false;
    Vec2 attackDirection{};
};

struct AttackArea
{
    std::array<Vec2, 24> points{};
    std::size_t count = 0;
};

struct StepResult
{
    Hit playerHit = Hit::None;
    Hit opponentHit = Hit::None;
    Clash clash = Clash::None;
};

struct Contact
{
    Fighter* opponent;
    bool* hitByPlayer;
    bool reachable = true;
    StepResult result{};
};

struct FighterSetup
{
    Weapon weapon = Weapon::Sword;
    Affinity guard = Affinity::Quick;
    int innerPower = static_cast<int>(MaxInnerPower);
    Realm realm = Realm::ThirdRate;
};

struct OpponentSetup
{
    Weapon weapon = Weapon::Spear;
    Affinity attack = Affinity::Quick;
    Affinity guard = Affinity::Heavy;
    int innerPower = static_cast<int>(MaxInnerPower);
    Realm realm = Realm::ThirdRate;
};

Phase CurrentPhase(const Fighter& fighter);
AttackArea Area(const Fighter& fighter);
bool Reaches(const Fighter& fighter, Vec2 target);
bool BeginAction(Fighter& fighter, int slot, Vec2 direction, float damageMultiplier = 1.0f);
void AdvanceAction(Fighter& fighter, float seconds);
void ResolveContacts(Fighter& player, std::span<Contact> contacts);

class Duel
{
public:
    explicit Duel(Weapon weapon = Weapon::Sword, Affinity guard = Affinity::Quick,
        OpponentSetup opponent = {});
    Duel(FighterSetup player, OpponentSetup opponent);
    Duel(FighterSetup player, std::span<const OpponentSetup> opponents);
    StepResult Step(Input playerInput, Input opponentInput);
    std::span<const StepResult> StepGroup(Input playerInput, std::span<const Input> opponentInputs);
    bool CanOpponentUse(int slot, std::size_t opponentIndex = 0) const;
    Vec2 OpponentApproach(std::size_t index) const;
    const Fighter& Player() const { return player_; }
    const Fighter& Opponent(std::size_t index = 0) const { return opponents_[index].fighter; }
    std::size_t OpponentCount() const { return opponents_.size(); }
    std::size_t LivingOpponents() const;
    // Returns OpponentCount() when there is no living target.
    std::size_t ClosestOpponent() const;
    bool Finished() const { return player_.health <= 0.0f || LivingOpponents() == 0; }

private:
    struct OpponentState
    {
        Fighter fighter;
        Affinity attack;
        Vec2 previousPosition;
        bool hitByPlayer = false;
    };

    Fighter player_;
    std::vector<OpponentState> opponents_;
    std::vector<StepResult> results_;
    std::vector<Contact> contacts_;
};
}
