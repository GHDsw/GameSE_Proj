#pragma once

#include <cstdint>
#include <limits>

namespace world
{
constexpr std::int64_t kChunkSize = 128;
constexpr std::int64_t kSectorSize = 1024;
constexpr std::int64_t kRegionSize = 8192;
constexpr std::int64_t kMacroRegionSize = 65536;
constexpr std::uint64_t kWorldSeed = 0x6D4574726F706F6CULL;
constexpr std::uint32_t kGeneratorVersion = 1;

struct WorldPosition
{
    std::int64_t x = 0;
    std::int64_t z = 0;
};

struct GridCoordinate
{
    std::int64_t x = 0;
    std::int64_t z = 0;
};

struct Address
{
    GridCoordinate chunk;
    GridCoordinate sector;
    GridCoordinate region;
    GridCoordinate macroRegion;
};

// C++ integer division rounds toward zero; world tiles must round down instead.
inline std::int64_t FloorDiv(std::int64_t value, std::int64_t positiveDivisor)
{
    const std::int64_t quotient = value / positiveDivisor;
    const std::int64_t remainder = value % positiveDivisor;
    return quotient - (remainder < 0 ? 1 : 0);
}

inline std::int64_t FloorMod(std::int64_t value, std::int64_t positiveDivisor)
{
    const std::int64_t remainder = value % positiveDivisor;
    return remainder < 0 ? remainder + positiveDivisor : remainder;
}

inline GridCoordinate GridAt(WorldPosition position, std::int64_t tileSize)
{
    return { FloorDiv(position.x, tileSize), FloorDiv(position.z, tileSize) };
}

inline Address AddressAt(WorldPosition position)
{
    return {
        GridAt(position, kChunkSize),
        GridAt(position, kSectorSize),
        GridAt(position, kRegionSize),
        GridAt(position, kMacroRegionSize)
    };
}

inline bool TryAdd(std::int64_t value, std::int64_t delta, std::int64_t& result)
{
    if (delta > 0 && value > (std::numeric_limits<std::int64_t>::max)() - delta)
        return false;
    if (delta < 0 && value < (std::numeric_limits<std::int64_t>::min)() - delta)
        return false;
    result = value + delta;
    return true;
}

inline bool TryMove(WorldPosition position, std::int64_t dx, std::int64_t dz,
    WorldPosition& result)
{
    WorldPosition moved;
    if (!TryAdd(position.x, dx, moved.x) || !TryAdd(position.z, dz, moved.z))
        return false;
    result = moved;
    return true;
}

class FloatingOrigin
{
public:
    void Rebase(WorldPosition focus)
    {
        anchor_.x = FloorDiv(focus.x, kChunkSize) * kChunkSize;
        anchor_.z = FloorDiv(focus.z, kChunkSize) * kChunkSize;
    }

    WorldPosition Anchor() const { return anchor_; }

    // Presentation-only offset; never changes world addresses or generation.
    void SetCameraOffset(float x, float z) { cameraOffsetX_ = x; cameraOffsetZ_ = z; }
    bool TryCameraToLocal(WorldPosition position, float& x, float& z) const
    {
        if (!TryToLocal(position, x, z)) return false;
        x += cameraOffsetX_; z += cameraOffsetZ_;
        return true;
    }

    bool TryToLocal(WorldPosition position, float& x, float& z) const
    {
        return TryDifference(position.x, anchor_.x, x)
            && TryDifference(position.z, anchor_.z, z);
    }

private:
    static bool TryDifference(std::int64_t value, std::int64_t origin, float& result)
    {
        // Unsigned subtraction preserves a one-unit difference even at int64 limits.
        const bool negative = value < origin;
        const std::uint64_t magnitude = negative
            ? static_cast<std::uint64_t>(origin) - static_cast<std::uint64_t>(value)
            : static_cast<std::uint64_t>(value) - static_cast<std::uint64_t>(origin);
        constexpr std::uint64_t kMaxLocalDistance = 32768;
        if (magnitude > kMaxLocalDistance)
            return false;
        result = static_cast<float>(magnitude) * (negative ? -1.0f : 1.0f);
        return true;
    }

    WorldPosition anchor_;
    float cameraOffsetX_ = 0.0f;
    float cameraOffsetZ_ = 0.0f;
};
}
