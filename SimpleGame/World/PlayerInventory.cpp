#include "stdafx.h"
#include "ModulePrototype.h"

#include <algorithm>
#include <cmath>

namespace wuxia
{
namespace
{
using namespace combat;
constexpr const wchar_t* weapons[]{L"검", L"도", L"언월도", L"창", L"봉"};
constexpr const wchar_t* realms[]{L"삼류", L"이류", L"일류", L"절정", L"초절정", L"화경"};
constexpr const wchar_t* affinities[]{L"쾌", L"중", L"환"};
constexpr const wchar_t* forms[]{L"참", L"관", L"타"};
constexpr const wchar_t* medicine[]{L"회복환", L"내공단"};
constexpr const wchar_t* elements[]{L"무속성", L"목속성", L"화속성", L"토속성", L"금속성", L"수속성"};

struct FixedArtEntry
{
    std::wstring_view faction;
    const TrainingArt* art;
};

const std::vector<FixedArtEntry>& FixedCombatArts()
{
    static const auto entries = []
    {
        std::vector<FixedArtEntry> result;
        for (const auto& school : TrainingSchools)
            for (const auto& art : school.arts)
                if (HasCombatMoves(art, art.weapon)) result.push_back({school.name, &art});
        return result;
    }();
    return entries;
}

InventoryTile WeaponTile(Weapon weapon, std::wstring detail, bool equipped)
{
    const auto index = static_cast<std::size_t>(weapon);
    return {weapons[index], std::move(detail), static_cast<InventoryIcon>(index), equipped};
}

InventoryTile TechniqueTile(TrainingSkill skill, Weapon weapon)
{
    const int slot = SkillCombatSlot(skill, weapon);
    if (slot < 0) return {L"비어 있음", L"", InventoryIcon::Empty};
    const auto& technique = Techniques[slot];
    const auto name = skill.art && skill.move ? std::wstring(skill.move->name) : std::wstring(L"공용 초식");
    const auto detail = std::wstring(affinities[static_cast<std::size_t>(technique.affinity)]) + L" · "
        + forms[static_cast<std::size_t>(technique.form)];
    return {name, detail, InventoryIcon::Technique};
}

std::wstring Meter(const wchar_t* name, float value, float maximum)
{
    return std::wstring(name) + L" " + std::to_wstring(static_cast<int>(std::ceil(value))) + L" / "
        + std::to_wstring(static_cast<int>(std::ceil(maximum)));
}
}

void ModulePrototype::RebuildSkillCatalog()
{
    fieldCandidate_ = 0;
    fieldCatalog_.clear();
    for (std::size_t i = 0; i < Techniques.size(); ++i)
        if (const TrainingSkill skill{static_cast<int>(i)}; CanEquipSkill(skill, fieldPlayer_.weapon))
            fieldCatalog_.push_back(skill);
    FieldLoadout();
}

bool ModulePrototype::OpenInventory()
{
    if (inventoryOpen_) return true;
    if (!MovementDebugAvailable() || fieldPlayer_.action.slot >= 0) return false;
    inventoryGear_[inventoryGearSlot_] = fieldPlayer_.weapon;
    RebuildSkillCatalog();
    inventoryFeedback_.clear();
    inventoryOpen_ = true;
    return true;
}

InventoryView ModulePrototype::ReadInventory() const
{
    InventoryView view;
    view.realm = std::wstring(L"경지  ") + realms[static_cast<std::size_t>(fieldPlayer_.realm)];
    view.health = Meter(L"체력", fieldPlayer_.health, MaxHealth);
    view.innerPower = Meter(L"내공", fieldPlayer_.innerPower, fieldPlayer_.innerPowerCapacity);
    view.gearSlot = inventoryGearSlot_;
    for (std::size_t i = 0; i < inventoryGear_.size(); ++i)
        view.gear[i] = WeaponTile(inventoryGear_[i], i == inventoryGearSlot_ ? L"현재 사용" : L"전환", i == inventoryGearSlot_);
    view.techniqueSlot = fieldSlot_;
    const auto weapon = fieldPlayer_.weapon;
    const auto& loadout = *fieldLoadouts_[static_cast<std::size_t>(weapon)];
    for (std::size_t i = 0; i < loadout.size(); ++i)
    {
        auto entry = TechniqueTile(loadout[i], weapon);
        entry.name = std::wstring(1, static_cast<wchar_t>(Techniques[i].key)) + L"  " + entry.name;
        view.techniques.push_back(std::move(entry));
    }
    if (!fieldCatalog_.empty())
    {
        view.candidate = TechniqueTile(fieldCatalog_[fieldCandidate_], weapon);
        view.candidatePage = std::to_wstring(fieldCandidate_ + 1) + L"/" + std::to_wstring(fieldCatalog_.size());
    }
    for (const auto& entry : FixedCombatArts())
    {
        const auto& art = *entry.art;
        const auto element = static_cast<std::size_t>(art.element);
        std::wstring detail(entry.faction);
        detail += std::wstring(L" · ") + weapons[static_cast<std::size_t>(art.weapon)] + L" · "
            + affinities[static_cast<std::size_t>(art.affinity)] + L" · " + elements[element];
        InventoryView::Art card{{std::wstring(art.name), std::move(detail), InventoryIcon::Art,
            std::any_of(loadout.begin(), loadout.end(), [&art](TrainingSkill skill) { return skill.art == &art; }),
            -1, static_cast<int>(element)}, {}, true, weapon == art.weapon};
        card.moves.reserve(art.moves.size());
        for (const auto& move : art.moves)
        {
            std::wstring label(move.name);
            const int profile = SkillCombatSlot(NamedSkill(art, move), art.weapon);
            if (profile >= 0) label += std::wstring(L" · ") + forms[static_cast<std::size_t>(Techniques[profile].form)];
            card.moves.push_back(std::move(label));
        }
        view.arts.push_back(std::move(card));
    }
    for (const auto id : learnedSchools_)
    {
        const auto& art = minorSchools_.at(id).art;
        view.arts.push_back({{art.name, DescribeSchoolArt(art), InventoryIcon::Art, equippedSchool_ == id,
            static_cast<int>(art.rarity), static_cast<int>(art.element) + 1},
            {art.name + L" · " + forms[static_cast<std::size_t>(art.form)]}});
    }
    for (std::size_t i = 0; i < std::size(weapons); ++i)
    {
        const auto item = static_cast<Weapon>(i);
        view.items.push_back(WeaponTile(item, L"무기", std::find(inventoryGear_.begin(), inventoryGear_.end(), item) != inventoryGear_.end()));
    }
    for (std::size_t i = 0; i < inventoryMedicine_.size(); ++i)
        view.items.push_back({medicine[i], std::wstring(i == 0 ? L"체력 +35" : L"내공 +25") + L"  ×" +
            std::to_wstring(inventoryMedicine_[i]), InventoryIcon::Medicine});
    view.feedback = inventoryFeedback_;
    return view;
}

void ModulePrototype::ApplyInventory(InventoryCommand command)
{
    if (!inventoryOpen_) return;
    const auto activateGear = [&]
    {
        fieldPlayer_.weapon = inventoryGear_[inventoryGearSlot_];
        RebuildSkillCatalog();
        inventoryFeedback_ = std::to_wstring(inventoryGearSlot_ + 1) + L"번 장비  ·  "
            + weapons[static_cast<std::size_t>(fieldPlayer_.weapon)];
    };
    switch (command.action)
    {
    case InventoryAction::None: break;
    case InventoryAction::Close: CloseInventory(); break;
    case InventoryAction::Gear:
        if (command.index < inventoryGear_.size()) { inventoryGearSlot_ = command.index; activateGear(); }
        break;
    case InventoryAction::Technique:
        if (command.index < Techniques.size()) fieldSlot_ = command.index;
        break;
    case InventoryAction::BrowseTechnique:
        if (!fieldCatalog_.empty())
            fieldCandidate_ = command.direction < 0
                ? (fieldCandidate_ + fieldCatalog_.size() - 1) % fieldCatalog_.size()
                : (fieldCandidate_ + 1) % fieldCatalog_.size();
        break;
    case InventoryAction::EquipTechnique:
        if (!fieldCatalog_.empty())
        {
            FieldLoadout()[fieldSlot_] = fieldCatalog_[fieldCandidate_];
            inventoryFeedback_ = L"공용 초식을 등록했습니다.";
        }
        break;
    case InventoryAction::ClearTechnique:
        FieldLoadout()[fieldSlot_] = {};
        inventoryFeedback_ = L"초식 슬롯을 비웠습니다.";
        break;
    case InventoryAction::EquipArtMove:
        if (command.index < FixedCombatArts().size())
        {
            const auto& art = *FixedCombatArts()[command.index].art;
            if (command.move >= art.moves.size()) break;
            const auto skill = NamedSkill(art, art.moves[command.move]);
            if (!CanEquipSkill(skill, fieldPlayer_.weapon))
            {
                inventoryFeedback_ = L"현재 무기로 사용할 수 없는 초식입니다.";
                break;
            }
            FieldLoadout()[fieldSlot_] = skill;
            inventoryFeedback_ = std::wstring(skill.move->name) + L" · "
                + static_cast<wchar_t>(Techniques[fieldSlot_].key) + L" 슬롯에 등록했습니다.";
        }
        break;
    case InventoryAction::EquipArt:
        if (command.index >= FixedCombatArts().size() && command.index - FixedCombatArts().size() < learnedSchools_.size())
        {
            equippedSchool_ = learnedSchools_[command.index - FixedCombatArts().size()];
            inventoryFeedback_ = minorSchools_.at(*equippedSchool_).art.name + L" 장착  ·  4 사용";
        }
        break;
    case InventoryAction::UseItem:
        if (command.index < std::size(weapons))
        {
            inventoryGear_[inventoryGearSlot_] = static_cast<Weapon>(command.index);
            activateGear();
        }
        else if (const auto item = command.index - std::size(weapons); item < inventoryMedicine_.size())
        {
            auto& value = item == 0 ? fieldPlayer_.health : fieldPlayer_.innerPower;
            const auto maximum = item == 0 ? MaxHealth : fieldPlayer_.innerPowerCapacity;
            if (!inventoryMedicine_[item]) inventoryFeedback_ = L"보유 수량이 없습니다.";
            else if (value >= maximum) inventoryFeedback_ = L"이미 최대치입니다.";
            else
            {
                value = (std::min)(maximum, value + (item == 0 ? 35.0f : 25.0f));
                --inventoryMedicine_[item];
                inventoryFeedback_ = std::wstring(medicine[item]) + L" 사용";
            }
        }
        break;
    }
}

void ModulePrototype::QueueNpcLabel(const world::CameraView& camera, Point position, double height, NpcHeadLabel label) const
{
    const auto dx = position.x - player_.x, dy = position.y - player_.y;
    label.distance = std::hypot(dx, dy);
    if (inventoryOpen_) return;
    const auto point = world::ProjectElevated(static_cast<float>(dx), static_cast<float>(dy),
        static_cast<float>(height - PlayerHeight() + 2.1), camera.pixelsPerMeter);
    label.x = static_cast<int>(std::lround(camera.width * 0.5f + point.x));
    label.y = static_cast<int>(std::lround(camera.height * 0.5f - point.y - 4));
    npcHeadLabels_.push_back(std::move(label));
}
}
