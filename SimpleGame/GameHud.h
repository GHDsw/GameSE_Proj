#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

enum class InventoryIcon { Sword, Saber, Halberd, Spear, Staff, Art, Technique, Medicine, Empty };
enum class InventoryAction { None, Close, Gear, Technique, BrowseTechnique, EquipTechnique, ClearTechnique, EquipArt, EquipArtMove, UseItem };

struct InventoryCommand
{
    InventoryAction action = InventoryAction::None;
    std::size_t index = 0;
    int direction = 0;
    std::size_t move = 0;
};

struct InventoryTile
{
    std::wstring name, detail;
    InventoryIcon icon = InventoryIcon::Empty;
    bool equipped = false;
    int rarity = 0, element = 0;
};

struct InventoryView
{
    std::wstring realm, health, innerPower;
    std::array<InventoryTile, 3> gear;
    std::vector<InventoryTile> techniques, items;
    struct Art
    {
        InventoryTile tile;
        std::vector<std::wstring> moves;
        bool usesTechniqueSlots = false;
        bool compatibleWeapon = true;
    };
    std::vector<Art> arts;
    std::size_t gearSlot = 0, techniqueSlot = 0;
    InventoryTile candidate;
    std::wstring candidatePage, feedback;
};

struct NpcHeadLabel
{
    int x, y;
    double distance;
    std::wstring role, dialogue;
    std::optional<int> affinity;
    int health, maxHealth, innerPower, maxInnerPower;
};

class GameHud
{
public:
    GameHud();
    ~GameHud();
    void Open(bool focusArts = false);
    void DrawInventory(const InventoryView& view, int width, int height);
    void DrawNpcLabels(const std::vector<NpcHeadLabel>& labels, int width, int height);
    InventoryCommand Click(int x, int y);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
