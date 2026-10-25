#include "CityDistrictCores.h"

#include <cmath>

namespace world
{
CityDistrictCorePlanner::CityDistrictCorePlanner(const std::vector<UrbanCell>& cells)
{
    for (const auto& cell : cells)
        if (cell.coordinate.x >= -48 && cell.coordinate.x <= 48
            && cell.coordinate.z >= -48 && cell.coordinate.z <= 48)
            cells_.emplace(Key{ cell.coordinate.x, cell.coordinate.z }, &cell);
}

bool CityDistrictCorePlanner::ReserveSeed(std::uint64_t owner, GridCoordinate seed)
{
    const Key key = { seed.x, seed.z };
    if (owner == 0 || !cells_.count(key)) return false;
    const auto found = owners_.find(key);
    if (found != owners_.end()) return found->second == owner;
    owners_.emplace(key, owner); return true;
}

bool CityDistrictCorePlanner::Find(GridCoordinate seed, int span, std::uint64_t owner,
    GridCoordinate& minimum) const
{
    if (span < 1 || span > 3 || !cells_.count({ seed.x, seed.z })) return false;
    bool found = false;
    double best = -1.0e30;
    for (int dz = 1 - span; dz <= 0; ++dz)
        for (int dx = 1 - span; dx <= 0; ++dx)
        {
            const Key corner = { seed.x + dx, seed.z + dz };
            double suitability = 0.0;
            bool fits = true;
            for (int z = 0; z < span; ++z) for (int x = 0; x < span; ++x)
            {
                const Key key = { corner.first + x, corner.second + z };
                const auto cell = cells_.find(key);
                const auto occupied = owners_.find(key);
                if (cell == cells_.end() || (occupied != owners_.end() && occupied->second != owner))
                { fits = false; continue; }
                if (!std::isfinite(cell->second->flatness) || !std::isfinite(cell->second->hazard))
                { fits = false; continue; }
                suitability += cell->second->flatness - 1.5 * cell->second->hazard;
            }
            if (!fits) continue;
            const double cx = dx + (span - 1) * 0.5, cz = dz + (span - 1) * 0.5;
            const double score = suitability / (span * span) - 0.05 * (cx * cx + cz * cz);
            // Lexicographic loop order resolves exact score ties deterministically.
            if (!found || score > best)
            { minimum = { corner.first, corner.second }; best = score; found = true; }
        }
    return found;
}

bool CityDistrictCorePlanner::TryReserve(std::uint64_t owner, GridCoordinate seed,
    int preferredSpan, CityDistrictCore& result)
{
    if (preferredSpan < 1 || preferredSpan > 3 || !ReserveSeed(owner, seed)) return false;
    for (int span = preferredSpan; span >= 1; --span)
    {
        GridCoordinate minimum;
        if (!Find(seed, span, owner, minimum)) continue;
        for (int z = 0; z < span; ++z) for (int x = 0; x < span; ++x)
            owners_[{ minimum.x + x, minimum.z + z }] = owner;
        result = { minimum, span }; return true;
    }
    return false;
}
}
