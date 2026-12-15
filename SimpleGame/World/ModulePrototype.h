#pragma once

#include "../Scene/Actor.h"
#include "../DebugPanel.h"
#include "../GameHud.h"
#include "../Combat/TrainingArts.h"
#include "BanditEncounters.h"
#include "CityLayout.h"
#include "CompoundLayout.h"
#include "ContinuousWorld.h"
#include "EnvironmentModels.h"
#include "MacroTerrain.h"
#include "MinorSchools.h"
#include "NpcModels.h"
#include "NationalRoads.h"
#include "PlayerMovement.h"
#include "SettlementPopulation.h"
#include "VillageMap.h"
#include "WudangSites.h"
#include <filesystem>
#include <memory>
#include <string>

namespace wuxia
{
enum class ModuleWorld { Expanded, Wudang, Jianghu, Continuous };

class ModulePrototype final : public Actor
{
public:
    explicit ModulePrototype(std::uint64_t seed, std::optional<MacroTerrain> macro = {},
        std::vector<MacroTerrain> expansionTemplates = {}, ModuleWorld world = ModuleWorld::Expanded,
        std::filesystem::path assetDirectory = {});
    void Regenerate(std::uint64_t seed);
    void Tick(double seconds, world::MovementInput input, bool guard = false, bool clearAim = false);
    void Key(unsigned char key);
    void ToggleDebug();
    void AdjustMovementSpeed(int step);
    void ToggleClickTravel();
    bool JumpToClickedTile(const world::CameraView& camera, int x, int y);
    void CycleAtlas();
    void ToggleNationalAtlas();
    void ToggleLocalAtlas();
    bool CloseAtlas();
    void TogglePreviewSize();
    void SelectRegion(int dx, int dy);
    bool ZoomWorldAtlas(int direction);
    float MinimumZoom(const world::CameraView& camera) const;
    void VisitNextVillage();
    void ToggleDestinations();
    void SelectDestination(int step);
    void CancelDestinations() { destinationsOpen_ = false; }
    bool DestinationsOpen() const { return destinationsOpen_; }
    bool SchoolPanelOpen() const { return schoolPanel_.has_value() || manualsOpen_; }
    void ToggleManuals();
    void BeginSeedEdit();
    bool CombatDirection(int x, int y);
    void CloseSchoolPanel() { schoolPanel_.reset(); manualsOpen_ = false; }
    void SelectManual(int step);
    void RenderResidents(Renderer& renderer, const world::CameraView& camera) const;
    bool OpenInventory();
    void CloseInventory() { inventoryOpen_ = false; }
    bool InventoryOpen() const { return inventoryOpen_; }
    bool ModelPreviewOpen() const { return modelPreview_.has_value(); }
    void ToggleModelPreview();
    void BrowseModels(int step);
    InventoryView ReadInventory() const;
    void ApplyInventory(InventoryCommand command);
    void BeginHudFrame() const { npcHeadLabels_.clear(); }
    const std::vector<NpcHeadLabel>& NpcHeadLabels() const { return npcHeadLabels_; }
    bool EditingSeed() const { return editingSeed_; }
    void CancelSeedEdit();
    void Follow(world::CameraView& camera) const;
    DebugPanelData Diagnostics() const;
    void Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const override;
    void RenderFigure(Renderer& renderer, const world::CameraView& camera, bool enemy) const;

private:
    void PrepareNearby();
    void GenerateContinuous(std::uint64_t seed);
    void PrepareContinuous();
    void MoveToContinuousCell(ContinuousWorld::Cell cell);
    bool HasNationalAtlas() const { return world_ == ModuleWorld::Jianghu || continuous_; }
    unsigned ContinuousRoads(std::size_t index) const;
    void RenderContinuousLocalAtlas(Renderer& renderer, const world::CameraView& camera) const;
    bool MovementDebugAvailable() const { return !editingSeed_ && !atlasMode_ && !destinationsOpen_
        && !SchoolPanelOpen() && !inventoryOpen_ && !ModelPreviewOpen(); }
    double MovementSpeedMultiplier() const;
    std::optional<std::size_t> PickTile(const world::CameraView& camera, int x, int y) const;
    void RenderAtlas(Renderer& renderer, const world::CameraView& camera) const;
    void RenderNationalAtlas(Renderer& renderer, const world::CameraView& camera) const;
    void RenderWorldAtlas(Renderer& renderer, const world::CameraView& camera) const;
    void RefreshWorldAtlas();
    void StartFieldAttack(int slot, combat::MartialArtElement element = {}, int manualDamage = 1);
    void UpdateFieldCombat(double seconds, bool guard);
    void ResetFieldActions();
    void RenderFieldCombat(Renderer& renderer, const world::CameraView& camera) const;
    void RebuildSkillCatalog();
    combat::TrainingSkillset& FieldLoadout();
    bool FieldReachable(Point from, Point to) const;
    void QueueNpcLabel(const world::CameraView& camera, Point position, double height,
        NpcHeadLabel label) const;
    bool DrawCharacterModel(Renderer& renderer, const world::CameraView& camera, Point position,
        double ground, double eyeHeight, const NpcPose& pose, bool canOccludePlayer = true) const;
    bool UseSchool();
    void SchoolAction(unsigned char key);
    void LearnSchoolArt(std::size_t school);
    void UpdateSchoolTrial(double seconds);
    bool StrikeSchoolTrial(Strike kind, int damage);
    void MoveEnemy(double seconds);
    bool UseFerry(ContinuousWorld::Cell cell);
    void RenderBandits(Renderer& renderer, const world::CameraView& camera) const;
    void InteractWithResident(bool help);
    std::vector<Resident*> NearbyResidents(const Ground& ground, double range);
    bool ResidentHostile(const Resident& resident) const;
    void DamageResident(Resident& resident);
    Resident* FindResident(const Ground& ground, double range, const combat::Fighter* attack = nullptr);
    std::size_t DestinationCount() const;
    void MoveToDestination();
    bool OpenFactionRegion(const GeographicSite& site);
    bool OpenRegion(const char* asset, const GeographicSite* faction, const CitySite* city);
    bool OpenRoad(std::size_t road);
    void SaveRoadVillages();
    void SwitchRegion(MacroTerrain terrain, const GeographicSite* faction, const CitySite* city,
        std::optional<std::size_t> road = {});
    bool InLocalRegion() const { return localFaction_ || localCity_ || localRoad_; }
    bool UseCityEntrance();
    void ReturnToRegion();
    double PlayerHeight() const;
    int PreviewWidth() const;
    int PreviewDepth() const;

    struct DrawRange { GLint first = 0; GLsizei count = 0; };
    struct Occluder
    {
        DrawRange mesh;
        std::size_t cell;
        bool terrain;
        float left, right, bottom, top;
    };
    struct RenderBlock
    {
        float left, right, bottom, top;
        DrawRange terrain, debug;
        std::size_t firstOccluder = 0, endOccluder = 0;
    };
    using BlockKey = std::pair<std::int64_t, std::int64_t>;
    struct Geometry
    {
        world::WorldPosition anchor;
        std::unique_ptr<Renderer::RetainedSurface> surface;
        std::vector<RenderBlock> blocks;
        std::vector<Occluder> occluders;
        DrawRange debugRoutes;
    };
    Geometry BuildGeometry(std::int64_t x, std::int64_t y, int width, int depth, bool showRoutes) const;
    void DrawGeometry(Renderer& renderer, const Geometry& geometry, const world::CameraView& camera, float height) const;

    ModuleMap map_;
    VillageMap villageMap_;
    ResidentBlocks settlementResidents_;
    MinorSchools minorSchools_;
    std::vector<std::size_t> learnedSchools_;
    std::optional<std::size_t> equippedSchool_, schoolPanel_;
    std::size_t selectedManual_ = 0;
    bool manualsOpen_ = false;
    struct SchoolTrial
    {
        std::size_t school;
        Point target;
        int hits, stamina;
        bool duel;
        double nextAttack = 0;
    };
    struct SchoolOrder { std::size_t school, target; };
    std::optional<SchoolTrial> schoolTrial_;
    std::optional<SchoolOrder> schoolOrder_;
    double manualCooldown_ = 0;
    std::size_t nextVillage_ = 0;
    std::size_t villageVisitLimit_ = 0;
    std::vector<std::wstring> residentFeedback_;
    std::optional<NpcId> speakingNpc_;
    std::wstring npcSpeech_;
    double speechSeconds_ = 0;
    mutable std::vector<NpcHeadLabel> npcHeadLabels_;
    std::optional<MacroTerrain> macro_;
    std::unique_ptr<ContinuousWorld> continuous_;
    std::unique_ptr<BanditEncounters> bandits_;
    std::optional<ContinuousWorld::Cell> ferryDestination_;
    bool ferryCleared_ = false;
    unsigned ferryTrips_ = 0;
    std::map<std::size_t, const CitySite*> continuousCityPlots_;
    std::vector<MacroTerrain> expansionTemplates_;
    std::vector<std::vector<std::size_t>> routes_;
    std::vector<std::size_t> siteCells_;
    std::vector<GeographicSite> activeSites_;
    std::vector<const GeographicSite*> remoteSites_;
    std::vector<const CitySite*> availableCities_;
    std::vector<std::size_t> availableRoads_;
    const CitySite* localCity_ = nullptr;
    std::optional<std::size_t> localRoad_;
    std::map<std::pair<std::size_t, std::uint64_t>, VillageMap> visitedRoadVillages_;
    CityId nationalCity_ = CityId::kaifeng;
    const GeographicSite* localFaction_ = nullptr;
    struct RegionalState
    {
        MacroTerrain terrain;
        VillageMap villages;
        Point player;
        std::uint64_t seed;
        bool fullMap;
        int regionX, regionY;
    };
    std::optional<RegionalState> regionalState_;
    std::filesystem::path assetDirectory_;
    EnvironmentModels environmentModels_;
    NpcModels npcModels_;
    std::optional<std::size_t> modelPreview_;
    std::wstring destinationError_;
    CompoundLayout compounds_;
    CityLayout city_;
    std::vector<unsigned> approach_;
    std::size_t destination_ = 0;
    bool destinationsOpen_ = false;
    int regionX_ = 0, regionY_ = 0, atlasMode_ = 0;
    bool fullMap_ = true;
    ModuleWorld world_;
    std::uint64_t seed_ = 0;
    Geometry geometry_;
    std::map<BlockKey, Geometry> expansionGeometry_;
    std::optional<BlockKey> lastDrawBlock_;
    BlockKey worldFocus_{0,0};
    int worldStride_ = 1;
    std::vector<std::optional<ModuleInstance>> worldAtlas_;
    Point player_, enemy_, facing_{1, 0};
    double characterAnimationTime_ = 0;
    NpcMotion playerLocomotion_ = NpcMotion::Idle;
    static constexpr double FieldClashDuration = 0.32;
    static constexpr float FieldHealthUnit = 12.0f;
    struct FieldEnemy
    {
        combat::Fighter fighter{};
        std::uint64_t playerAttack = 0;
        bool hitByPlayer = false;
        double burst = 0;
        bool moving = false;
    };
    struct FieldResident
    {
        FieldEnemy enemy;
        double cooldown = 0;
        bool engaged = false;
    };
    combat::Fighter fieldPlayer_{{}, {1, 0}, combat::Weapon::Sword, combat::Affinity::Quick};
    FieldEnemy fieldDummy_;
    std::map<const Bandit*, FieldEnemy> fieldBandits_;
    std::map<NpcId, FieldResident> fieldResidents_;
    std::vector<combat::Contact> fieldContacts_;
    const BanditEncounter* activeEncounter_ = nullptr;
    combat::MartialArtElement fieldElement_{};
    double playerBurst_ = 0;
    std::uint64_t fieldAttack_ = 0;
    int attackLockX_ = 0, attackLockY_ = 0, fieldManualDamage_ = 1;
    bool fieldAuxHit_ = false;
    std::array<std::optional<combat::TrainingSkillset>, 5> fieldLoadouts_;
    std::vector<combat::TrainingSkill> fieldCatalog_;
    std::size_t fieldSlot_ = 0, fieldCandidate_ = 0;
    bool inventoryOpen_ = false;
    std::array<combat::Weapon, 3> inventoryGear_{combat::Weapon::Sword, combat::Weapon::Saber, combat::Weapon::Staff};
    std::size_t inventoryGearSlot_ = 0;
    std::array<int, 2> inventoryMedicine_{2, 2};
    std::wstring inventoryFeedback_;
    bool debug_ = false, editingSeed_ = false;
    int movementSpeedStep_ = 0;
    bool clickTravel_ = false;
    std::string seedInput_;
};

class ModuleFigure final : public Actor
{
public:
    ModuleFigure(const ModulePrototype& prototype, bool enemy)
        : Actor({}, 0, {}), prototype_(prototype), enemy_(enemy) {}
    void Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const override
    { prototype_.RenderFigure(renderer, camera, enemy_); }
private:
    const ModulePrototype& prototype_;
    bool enemy_;
};

class ResidentsActor final : public Actor
{
public:
    explicit ResidentsActor(const ModulePrototype& prototype) : Actor({}, 0, {}), prototype_(prototype) {}
    void Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const override
    { prototype_.RenderResidents(renderer, camera); }
private:
    const ModulePrototype& prototype_;
};
}
