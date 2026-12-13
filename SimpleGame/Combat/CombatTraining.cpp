#include "Combat.h"
#include "CombatModels.h"
#include "TrainingArts.h"
#include "TrainingText.h"

#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <winrt/base.h>
#include "../Renderer.h"
#define GLUT_DISABLE_ATEXIT_HACK
#include "../Dependencies/freeglut.h"

namespace
{
using namespace wuxia::combat;
using Clock = std::chrono::steady_clock;
using world::ScreenPoint;

struct Color { float r, g, b, a = 1.0f; };
constexpr Color Ink{0.84f, 0.89f, 0.93f};
constexpr Color Muted{0.51f, 0.62f, 0.65f};
constexpr Color Panel{0.08f, 0.11f, 0.13f};
constexpr Color Jade{0.30f, 0.82f, 0.71f};
constexpr Color Amber{0.99f, 0.66f, 0.39f};
constexpr Color Blue{0.35f, 0.64f, 0.92f};
constexpr Color White{1.0f, 1.0f, 1.0f};
constexpr float WeaponEffectHeight = 0.78f;
constexpr float ClashBurstHeight = 0.95f;
constexpr float ClashBurstDuration = 0.24f;
constexpr float ClashBurstScale = 1.30f;
constexpr std::array<std::wstring_view, 5> WeaponNames{L"검", L"도", L"언월도", L"창", L"봉"};
constexpr std::array<std::wstring_view, 3> AffinityNames{L"쾌", L"중", L"환"};
constexpr std::array<std::wstring_view, 3> FormNames{L"참", L"관", L"타"};
constexpr std::array<std::wstring_view, 6> RealmNames{L"삼류", L"이류", L"일류", L"절정", L"초절정", L"화경"};
constexpr float ArenaScreenOffset = 26.0f;

struct FighterVisual
{
    ModelPose pose;
    float hitTime = 0.0f;
    float clashBurstTime = 0.0f;

    void Update(const Fighter& fighter, bool fighting, bool moving, Hit hit, float dt, bool sprinting = false)
    {
        if (hit == Hit::Damaged || hit == Hit::GuardBroken || hit == Hit::ClashDamage) hitTime = 0.60f;
        else hitTime = std::max(0.0f, hitTime - dt);

        if (fighter.health <= 0.0f) Change(Motion::Fall, dt);
        else if (fighting && fighter.action.slot >= 0)
        {
            const auto& tech = Techniques[fighter.action.slot];
            constexpr std::array<Motion, 3> attacks{Motion::Slash, Motion::Pierce, Motion::Strike};
            const float elapsed = fighter.action.elapsed;
            const float activeEnd = tech.startup + tech.active;
            // Align the visible swing with the existing active hit interval.
            float progress;
            if (elapsed < tech.startup) progress = 0.48f * elapsed / tech.startup;
            else if (elapsed < activeEnd) progress = 0.48f + 0.17f * (elapsed - tech.startup) / tech.active;
            else progress = 0.65f + 0.35f * (elapsed - activeEnd) / tech.recovery;
            pose = {attacks[static_cast<int>(tech.form)], progress};
        }
        else if (fighting && hitTime > 0.0f) Change(Motion::Hit, dt);
        else if (fighting && fighter.guarding) Change(Motion::Guard, dt);
        else if (fighting && moving) Change(Motion::Run, sprinting ? dt * SprintMultiplier : dt);
        else Change(fighting ? Motion::CombatIdle : Motion::Idle, dt);
    }

    void Change(Motion motion, float dt)
    {
        if (pose.motion == motion) pose.seconds += dt;
        else pose = {motion, 0.0f};
    }
};

std::unique_ptr<Renderer> renderer;
std::unique_ptr<CombatModels> models;
std::unique_ptr<TrainingText> trainingText;
HWND window = nullptr;
WNDPROC previousWindowProc = nullptr;
int width = 1060, height = 760;
struct TrainingSetup
{
    FighterSetup player;
    int playerSchool = 0;
    std::array<std::optional<TrainingSkillset>, WeaponNames.size()> skillsets;
    struct Enemy
    {
        OpponentSetup fighter;
        int school = 0;
    };
    std::vector<Enemy> enemies{{}};
};
enum class SettingsPage { Closed, Player, Opponent, Skillset, Lineages };
TrainingSetup setup, draft;
TrainingSkillset equippedSkills;
std::size_t selectedSkillSlot = 0;
std::size_t selectedArt = 0;
std::size_t catalogPage = 0;
constexpr std::size_t CatalogPageSize = 6;
std::vector<const TrainingArt*> availableArts;
std::vector<TrainingSkill> catalogSkills;
std::size_t lineageSchool = 1;
TrainingSetup::Enemy newEnemy;
std::size_t selectedEnemy = 0;
SettingsPage settingsPage = SettingsPage::Closed;
ScreenPoint pointer{-10000.0f, -10000.0f};
Duel duel;
FighterVisual playerVisual;
struct EnemyVisual
{
    FighterVisual visual;
    std::vector<TrainingSkill> moves;
    TrainingSkill activeSkill;
    std::size_t nextMove = 0;
    float wait = 0.45f;
    Vec2 previousPosition;
};
std::vector<EnemyVisual> enemies;
std::vector<Input> enemyInputs;
struct AttackAimLock
{
    int horizontal = 0;
    int vertical = 0;

    Vec2 GroundDirection() const
    {
        const auto ground = world::UnprojectGround(
            {static_cast<float>(horizontal), static_cast<float>(vertical)}, 1.0f);
        return {ground.x, ground.z};
    }

    std::wstring_view Label() const
    {
        constexpr std::wstring_view labels[3][3]{
            {L"남서 고정", L"남쪽 고정", L"남동 고정"},
            {L"서쪽 고정", L"자동 조준", L"동쪽 고정"},
            {L"북서 고정", L"북쪽 고정", L"북동 고정"}};
        return labels[vertical + 1][horizontal + 1];
    }
};
AttackAimLock attackAimLock;

LRESULT CALLBACK TrainingWindowProc(HWND handle, UINT message, WPARAM key, LPARAM flags)
{
    // The Windows FreeGLUT build does not deliver standalone Ctrl presses to SpecialKeyboard.
    if (message == WM_KEYDOWN && key == VK_CONTROL && (flags & (LPARAM{1} << 30)) == 0)
        attackAimLock = {};
    return CallWindowProcW(previousWindowProc, handle, message, key, flags);
}

bool started = false;
int pendingSlot = -1;
int activeSkillSlot = -1;
float feedbackTime = 0.0f;
std::wstring feedback;
Clock::time_point previousTick;
double accumulator = 0.0;
float scenerySeconds = 0.0f;

TrainingSkillset LoadoutFor(const TrainingSetup& config)
{
    const auto weapon = config.player.weapon;
    const auto& saved = config.skillsets[static_cast<std::size_t>(weapon)];
    if (saved) return *saved;
    return DefaultSkillset(weapon, FindTrainingArt(TrainingSchools[config.playerSchool], weapon));
}

void RefreshSkillCatalog()
{
    catalogPage = 0;
    catalogSkills.clear();
    const auto* art = availableArts[selectedArt];
    if (art)
    {
        for (const auto& move : art->moves)
        {
            const auto skill = NamedSkill(*art, move);
            if (CanEquipSkill(skill, draft.player.weapon)) catalogSkills.push_back(skill);
        }
        return;
    }
    for (std::size_t i = 0; i < Techniques.size(); ++i)
    {
        const TrainingSkill skill{static_cast<int>(i)};
        if (CanEquipSkill(skill, draft.player.weapon)) catalogSkills.push_back(skill);
    }
}

std::wstring_view SkillName(TrainingSkill skill)
{
    if (skill.technique < 0) return L"빈 슬롯";
    if (skill.move) return skill.move->name;
    static const auto commonNames = [] {
        std::array<std::wstring, std::tuple_size_v<decltype(Techniques)>> names;
        for (std::size_t i = 0; i < Techniques.size(); ++i)
        {
            const auto& move = Techniques[i];
            auto& name = names[i];
            name = AffinityNames[static_cast<int>(move.affinity)];
            name += L"·";
            name += FormNames[static_cast<int>(move.form)];
            name += L" (";
            name += static_cast<wchar_t>(move.key);
            name += L')';
        }
        return names;
    }();
    return commonNames[skill.technique];
}

const TrainingArt* ActivePlayerArt()
{
    return activeSkillSlot < 0 ? nullptr : equippedSkills[activeSkillSlot].art;
}

const TrainingArt* EnemyArt(const TrainingSetup::Enemy& enemy)
{
    return FindTrainingArt(TrainingSchools[enemy.school], enemy.fighter.weapon);
}

Affinity EnemyAttackType(const TrainingSetup::Enemy& enemy)
{
    if (const auto* art = EnemyArt(enemy)) return art->affinity;
    return enemy.fighter.attack;
}

void Reset()
{
    std::vector<OpponentSetup> fighters;
    fighters.reserve(setup.enemies.size());
    for (const auto& enemy : setup.enemies)
    {
        auto fighter = enemy.fighter;
        fighter.attack = EnemyAttackType(enemy);
        fighters.push_back(fighter);
    }
    duel = Duel(setup.player, std::span<const OpponentSetup>(fighters));
    playerVisual = {};
    equippedSkills = LoadoutFor(setup);
    activeSkillSlot = -1;
    pendingSlot = -1;
    enemies.assign(duel.OpponentCount(), EnemyVisual{});
    enemyInputs.resize(enemies.size());
    for (std::size_t index = 0; index < enemies.size(); ++index)
    {
        const auto* art = EnemyArt(setup.enemies[index]);
        if (art)
        {
            for (const auto& move : art->moves)
            {
                const auto skill = NamedSkill(*art, move);
                if (duel.CanOpponentUse(SkillCombatSlot(skill, fighters[index].weapon), index))
                    enemies[index].moves.push_back(skill);
            }
            continue;
        }
        for (std::size_t i = 0; i < Techniques.size(); ++i)
            if (duel.CanOpponentUse(static_cast<int>(i), index)) enemies[index].moves.push_back({static_cast<int>(i)});
    }
    feedbackTime = 0.0f;
    accumulator = 0.0;
}

void OpenSettings(SettingsPage page)
{
    if (settingsPage == SettingsPage::Closed)
    {
        draft = setup;
        newEnemy = {};
        selectedEnemy = 0;
    }
    if (page == SettingsPage::Skillset && settingsPage != SettingsPage::Skillset)
    {
        selectedSkillSlot = 0;
        selectedArt = 0;
        availableArts.assign(1, nullptr);
        for (const auto& school : TrainingSchools)
            for (const auto& art : school.arts)
                if (HasCombatMoves(art, draft.player.weapon)) availableArts.push_back(&art);
        RefreshSkillCatalog();
    }
    if (page == SettingsPage::Lineages && settingsPage != SettingsPage::Lineages
        && !TrainingSchools[draft.playerSchool].arts.empty())
        lineageSchool = static_cast<std::size_t>(draft.playerSchool);
    settingsPage = page;
    pendingSlot = -1;
    accumulator = 0.0;
}

void BrowseLineage(int direction)
{
    const int count = static_cast<int>(std::size(TrainingSchools));
    do
    {
        lineageSchool = static_cast<std::size_t>((static_cast<int>(lineageSchool) + count + direction) % count);
    } while (TrainingSchools[lineageSchool].arts.empty());
}

float PixelsPerMeter()
{
    return std::max(1.0f, std::min((width - 80.0f) / 25.0f, (height - 240.0f) / 15.0f));
}

ScreenPoint Project(Vec2 point, float elevation = 0.0f)
{
    const float scale = PixelsPerMeter();
    auto screen = world::ProjectGround(point.x, point.z, scale);
    screen.y += ArenaScreenOffset + elevation * scale;
    return screen;
}

void Quad(const ScreenPoint (&corners)[4], Color color)
{
    renderer->DrawSolidQuad(corners, color.r, color.g, color.b, color.a);
}

void Rectangle(float x, float y, float w, float h, Color color)
{
    Quad({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}, color);
}

void Line(ScreenPoint from, ScreenPoint to, float thickness, Color color)
{
    const float dx = to.x - from.x, dy = to.y - from.y;
    const float half = thickness * 0.5f / std::sqrt(dx * dx + dy * dy);
    const ScreenPoint offset{-dy * half, dx * half};
    Quad({{from.x + offset.x, from.y + offset.y}, {to.x + offset.x, to.y + offset.y},
        {to.x - offset.x, to.y - offset.y}, {from.x - offset.x, from.y - offset.y}}, color);
}

void Text(float x, float y, std::wstring_view label, Color color, bool heading = false)
{
    trainingText->Draw(x, y, label, heading, width, height, color.r, color.g, color.b);
}

void Centered(float y, std::wstring_view label, Color color, bool heading = false, float x = 0.0f)
{
    Text(x - 0.5f * trainingText->Width(label, heading), y, label, color, heading);
}

enum class ButtonAction { Player, Opponent, Start, Weapon, Realm, Guard, Attack, InnerPower,
    School, SelectEnemy, AddEnemy, DeleteEnemy, Apply, Cancel,
    Skillset, BrowseArt, BrowseSkills, SelectSkillSlot, AssignSkill, ClearSkill, BrowseLineage };

struct Button
{
    float x, y, w, h;
    std::wstring_view label;
    ButtonAction action;
    int value = 0;
    bool selected = false;

    bool Contains(ScreenPoint point) const
    {
        return point.x >= x && point.x < x + w && point.y >= y && point.y < y + h;
    }
};

float SettingsScale()
{
    return std::clamp(std::min((width - 24.0f) / 588.0f, (height - 24.0f) / 427.0f), 0.25f, 1.0f);
}

std::vector<Button> ScaleSettingsButtons(std::vector<Button> buttons)
{
    const float scale = SettingsScale();
    for (auto& button : buttons)
    {
        button.x *= scale;
        button.y *= scale;
        button.w *= scale;
        button.h *= scale;
    }
    return buttons;
}

std::vector<Button> SkillsetButtons()
{
    const auto slots = LoadoutFor(draft);
    std::vector<Button> buttons{
        {-256, 126, 31, 28, L"<", ButtonAction::BrowseArt, -1},
        {-55, 126, 31, 28, L">", ButtonAction::BrowseArt, 1},
        {9, -202, 78, 33, L"취소", ButtonAction::Cancel},
        {97, -202, 159, 33, started ? L"적용 후 재시작" : L"적용", ButtonAction::Apply, 0, true}};
    const std::size_t first = catalogPage * CatalogPageSize;
    const auto end = std::min(first + CatalogPageSize, catalogSkills.size());
    for (std::size_t i = first; i < end; ++i)
        buttons.push_back({-256, 71.0f - 35.0f * (i - first), 232, 28, SkillName(catalogSkills[i]),
            ButtonAction::AssignSkill, static_cast<int>(i), catalogSkills[i] == slots[selectedSkillSlot]});
    if (catalogPage > 0) buttons.push_back({-256, -143, 50, 26, L"이전", ButtonAction::BrowseSkills, -1});
    if (end < catalogSkills.size()) buttons.push_back({-74, -143, 50, 26, L"다음", ButtonAction::BrowseSkills, 1});
    for (std::size_t i = 0; i < slots.size(); ++i)
        buttons.push_back({30.0f + 131.0f * (i % 2), 71.0f - 35.0f * (i / 2), 95, 28, SkillName(slots[i]),
            ButtonAction::SelectSkillSlot, static_cast<int>(i), i == selectedSkillSlot});
    if (slots[selectedSkillSlot].technique >= 0)
        buttons.push_back({161, -143, 95, 26, L"슬롯 비우기", ButtonAction::ClearSkill});
    return ScaleSettingsButtons(std::move(buttons));
}

std::vector<Button> MenuButtons()
{
    if (settingsPage == SettingsPage::Closed)
    {
        if (started) return {};
        const float y = -height * 0.5f + 108.0f;
        std::vector<Button> buttons{{-294, y, 140, 35, L"F1  플레이어 설정", ButtonAction::Player},
            {-146, y, 140, 35, L"F2  적 설정", ButtonAction::Opponent},
            {2, y, 140, 35, L"F3  스킬셋", ButtonAction::Skillset}};
        if (!setup.enemies.empty()) buttons.push_back({150, y, 140, 35, L"Enter  전투 시작", ButtonAction::Start, 0, true});
        return buttons;
    }
    if (settingsPage == SettingsPage::Skillset) return SkillsetButtons();
    if (settingsPage == SettingsPage::Lineages)
        return ScaleSettingsButtons({{-256, 118, 38, 29, L"<", ButtonAction::BrowseLineage, -1},
            {218, 118, 38, 29, L">", ButtonAction::BrowseLineage, 1},
            {154, -197, 102, 32, L"닫기", ButtonAction::Cancel}});

    const bool enemy = settingsPage == SettingsPage::Opponent;
    std::vector<Button> buttons{
        {-256, 126, 164, 30, L"F1  플레이어", ButtonAction::Player, 0, !enemy},
        {-82, 126, 164, 30, L"F2  적 캐릭터", ButtonAction::Opponent, 0, enemy},
        {92, 126, 164, 30, L"F3  스킬셋", ButtonAction::Skillset}};
    const auto choices = [&](float y, const auto& names, int selected, ButtonAction action)
    {
        for (int i = 0; i < static_cast<int>(names.size()); ++i)
            buttons.push_back({-146.0f + i * 66.0f, y, 60, 28, names[i], action, i, selected == i});
    };
    choices(84, WeaponNames, static_cast<int>(enemy ? newEnemy.fighter.weapon : draft.player.weapon), ButtonAction::Weapon);
    choices(46, RealmNames, static_cast<int>(enemy ? newEnemy.fighter.realm : draft.player.realm), ButtonAction::Realm);
    choices(8, AffinityNames, static_cast<int>(enemy ? newEnemy.fighter.guard : draft.player.guard), ButtonAction::Guard);
    if (enemy && !EnemyArt(newEnemy))
        choices(-30, AffinityNames, static_cast<int>(newEnemy.fighter.attack), ButtonAction::Attack);

    const float powerY = enemy ? -68.0f : -30.0f;
    buttons.push_back({-146, powerY, 45, 28, L"-10", ButtonAction::InnerPower, -10});
    buttons.push_back({-95, powerY, 39, 28, L"-1", ButtonAction::InnerPower, -1});
    buttons.push_back({50, powerY, 39, 28, L"+1", ButtonAction::InnerPower, 1});
    buttons.push_back({95, powerY, 45, 28, L"+10", ButtonAction::InnerPower, 10});
    buttons.push_back({-146, -106, 38, 28, L"<", ButtonAction::School, -1});
    buttons.push_back({162, -106, 38, 28, L">", ButtonAction::School, 1});
    if (enemy)
    {
        if (selectedEnemy > 0) buttons.push_back({-256, -143, 33, 27, L"<", ButtonAction::SelectEnemy, -1});
        if (selectedEnemy + 1 < draft.enemies.size())
            buttons.push_back({-216, -143, 33, 27, L">", ButtonAction::SelectEnemy, 1});
        if (draft.enemies.size() < MaxTrainingOpponents)
            buttons.push_back({77, -143, 85, 27, L"적 추가", ButtonAction::AddEnemy});
        if (!draft.enemies.empty()) buttons.push_back({169, -143, 87, 27, L"선택 삭제", ButtonAction::DeleteEnemy});
    }
    const float bottom = enemy ? -202.0f : -150.0f;
    buttons.push_back({-4, bottom, 104, 33, L"취소", ButtonAction::Cancel});
    buttons.push_back({108, bottom, 148, 33, started ? L"적용 후 재시작" : L"적용", ButtonAction::Apply, 0, true});

    return ScaleSettingsButtons(std::move(buttons));
}

void DrawButtonBackgrounds(const std::vector<Button>& buttons, Color accent)
{
    for (const auto& button : buttons)
    {
        const bool hover = button.Contains(pointer);
        const Color border = hover || button.selected ? accent : Color{0.23f, 0.31f, 0.35f};
        Rectangle(button.x, button.y, button.w, button.h, border);
        if (!button.selected)
            Rectangle(button.x + 1, button.y + 1, button.w - 2, button.h - 2, {0.12f, 0.17f, 0.20f});
    }
}

void DrawButtonLabels(const std::vector<Button>& buttons)
{
    for (const auto& button : buttons)
        Centered(button.y + button.h * 0.5f - 5, button.label, button.selected ? Panel : Ink, false,
            button.x + button.w * 0.5f);
}

void DrawArena()
{
    constexpr float edge = ArenaRadius;
    const ScreenPoint corners[4] = {Project({-edge, -edge}), Project({edge, -edge}),
        Project({edge, edge}), Project({-edge, edge})};
    Quad(corners, {0.08f, 0.15f, 0.16f});
    for (int i = 0; i < 4; ++i) Line(corners[i], corners[(i + 1) % 4], 2.0f, {0.28f, 0.47f, 0.46f});
    for (int i = -6; i <= 6; ++i)
    {
        const float at = static_cast<float>(i);
        const Color grid = i == 0 ? Color{0.17f, 0.28f, 0.28f} : Color{0.12f, 0.21f, 0.21f};
        Line(Project({at, -edge}), Project({at, edge}), 1.0f, grid);
        Line(Project({-edge, at}), Project({edge, at}), 1.0f, grid);
    }
}

enum class AttackGuideSide { Player, Ally, Enemy };

constexpr Color AttackGuideColor(AttackGuideSide side)
{
    switch (side)
    {
    case AttackGuideSide::Player: return Jade;
    case AttackGuideSide::Ally: return Blue;
    case AttackGuideSide::Enemy: return {1.0f, 0.25f, 0.29f};
    }
    return Jade;
}

void DrawAttackGuide(const Fighter& fighter, AttackGuideSide side)
{
    if (fighter.health <= 0.0f || CurrentPhase(fighter) != Phase::Startup) return;
    const auto& technique = Techniques[fighter.action.slot];
    const Color color = AttackGuideColor(side);
    const AttackArea area = Area(fighter);
    std::array<ScreenPoint, std::tuple_size_v<decltype(area.points)>> points;
    for (std::size_t i = 0; i < area.count; ++i) points[i] = Project(area.points[i]);
    const float progress = std::clamp(fighter.action.elapsed / technique.startup, 0.0f, 1.0f);
    const Color fill{color.r, color.g, color.b, 0.09f};
    const Color pending{color.r, color.g, color.b, 0.025f};
    const Color leadingEdge{color.r, color.g, color.b, 0.34f};
    const auto advance = [progress](ScreenPoint start, ScreenPoint edge) {
        return ScreenPoint{std::lerp(start.x, edge.x, progress), std::lerp(start.y, edge.y, progress)};
    };

    if (technique.form == Form::Pierce)
    {
        const auto left = advance(points[0], points[1]);
        const auto right = advance(points[3], points[2]);
        Quad({points[0], left, right, points[3]}, fill);
        Quad({left, points[1], points[2], right}, pending);
        if (progress > 0.0f) Line(left, right, 1.2f, leadingEdge);
    }
    else
    {
        const auto origin = Project(fighter.position);
        const bool circle = technique.form == Form::Strike;
        const std::size_t first = circle ? 0 : 1;
        const std::size_t end = circle ? area.count : area.count - 1;
        auto inner = advance(origin, points[first]);
        for (std::size_t i = first; i < end; ++i)
        {
            const auto outerNext = points[(i + 1) % area.count];
            const auto innerNext = advance(origin, outerNext);
            Quad({origin, inner, innerNext, origin}, fill);
            Quad({inner, points[i], outerNext, innerNext}, pending);
            if (progress > 0.0f) Line(inner, innerNext, 1.2f, leadingEdge);
            inner = innerNext;
        }
    }
    for (std::size_t i = 0; i < area.count; ++i)
        Line(points[i], points[(i + 1) % area.count], 1.2f, color);
}

Vec2 Interpolate(Vec2 from, Vec2 to, float t)
{
    return from + (to - from) * t;
}

void DrawSlashTrail(const AttackArea& area, float progress, Color color)
{
    const Vec2 origin = area.points[0];
    const float segments = static_cast<float>(area.count - 2);
    const float head = (segments + 1.0f) * progress;
    constexpr float trailLength = 5.0f;
    const float tail = head - trailLength;
    for (std::size_t i = 1; i + 1 < area.count; ++i)
    {
        const float index = static_cast<float>(i - 1);
        const float start = std::max(index, tail);
        const float end = std::min(index + 1.0f, head);
        if (start >= end) continue;

        const Vec2 edgeStart = Interpolate(area.points[i], area.points[i + 1], start - index) - origin;
        const Vec2 edgeEnd = Interpolate(area.points[i], area.points[i + 1], end - index) - origin;
        const float startWidth = 0.15f * (start - tail) / trailLength;
        const float endWidth = 0.15f * (end - tail) / trailLength;
        Quad({Project(origin + edgeStart, WeaponEffectHeight),
            Project(origin + edgeEnd, WeaponEffectHeight),
            Project(origin + edgeEnd * (1.0f - endWidth), WeaponEffectHeight),
            Project(origin + edgeStart * (1.0f - startWidth), WeaponEffectHeight)}, color);
    }
}

void DrawPierceTrail(const AttackArea& area, float progress, Color color)
{
    const Vec2 origin = (area.points[0] + area.points[3]) * 0.5f;
    const Vec2 forward = (area.points[1] + area.points[2]) * 0.5f - origin;
    const Vec2 halfWidth = (area.points[3] - area.points[0]) * 0.5f;
    const float head = std::min(1.0f, 1.6f * progress);
    const float tail = std::max(0.0f, head - 0.62f);
    const Vec2 start = origin + forward * tail;
    const Vec2 tip = origin + forward * head;
    const Vec2 shoulder = Interpolate(start, tip, 0.78f);
    const Vec2 trailWidth = halfWidth * (0.78f * std::min(1.0f, 5.0f * head));
    const auto screenStart = Project(start, WeaponEffectHeight);
    const auto screenTip = Project(tip, WeaponEffectHeight);
    const auto left = Project(shoulder - trailWidth, WeaponEffectHeight);
    const auto right = Project(shoulder + trailWidth, WeaponEffectHeight);
    Quad({screenStart, left, screenTip, right}, color);
}

void DrawStrikeWave(const AttackArea& area, Vec2 origin, float progress, Color color)
{
    const float outer = 0.10f + 0.90f * std::min(1.0f, progress / 0.90f);
    const float inner = std::max(0.0f, outer - 0.13f);
    const auto center = Project(origin);
    Color impact = color;
    impact.a *= std::clamp(1.0f - progress / 0.34f, 0.0f, 1.0f);
    for (std::size_t i = 0; i < area.count; ++i)
    {
        const Vec2 from = area.points[i] - origin;
        const Vec2 to = area.points[(i + 1) % area.count] - origin;
        Quad({Project(origin + from * outer), Project(origin + to * outer),
            Project(origin + to * inner), Project(origin + from * inner)}, color);
        if (impact.a > 0.0f)
            Quad({center, Project(origin + from * 0.18f), Project(origin + to * 0.18f), center}, impact);
    }
}

constexpr Color AttackEffectColor(MartialArtElement element)
{
    switch (element)
    {
    case MartialArtElement::None: return White;
    case MartialArtElement::Wood: return {0.43f, 0.96f, 0.58f};
    case MartialArtElement::Fire: return {1.0f, 0.45f, 0.31f};
    case MartialArtElement::Earth: return {0.81f, 0.62f, 0.40f};
    case MartialArtElement::Metal: return {1.0f, 0.83f, 0.36f};
    case MartialArtElement::Water: return {0.32f, 0.72f, 1.0f};
    }
    return White;
}

void DrawAttackEffect(const Fighter& fighter, const TrainingArt* art, bool onGround)
{
    if (fighter.health <= 0.0f || CurrentPhase(fighter) != Phase::Active) return;
    const auto& technique = Techniques[fighter.action.slot];
    if (onGround != (technique.form == Form::Strike)) return;

    const float progress = (fighter.action.elapsed - technique.startup) / technique.active;
    const auto element = art ? art->element : MartialArtElement::None;
    Color color = AttackEffectColor(element);
    color.a = std::min(1.0f, (1.0f - progress) / 0.37f);
    const auto area = Area(fighter);
    switch (technique.form)
    {
    case Form::Slash: DrawSlashTrail(area, progress, color); break;
    case Form::Pierce: DrawPierceTrail(area, progress, color); break;
    case Form::Strike: DrawStrikeWave(area, fighter.position, progress, color); break;
    }
}

void DrawClashBurst(const Fighter& fighter, const FighterVisual& visual)
{
    if (visual.clashBurstTime <= 0.0f) return;

    const float remaining = visual.clashBurstTime / ClashBurstDuration;
    const float progress = 1.0f - remaining;
    const auto center = Project(fighter.position, ClashBurstHeight);
    const float scale = PixelsPerMeter() * ClashBurstScale;
    const float flashAlpha = 1.0f - std::min(1.0f, progress / 0.32f);
    if (flashAlpha > 0.0f)
    {
        const float radius = (0.13f + 0.09f * std::min(1.0f, progress / 0.18f)) * scale;
        const float cap = 0.48f * radius;
        const float rise = 0.78f * radius;
        const Color flash{1.0f, 0.94f, 0.74f, flashAlpha};
        Quad({{center.x - radius, center.y}, {center.x - cap, center.y + rise},
            {center.x + cap, center.y + rise}, {center.x + radius, center.y}}, flash);
        Quad({{center.x - radius, center.y}, {center.x + radius, center.y},
            {center.x + cap, center.y - rise}, {center.x - cap, center.y - rise}}, flash);
    }

    constexpr std::array<ScreenPoint, 4> directions{{
        {-0.89f, 0.38f}, {0.65f, 0.65f}, {0.72f, -0.31f}, {-0.41f, -0.54f}}};
    const float distance = (0.09f + 0.43f * (1.0f - remaining * remaining)) * scale;
    const float reach = distance + (0.09f + 0.17f * remaining) * scale;
    const float thickness = (0.025f + 0.04f * remaining) * scale;
    const Color sparks{1.0f, 0.78f, 0.39f, remaining * remaining};
    for (const auto direction : directions)
        Line({center.x + direction.x * distance, center.y + direction.y * distance},
            {center.x + direction.x * reach, center.y + direction.y * reach}, thickness, sparks);
}

void DrawFighter(const Fighter& fighter, Color color)
{
    const auto base = Project(fighter.position);
    const float radius = FighterRadius * PixelsPerMeter();
    const Color body = fighter.health > 0 ? color : Muted;
    Quad({{base.x - radius, base.y}, {base.x, base.y - radius},
        {base.x + radius, base.y}, {base.x, base.y + radius}}, body);
    if (fighter.health <= 0) return;
    if (!models)
    {
        const auto tip = Project(fighter.position + fighter.facing * 0.86f);
        Line(base, tip, 2.1f, Ink);
    }
    if (fighter.guarding)
    {
        const float r = radius + 6.0f;
        const ScreenPoint ring[4] = {{base.x - r, base.y}, {base.x, base.y - r},
            {base.x + r, base.y}, {base.x, base.y + r}};
        for (int i = 0; i < 4; ++i) Line(ring[i], ring[(i + 1) % 4], 2.0f, Blue);
    }
}

void DrawBars(float x, float y, const Fighter& fighter, Color color)
{
    constexpr float span = 166.0f;
    Rectangle(x, y, span, 9, Panel);
    Rectangle(x, y, span * fighter.health / MaxHealth, 9, color);
    Rectangle(x, y - 13, span, 5, Panel);
    const float powerRatio = fighter.innerPower / std::max(1.0f, fighter.innerPowerCapacity);
    Rectangle(x, y - 13, span * powerRatio, 5, Blue);
}

std::wstring Stats(const Fighter& fighter)
{
    return L"체력 " + std::to_wstring(std::lround(fighter.health))
        + L"    내공 " + std::to_wstring(std::lround(fighter.innerPower))
        + L" / " + std::to_wstring(std::lround(fighter.innerPowerCapacity));
}

constexpr float SlotWidth = 108.0f;
constexpr float SlotHeight = 19.0f;

float SlotX(std::size_t slot) { return -2.0f * SlotWidth + (slot % 4) * SlotWidth; }
float SlotY(std::size_t slot) { return -height * 0.5f + 73.0f - (slot / 4) * (SlotHeight + 4.0f); }

void DrawHud()
{
    const float left = -width * 0.5f + 24.0f;
    const float right = width * 0.5f - 190.0f;
    const float top = height * 0.5f - 61.0f;
    const float footer = -height * 0.5f + 14.0f;
    const auto& playerSchool = TrainingSchools[setup.playerSchool];
    const auto closest = duel.ClosestOpponent();
    const bool hasEnemy = closest < duel.OpponentCount();
    const auto buttons = settingsPage == SettingsPage::Closed ? MenuButtons() : std::vector<Button>{};
    DrawBars(left, top, duel.Player(), Jade);
    if (hasEnemy) DrawBars(right, top, duel.Opponent(closest), Amber);
    for (std::size_t i = 0; i < Techniques.size(); ++i)
    {
        const bool selected = activeSkillSlot == static_cast<int>(i);
        Rectangle(SlotX(i), SlotY(i), SlotWidth - 5.0f, SlotHeight, selected ? Jade : Panel);
    }
    DrawButtonBackgrounds(buttons, Jade);
    renderer->EndFrame();
    glUseProgram(0);
    glDisable(GL_DEPTH_TEST);

    Text(left, top + 24, L"플레이어 / " + std::wstring(WeaponNames[static_cast<int>(duel.Player().weapon)]), Jade);
    Text(left, top - 29, Stats(duel.Player()), Ink);
    Text(left, top - 47, std::wstring(RealmNames[static_cast<int>(duel.Player().realm)])
        + L"    방어 " + std::wstring(AffinityNames[static_cast<int>(duel.Player().guardAffinity)]), Jade);
    Centered(top + 24, L"무협 전투 훈련", Ink, true);
    Centered(top - 26, attackAimLock.Label(), Jade);
    Text(left, top - 65, playerSchool.name, Jade);
    if (const auto* art = ActivePlayerArt())
        Text(left, top - 83, std::wstring(art->name) + L" / " + std::wstring(SkillName(equippedSkills[activeSkillSlot])), Jade);
    if (hasEnemy)
    {
        const auto& enemy = duel.Opponent(closest);
        const auto& config = setup.enemies[closest];
        const auto& school = TrainingSchools[config.school];
        Text(right, top + 24, L"적 " + std::to_wstring(closest + 1) + L" / "
            + std::wstring(WeaponNames[static_cast<int>(enemy.weapon)]), Amber);
        Text(right, top - 29, Stats(enemy), Ink);
        Text(right, top - 47, std::wstring(RealmNames[static_cast<int>(enemy.realm)])
            + L"    공격 " + std::wstring(AffinityNames[static_cast<int>(EnemyAttackType(config))])
            + L"    방어 " + std::wstring(AffinityNames[static_cast<int>(enemy.guardAffinity)]), Amber);
        Text(right, top - 65, school.name, Amber);
        if (enemy.action.slot >= 0 && enemies[closest].activeSkill.art)
            Text(right, top - 83, SkillName(enemies[closest].activeSkill), Amber);
    }
    Text(right, top - 103, L"남은 적 " + std::to_wstring(duel.LivingOpponents())
        + L" / " + std::to_wstring(duel.OpponentCount()), Muted);
    if (duel.OpponentCount() > 1)
    {
        for (std::size_t i = 0; i < duel.OpponentCount(); ++i)
        {
            const auto& enemy = duel.Opponent(i);
            if (enemy.health <= 0.0f) continue;
            const auto label = Project(enemy.position, 1.84f);
            Centered(label.y, std::to_wstring(i + 1), i == closest ? Ink : Amber, false, label.x);
        }
    }
    if (started && duel.Finished() && duel.OpponentCount() > 0)
    {
        const bool defeated = duel.Player().health <= 0.0f;
        const bool winner = !hasEnemy;
        Centered(-152, defeated ? (winner ? L"무승부" : L"패배") : L"승리", Ink, true);
        Centered(-175, L"R  설정 화면으로 돌아가기", Muted);
    }
    else if (feedbackTime > 0.0f)
        Centered(top - 6, feedback, Ink);

    for (std::size_t i = 0; i < Techniques.size(); ++i)
    {
        const auto skill = equippedSkills[i];
        const bool armed = skill.technique >= 0;
        const bool selected = activeSkillSlot == static_cast<int>(i);
        std::wstring label(1, static_cast<wchar_t>(Techniques[i].key));
        label += L"  ";
        if (armed)
        {
            const auto& move = Techniques[SkillCombatSlot(skill, duel.Player().weapon)];
            const auto prefix = label;
            if (skill.art) label += SkillName(skill);
            if (!skill.art || trainingText->Width(label, false) > SlotWidth - 13.0f)
                label = prefix + std::wstring(AffinityNames[static_cast<int>(move.affinity)])
                    + L"·" + std::wstring(FormNames[static_cast<int>(move.form)]);
        }
        else label += L"—";
        Text(SlotX(i) + 7, SlotY(i) + 5, label, selected ? Panel : (armed ? Ink : Muted));
    }
    Centered(footer, L"WASD 이동   Shift 달리기   Space 방어   방향키 조준   Ctrl 해제   F1·F2 설정   F3 스킬셋   F4 무공록   R 처음으로", Muted);
    DrawButtonLabels(buttons);
}

void DrawSkillset()
{
    const float scale = SettingsScale();
    const auto buttons = SkillsetButtons();
    renderer->BeginFrame();
    glDisable(GL_DEPTH_TEST);
    Rectangle(-width * 0.5f, -height * 0.5f, static_cast<float>(width), static_cast<float>(height),
        {0.02f, 0.035f, 0.045f, 0.78f});
    Rectangle(-294 * scale, -222 * scale, 588 * scale, 427 * scale, {0.27f, 0.36f, 0.40f});
    Rectangle(-294 * scale + 1, -222 * scale + 1, 588 * scale - 2, 427 * scale - 2, Panel);
    Rectangle(-8 * scale, -115 * scale, scale, 272 * scale, {0.27f, 0.36f, 0.40f});
    DrawButtonBackgrounds(buttons, Jade);
    renderer->EndFrame();
    glUseProgram(0);

    const auto* art = availableArts[selectedArt];
    Text(-256 * scale, 175 * scale, L"스킬셋", Ink, true);
    Text(100 * scale, 175 * scale, L"장착 무기  " + std::wstring(WeaponNames[static_cast<int>(draft.player.weapon)]), Jade);
    const auto catalogName = art ? std::wstring(art->name) + L" · "
        + std::wstring(AffinityNames[static_cast<int>(art->affinity)]) : L"공용 초식";
    Centered(135 * scale, catalogName, Ink, false, -140 * scale);
    Text(-256 * scale, 107 * scale, L"등록할 초식", Muted);
    Text(9 * scale, 107 * scale, L"전투 단축키 슬롯", Muted);
    for (std::size_t i = 0; i < Techniques.size(); ++i)
    {
        const std::wstring key(1, static_cast<wchar_t>(Techniques[i].key));
        Text((9.0f + 131.0f * (i % 2)) * scale, (80.0f - 35.0f * (i / 2)) * scale, key,
            i == selectedSkillSlot ? Jade : Muted);
    }
    const auto pages = (catalogSkills.size() + CatalogPageSize - 1) / CatalogPageSize;
    if (pages > 1)
        Centered(-134 * scale, std::to_wstring(catalogPage + 1) + L" / " + std::to_wstring(pages), Muted, false, -140 * scale);
    const auto selected = LoadoutFor(draft)[selectedSkillSlot];
    std::wstring details(SkillName(selected));
    if (selected.art)
    {
        const auto& move = Techniques[SkillCombatSlot(selected, draft.player.weapon)];
        details += L"   " + std::wstring(AffinityNames[static_cast<int>(move.affinity)])
            + L"·" + std::wstring(FormNames[static_cast<int>(move.form)]);
        if (selected.move->original) details += L" · 게임 창작";
    }
    Text(9 * scale, -127 * scale, details, Ink);
    if (selected.art) Text(9 * scale, -149 * scale, selected.art->name, Muted);
    Text(-256 * scale, -182 * scale, L"슬롯 선택 → 초식 클릭   F1 무기 변경", Muted);
    DrawButtonLabels(buttons);
}

void DrawSettings()
{
    const float scale = SettingsScale();
    const bool enemy = settingsPage == SettingsPage::Opponent;
    const auto buttons = MenuButtons();
    renderer->BeginFrame();
    glDisable(GL_DEPTH_TEST);
    Rectangle(-width * 0.5f, -height * 0.5f, static_cast<float>(width), static_cast<float>(height),
        {0.02f, 0.035f, 0.045f, 0.78f});
    const float bottom = enemy ? -222.0f : -175.0f;
    const float panelHeight = 205.0f - bottom;
    Rectangle(-294 * scale, bottom * scale, 588 * scale, panelHeight * scale, {0.27f, 0.36f, 0.40f});
    Rectangle(-294 * scale + 1, bottom * scale + 1, 588 * scale - 2, panelHeight * scale - 2, Panel);
    const float powerY = enemy ? -68.0f : -30.0f;
    Rectangle(-49 * scale, powerY * scale, 92 * scale, 28 * scale, {0.05f, 0.075f, 0.09f});
    DrawButtonBackgrounds(buttons, enemy ? Amber : Jade);
    renderer->EndFrame();
    glUseProgram(0);

    const auto& school = TrainingSchools[enemy ? newEnemy.school : draft.playerSchool];
    const auto* art = FindTrainingArt(school, enemy ? newEnemy.fighter.weapon : draft.player.weapon);
    std::wstring schoolLabel(school.name);
    schoolLabel += L" / ";
    schoolLabel += art ? art->name : L"공용 이펙트";
    Text(-256 * scale, -97 * scale, L"소속", Ink);
    Centered(-97 * scale, schoolLabel, Ink, false, 27 * scale);

    Text(-256 * scale, 175 * scale, enemy ? L"새 적 설정" : L"전투 설정", Ink, true);
    Text(-256 * scale, 93 * scale, L"무기", Ink);
    Text(-256 * scale, 55 * scale, L"경지", Ink);
    Text(-256 * scale, 17 * scale, L"방어 속성", Ink);
    if (enemy)
    {
        Text(-256 * scale, -21 * scale, L"공격 타입", Ink);
        if (art)
            Text(-146 * scale, -21 * scale, std::wstring(AffinityNames[static_cast<int>(art->affinity)]) + L" · 무공 고정", Amber);
    }
    Text(-256 * scale, (powerY + 9) * scale, L"시작 내공", Ink);
    Centered((powerY + 9) * scale, std::to_wstring(enemy ? newEnemy.fighter.innerPower : draft.player.innerPower), Ink, false, -3 * scale);
    Text(156 * scale, (powerY + 9) * scale, L"0 ~ " + std::to_wstring(TrainingInnerPowerLimit), Muted);
    if (enemy)
    {
        if (draft.enemies.empty()) Text(-169 * scale, -134 * scale, L"등록된 적 없음", Muted);
        else
        {
            const auto& selected = draft.enemies[selectedEnemy];
            const auto& fighter = selected.fighter;
            Text(-169 * scale, -134 * scale, L"적 " + std::to_wstring(selectedEnemy + 1)
                + L" / " + std::to_wstring(draft.enemies.size()), Amber);
            Text(-256 * scale, -162 * scale, std::wstring(WeaponNames[static_cast<int>(fighter.weapon)])
                + L" / " + std::wstring(RealmNames[static_cast<int>(fighter.realm)])
                + L" / 공격 " + std::wstring(AffinityNames[static_cast<int>(EnemyAttackType(selected))])
                + L" / 방어 " + std::wstring(AffinityNames[static_cast<int>(fighter.guard)])
                + L" / 내공 " + std::to_wstring(fighter.innerPower)
                + L" / " + std::wstring(TrainingSchools[selected.school].name), Ink);
        }
    }
    Text(-256 * scale, (enemy ? -192 : -140) * scale, L"Esc  닫기", Muted);
    DrawButtonLabels(buttons);
}

void DrawLineages()
{
    const float scale = SettingsScale();
    const auto buttons = MenuButtons();
    const auto& school = TrainingSchools[lineageSchool];
    constexpr std::wstring_view kindNames[]{L"공격형", L"심법", L"경공", L"방어형", L"진법"};
    renderer->BeginFrame();
    glDisable(GL_DEPTH_TEST);
    Rectangle(-width * 0.5f, -height * 0.5f, static_cast<float>(width), static_cast<float>(height),
        {0.02f, 0.035f, 0.045f, 0.78f});
    Rectangle(-294 * scale, -222 * scale, 588 * scale, 427 * scale, {0.27f, 0.36f, 0.40f});
    Rectangle(-294 * scale + 1, -222 * scale + 1, 588 * scale - 2, 427 * scale - 2, Panel);
    for (std::size_t row = 0; row < school.arts.size(); ++row)
        Rectangle(-256 * scale, (53.0f - 47.0f * row) * scale, 512 * scale, 41 * scale,
            {0.12f, 0.17f, 0.20f});
    DrawButtonBackgrounds(buttons, Jade);
    renderer->EndFrame();
    glUseProgram(0);

    Text(-256 * scale, 175 * scale, L"문파·세가 무공록", Ink, true);
    Centered(128 * scale, school.name, Jade);
    for (std::size_t row = 0; row < school.arts.size(); ++row)
    {
        const auto& art = school.arts[row];
        const float y = 53.0f - 47.0f * row;
        Text(-244 * scale, (y + 23) * scale, art.name, Ink);
        Text(104 * scale, (y + 23) * scale, kindNames[static_cast<std::size_t>(art.kind)], Jade);
        if (art.original) Text(168 * scale, (y + 23) * scale, L"게임 창작", Muted);
        if (HasCombatMoves(art, art.weapon))
        {
            const auto details = std::wstring(WeaponNames[static_cast<int>(art.weapon)]) + L" · "
                + std::wstring(AffinityNames[static_cast<int>(art.affinity)]) + L" · "
                + std::to_wstring(art.moves.size()) + L"초식 · F3 등록 가능";
            Text(-244 * scale, (y + 6) * scale, details, Muted);
        }
        else
        {
            Text(-244 * scale, (y + 6) * scale, art.role, Muted);
            Text(168 * scale, (y + 6) * scale, L"기획 등록", Muted);
        }
    }
    Text(-256 * scale, -184 * scale, L"← → 세력 이동   Esc 닫기", Muted);
    DrawButtonLabels(buttons);
}

void Display()
{
    const auto* playerArt = ActivePlayerArt();
    glClearColor(0.045f, 0.065f, 0.082f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    renderer->BeginFrame();
    DrawArena();
    DrawAttackGuide(duel.Player(), AttackGuideSide::Player);
    DrawAttackEffect(duel.Player(), playerArt, true);
    for (std::size_t i = 0; i < enemies.size(); ++i)
    {
        const auto& enemy = duel.Opponent(i);
        const auto* art = enemies[i].activeSkill.art;
        DrawAttackGuide(enemy, AttackGuideSide::Enemy);
        DrawAttackEffect(enemy, art, true);
    }
    DrawFighter(duel.Player(), Jade);
    for (std::size_t i = 0; i < enemies.size(); ++i) DrawFighter(duel.Opponent(i), Amber);
    renderer->EndFrame();

    if (models)
    {
        models->Begin(width, height, PixelsPerMeter(), ArenaScreenOffset);
        models->DrawScenery(scenerySeconds);
        models->DrawFighter(duel.Player(), duel.Player().weapon, playerVisual.pose, true);
        for (std::size_t i = 0; i < enemies.size(); ++i)
        {
            const auto& enemy = duel.Opponent(i);
            models->DrawFighter(enemy, enemy.weapon, enemies[i].visual.pose, false);
        }
        models->End();
    }

    renderer->BeginFrame();
    glDisable(GL_DEPTH_TEST);
    DrawAttackEffect(duel.Player(), playerArt, false);
    DrawClashBurst(duel.Player(), playerVisual);
    for (std::size_t i = 0; i < enemies.size(); ++i)
    {
        const auto& enemy = duel.Opponent(i);
        const auto* art = enemies[i].activeSkill.art;
        DrawAttackEffect(enemy, art, false);
        DrawClashBurst(enemy, enemies[i].visual);
    }
    DrawHud();
    if (settingsPage == SettingsPage::Skillset) DrawSkillset();
    else if (settingsPage == SettingsPage::Lineages) DrawLineages();
    else if (settingsPage != SettingsPage::Closed) DrawSettings();
    glutSwapBuffers();
}

bool Held(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

Input OpponentInput(std::size_t index)
{
    const auto& opponent = duel.Opponent(index);
    auto& state = enemies[index];
    if (opponent.health <= 0.0f || CurrentPhase(opponent) != Phase::Ready || state.moves.empty()) return {};
    const Vec2 delta = duel.Player().position - opponent.position;
    const TrainingSkill skill = state.moves[state.nextMove];
    const int slot = SkillCombatSlot(skill, opponent.weapon);
    state.wait = std::max(0.0f, state.wait - StepSeconds);
    const float distance = Length(delta);
    if (distance > Techniques[slot].reach * 0.8f) return {duel.OpponentApproach(index)};
    if (state.wait > 0.0f) return {{}, -1, true};
    state.activeSkill = skill;
    state.nextMove = (state.nextMove + 1) % state.moves.size();
    state.wait = 0.43f;
    return {delta, slot};
}

void Report(std::size_t index, const StepResult& result, bool showText)
{
    if (result.clash == Clash::OpponentWins || result.clash == Clash::MutualBreak)
        playerVisual.clashBurstTime = ClashBurstDuration;
    if (result.clash == Clash::PlayerWins || result.clash == Clash::MutualBreak)
        enemies[index].visual.clashBurstTime = ClashBurstDuration;
    if (!showText) return;

    if (result.clash == Clash::MutualBreak)
        feedback = L"양쪽 초식 파훼";
    else if (result.clash != Clash::None)
    {
        feedback = result.clash == Clash::PlayerWins ? L"적 초식 파훼" : L"플레이어 초식 파훼";
        if (result.playerHit == Hit::ClashDamage || result.opponentHit == Hit::ClashDamage)
            feedback += L" / 타 초식 잔여 피해";
    }
    else if (result.playerHit == Hit::GuardBroken || result.opponentHit == Hit::GuardBroken)
        feedback = result.playerHit == Hit::GuardBroken ? L"플레이어 방어 내공 부족" : L"적 방어 내공 부족";
    else if (result.playerHit == Hit::Guarded || result.opponentHit == Hit::Guarded)
        feedback = result.playerHit == Hit::Guarded ? L"플레이어 방어 성공" : L"적 방어 성공";
    else return;
    if (enemies.size() > 1) feedback = L"적 " + std::to_wstring(index + 1) + L" / " + feedback;
    feedbackTime = 1.1f;
}

std::span<const StepResult> StepWithSkill(Input input, int skillSlot)
{
    const auto skill = skillSlot < 0 ? TrainingSkill{} : equippedSkills[skillSlot];
    input.slot = SkillCombatSlot(skill, duel.Player().weapon);
    const bool ready = duel.Player().action.slot < 0;
    const auto result = duel.StepGroup(input, enemyInputs);
    if (duel.Player().action.slot < 0) activeSkillSlot = -1;
    else if (ready && input.slot >= 0) activeSkillSlot = skillSlot;
    return result;
}

void Tick(int)
{
    const auto now = Clock::now();
    const double elapsed = std::min(std::chrono::duration<double>(now - previousTick).count(), 0.10);
    previousTick = now;
    scenerySeconds += static_cast<float>(elapsed);
    playerVisual.clashBurstTime = std::max(0.0f, playerVisual.clashBurstTime - static_cast<float>(elapsed));
    for (auto& enemy : enemies)
        enemy.visual.clashBurstTime = std::max(0.0f, enemy.visual.clashBurstTime - static_cast<float>(elapsed));
    if (started && !duel.Finished() && settingsPage == SettingsPage::Closed && GetForegroundWindow() == window)
    {
        accumulator += elapsed;
        const auto ground = world::UnprojectGround({static_cast<float>(Held('D') - Held('A')),
            static_cast<float>(Held('W') - Held('S'))}, 1.0f);
        while (accumulator >= StepSeconds && !duel.Finished())
        {
            const Input input{{ground.x, ground.z}, -1, Held(VK_SPACE), Held(VK_SHIFT),
                attackAimLock.GroundDirection()};
            const int skillSlot = pendingSlot;
            pendingSlot = -1;
            feedbackTime = std::max(0.0f, feedbackTime - StepSeconds);
            const Vec2 playerPosition = duel.Player().position;
            for (std::size_t i = 0; i < enemies.size(); ++i)
            {
                enemies[i].previousPosition = duel.Opponent(i).position;
                enemyInputs[i] = OpponentInput(i);
            }
            const auto results = StepWithSkill(input, skillSlot);
            const auto clash = std::find_if(results.begin(), results.end(),
                [](const auto& result) { return result.clash != Clash::None; });
            Hit playerHit = Hit::None;
            for (std::size_t i = 0; i < results.size(); ++i)
            {
                const auto& result = results[i];
                Report(i, result, clash == results.end() || &result == &*clash);
                const auto& enemy = duel.Opponent(i);
                auto& state = enemies[i];
                state.visual.Update(enemy, true, Length(enemy.position - state.previousPosition) > 0,
                    result.opponentHit, StepSeconds);
                if (result.playerHit == Hit::Damaged || result.playerHit == Hit::GuardBroken
                    || result.playerHit == Hit::ClashDamage) playerHit = result.playerHit;
            }
            playerVisual.Update(duel.Player(), true, Length(duel.Player().position - playerPosition) > 0,
                playerHit, StepSeconds, input.sprint);
            accumulator -= StepSeconds;
        }
    }
    else
    {
        accumulator = 0.0;
        pendingSlot = -1;
        if (!started || duel.Finished())
        {
            playerVisual.Update(duel.Player(), false, false, Hit::None, static_cast<float>(elapsed));
            for (std::size_t i = 0; i < enemies.size(); ++i)
                enemies[i].visual.Update(duel.Opponent(i), false, false, Hit::None, static_cast<float>(elapsed));
        }
    }
    glutPostRedisplay();
    glutTimerFunc(8, Tick, 0);
}

void Keyboard(unsigned char key, int, int)
{
    if (settingsPage != SettingsPage::Closed)
    {
        if (key == 27) settingsPage = SettingsPage::Closed;
        return;
    }
    if (key == 27) { glutLeaveMainLoop(); return; }
    if (key >= 'a' && key <= 'z') key -= 'a' - 'A';
    if (key == 'R') { started = false; Reset(); return; }
    if (!started)
    {
        if (key == '\r' && !setup.enemies.empty()) { Reset(); started = true; }
        return;
    }
    if (duel.Finished()) return;
    for (std::size_t i = 0; i < Techniques.size(); ++i)
        if (key == Techniques[i].key && equippedSkills[i].technique >= 0) pendingSlot = static_cast<int>(i);
}

void SpecialKeyboard(int key, int, int)
{
    switch (key)
    {
    case GLUT_KEY_F1: OpenSettings(SettingsPage::Player); return;
    case GLUT_KEY_F2: OpenSettings(SettingsPage::Opponent); return;
    case GLUT_KEY_F3: OpenSettings(SettingsPage::Skillset); return;
    case GLUT_KEY_F4:
        if (settingsPage == SettingsPage::Lineages) settingsPage = SettingsPage::Closed;
        else OpenSettings(SettingsPage::Lineages);
        return;
    default: break;
    }
    if (settingsPage == SettingsPage::Lineages)
    {
        if (key == GLUT_KEY_LEFT || key == GLUT_KEY_RIGHT) BrowseLineage(key == GLUT_KEY_LEFT ? -1 : 1);
        return;
    }
    if (settingsPage != SettingsPage::Closed) return;
    const auto toggle = [](int& axis, int direction) { axis = axis == direction ? 0 : direction; };
    switch (key)
    {
    case GLUT_KEY_LEFT: toggle(attackAimLock.horizontal, -1); break;
    case GLUT_KEY_RIGHT: toggle(attackAimLock.horizontal, 1); break;
    case GLUT_KEY_UP: toggle(attackAimLock.vertical, 1); break;
    case GLUT_KEY_DOWN: toggle(attackAimLock.vertical, -1); break;
    default: break;
    }
}

void MouseMove(int x, int y)
{
    pointer = {x - width * 0.5f, height * 0.5f - y};
}

void ClickButton(const Button& button)
{
    const bool enemy = settingsPage == SettingsPage::Opponent;
    switch (button.action)
    {
    case ButtonAction::Player: OpenSettings(SettingsPage::Player); break;
    case ButtonAction::Opponent: OpenSettings(SettingsPage::Opponent); break;
    case ButtonAction::Skillset: OpenSettings(SettingsPage::Skillset); break;
    case ButtonAction::Start: Keyboard('\r', 0, 0); break;
    case ButtonAction::Weapon:
        (enemy ? newEnemy.fighter.weapon : draft.player.weapon) = static_cast<Weapon>(button.value);
        break;
    case ButtonAction::Realm:
        (enemy ? newEnemy.fighter.realm : draft.player.realm) = static_cast<Realm>(button.value);
        break;
    case ButtonAction::Guard:
        (enemy ? newEnemy.fighter.guard : draft.player.guard) = static_cast<Affinity>(button.value);
        break;
    case ButtonAction::Attack: newEnemy.fighter.attack = static_cast<Affinity>(button.value); break;
    case ButtonAction::School:
    {
        auto& school = enemy ? newEnemy.school : draft.playerSchool;
        const int count = static_cast<int>(std::size(TrainingSchools));
        school = (school + count + button.value) % count;
        break;
    }
    case ButtonAction::InnerPower:
    {
        auto& power = enemy ? newEnemy.fighter.innerPower : draft.player.innerPower;
        power = std::clamp(power + button.value, 0, TrainingInnerPowerLimit);
        break;
    }
    case ButtonAction::SelectEnemy:
        if (button.value < 0) --selectedEnemy;
        else ++selectedEnemy;
        break;
    case ButtonAction::AddEnemy:
        draft.enemies.push_back(newEnemy);
        selectedEnemy = draft.enemies.size() - 1;
        break;
    case ButtonAction::DeleteEnemy:
        draft.enemies.erase(draft.enemies.begin() + static_cast<std::ptrdiff_t>(selectedEnemy));
        selectedEnemy = draft.enemies.empty() ? 0 : std::min(selectedEnemy, draft.enemies.size() - 1);
        break;
    case ButtonAction::BrowseArt:
        selectedArt = static_cast<std::size_t>((static_cast<int>(selectedArt) + button.value
            + static_cast<int>(availableArts.size())) % static_cast<int>(availableArts.size()));
        RefreshSkillCatalog();
        break;
    case ButtonAction::BrowseSkills:
        catalogPage = static_cast<std::size_t>(static_cast<int>(catalogPage) + button.value);
        break;
    case ButtonAction::SelectSkillSlot: selectedSkillSlot = static_cast<std::size_t>(button.value); break;
    case ButtonAction::AssignSkill:
    case ButtonAction::ClearSkill:
    {
        auto slots = LoadoutFor(draft);
        slots[selectedSkillSlot] = button.action == ButtonAction::AssignSkill ? catalogSkills[button.value] : TrainingSkill{};
        draft.skillsets[static_cast<std::size_t>(draft.player.weapon)] = slots;
        break;
    }
    case ButtonAction::BrowseLineage: BrowseLineage(button.value); break;
    case ButtonAction::Apply:
        setup = draft;
        settingsPage = SettingsPage::Closed;
        if (setup.enemies.empty()) started = false;
        Reset();
        break;
    case ButtonAction::Cancel: settingsPage = SettingsPage::Closed; break;
    }
}

void Mouse(int button, int state, int x, int y)
{
    MouseMove(x, y);
    if (button != GLUT_LEFT_BUTTON || state != GLUT_DOWN) return;
    for (const auto& control : MenuButtons())
    {
        if (!control.Contains(pointer)) continue;
        ClickButton(control);
        return;
    }
}

void Resize(int newWidth, int newHeight)
{
    width = std::max(1, newWidth);
    height = std::max(1, newHeight);
    renderer->Resize(width, height);
}

void Close() { trainingText.reset(); models.reset(); renderer.reset(); }
}

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(width, height);
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glutCreateWindow("");
    if (glewInit() != GLEW_OK) { std::cerr << "OpenGL 초기화 실패\n"; return 1; }
    window = WindowFromDC(wglGetCurrentDC());
    previousWindowProc = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(TrainingWindowProc)));
    if (!previousWindowProc) { std::cerr << "전투 입력 초기화 실패\n"; return 1; }
    SetWindowTextW(window, L"무협 전투 훈련");
    renderer = std::make_unique<Renderer>(width, height);
    if (!renderer->IsInitialized()) { std::cerr << "렌더러 초기화 실패\n"; return 1; }
    try { trainingText = std::make_unique<TrainingText>(); }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
    try
    {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        wchar_t executable[MAX_PATH]{};
        const auto size = GetModuleFileNameW(nullptr, executable, MAX_PATH);
        if (size == 0 || size == MAX_PATH) throw std::runtime_error("전투 에셋 경로를 찾을 수 없음");
        models = std::make_unique<CombatModels>(std::filesystem::path(executable).parent_path() / "Assets" / "Wuxia");
    }
    catch (const winrt::hresult_error& error) { std::cerr << "모델 불러오기 실패 - " << winrt::to_string(error.message()) << '\n'; }
    catch (const std::exception& error) { std::cerr << "모델 불러오기 실패 - " << error.what() << '\n'; }
    Reset();
    previousTick = Clock::now();
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(Display);
    glutReshapeFunc(Resize);
    glutKeyboardFunc(Keyboard);
    glutSpecialFunc(SpecialKeyboard);
    glutMouseFunc(Mouse);
    glutPassiveMotionFunc(MouseMove);
    glutMotionFunc(MouseMove);
    glutCloseFunc(Close);
    glutTimerFunc(8, Tick, 0);
    glutMainLoop();
    Close();
    return 0;
}
