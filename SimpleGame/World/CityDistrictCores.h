#pragma once

#include <map>
#include "CityLayout.h"

namespace world
{
struct CityDistrictCore
{
    GridCoordinate minimum;
    int span = 1;
};

// Per-generation planner. The source cells must stay alive and unmodified.
// Reservations never steal land or cross the city mask.
class CityDistrictCorePlanner
{
public:
    using Key = std::pair<std::int64_t, std::int64_t>;
    explicit CityDistrictCorePlanner(const std::vector<UrbanCell>& cells);
    bool ReserveSeed(std::uint64_t owner, GridCoordinate seed);
    bool Find(GridCoordinate seed, int span, std::uint64_t owner, GridCoordinate& minimum) const;
    bool TryReserve(std::uint64_t owner, GridCoordinate seed, int preferredSpan, CityDistrictCore& result);
    const std::map<Key, std::uint64_t>& Ownership() const { return owners_; }
private:
    std::map<Key, const UrbanCell*> cells_;
    std::map<Key, std::uint64_t> owners_;
};
}
