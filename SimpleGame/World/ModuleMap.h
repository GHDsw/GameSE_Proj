#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <functional>
#include <optional>
#include <vector>

namespace wuxia
{
constexpr double moduleSize = 32, portalHalfWidth = 3, portalDepth = 8, heightStep = 3;
constexpr double rampDepth = 4.5; // Horizontal run inside each of the two connected modules.
constexpr double characterRadius = 0.42;
constexpr double boundaryWallThickness = 0.45;
enum Direction { North, East, South, West };
enum class SeamKind { Closed, Flat, Ramp };
enum class TerrainKind { Plain, Hill, Mountain, Gorge, Cliff };
inline constexpr std::array<int, 4> directionX{0, 1, 0, -1}, directionY{1, 0, -1, 0};
inline constexpr unsigned Port(int direction) { return 1u << direction; }
inline constexpr int Opposite(int direction) { return (direction + 2) % 4; }

struct Point { double x = 0, y = 0; };
struct Rect { double left, bottom, right, top; };
struct ModuleTemplate
{
    unsigned id, ports;
    Rect floor, arena;
    std::array<Rect, 2> obstacles;
    unsigned visualStyle;
};
struct ModuleInstance
{
    std::int64_t x, y, heightLevel;
    unsigned templateId, rotation, ports;
    std::uint64_t decorationSeed;
    TerrainKind terrain = TerrainKind::Plain;
};
struct MapSettings
{
    int width = 5, depth = 5;
    std::int64_t baseLevel = 0;
    std::optional<unsigned> heightBands; // Set only when a specific test needs bounded levels.
};
struct Ground
{
    std::size_t module = 0;
    double elevation = 0; // Relative to the map origin's base level.
    int ramp = -1;
};
struct TerrainPlacement
{
    std::int64_t level = 0; // Relative to MapSettings::baseLevel.
    unsigned ramps = 0;
    TerrainKind terrain = TerrainKind::Plain;
};
struct ExpansionTerrain
{
    double level = 0;
    TerrainKind terrain = TerrainKind::Plain;
};
using ExpansionSource = std::function<ExpansionTerrain(std::int64_t, std::int64_t)>;
using StreamTerrainSource = std::function<std::optional<TerrainPlacement>(std::int64_t, std::int64_t)>;
class ModuleMap
{
public:
    static ModuleMap Generate(MapSettings settings, std::uint64_t seed);
    static ModuleMap Stream(std::uint64_t seed, StreamTerrainSource source);
    static ModuleMap FromTerrain(MapSettings settings, const std::vector<TerrainPlacement>& cells,
        std::size_t start, std::uint64_t seed);
    static const ModuleTemplate& Template(unsigned id);
    static unsigned RotatePorts(unsigned ports, unsigned turns);
    static Rect Rotate(Rect rectangle, unsigned turns);
    const MapSettings& Settings() const { return settings_; }
    const std::vector<ModuleInstance>& Modules() const { return modules_; }
    std::size_t Start() const { return start_; }
    bool TerrainDriven() const { return terrainDriven_; }
    std::size_t InitialCount() const { return static_cast<std::size_t>(settings_.width) * settings_.depth; }
    void EnableExpansion(std::uint64_t seed, ExpansionSource source, double blendModules);
    void PrepareExpansionBlock(std::int64_t x, std::int64_t y, int side);
    std::optional<std::size_t> IndexAt(std::int64_t x, std::int64_t y) const;
    std::optional<ModuleInstance> PreviewCell(std::int64_t x, std::int64_t y) const;
    Point Center(std::size_t index) const;
    Point Edge(std::size_t index, int direction, double inward = 0) const;
    std::optional<std::size_t> Neighbor(std::size_t index, int direction) const;
    SeamKind Seam(std::size_t index, int direction) const;
    SeamKind SeamBetween(const ModuleInstance& from, const ModuleInstance& to, int direction) const;
    Rect Placed(std::size_t index, Rect local) const;
    void SetCompoundFootprints(std::size_t index, std::vector<Rect> footprints);
    const std::vector<Rect>* CompoundFootprints(std::size_t index) const;
    double Level(std::size_t index) const;
    std::optional<Ground> Sample(Point point, double radius = characterRadius) const;
    Point Move(Point from, Point displacement) const;
    bool Validate() const; // Checks the original layout.

private:
    struct BoundarySample
    {
        std::int64_t x, y, level;
        TerrainKind terrain;
    };
    bool CanStep(Point from, Point to) const;
    void PrepareCell(std::int64_t x, std::int64_t y);
    MapSettings settings_;
    std::vector<ModuleInstance> modules_;
    std::size_t start_ = 0;
    bool terrainDriven_ = false;
    std::optional<std::uint64_t> expansionSeed_;
    ExpansionSource expansionSource_;
    StreamTerrainSource streamSource_;
    double expansionBlend_ = 256;
    std::vector<BoundarySample> expansionBoundary_;
    std::map<std::pair<std::int64_t, std::int64_t>, std::size_t> extension_;
    std::map<std::size_t, std::vector<Rect>> compoundFootprints_;
};

enum class Strike { Slash, Pierce, Hit };
bool StrikeContains(Strike kind, Point origin, Point facing, Point target);
}
