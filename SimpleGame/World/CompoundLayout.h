#pragma once

#include "ModuleMap.h"

namespace wuxia
{
enum class CompoundStyle { Wudang, Shaolin, Huizhou, Manor, Guild, River };
enum class CompoundRank { Branch, Regional, Major };
enum class CompoundUse { Gate, Court, Hall, SideCourt, Lodging, Annex };

struct CompoundBuilding
{
    Rect footprint;
    double wallHeight, roofHeight;
};
struct CompoundPlotPlan
{
    const wchar_t* name;
    std::vector<Rect> paving;
    std::vector<CompoundBuilding> buildings;
};
struct CompoundProfile
{
    CompoundStyle style;
    std::size_t plotCount;
};
struct CompoundPlot
{
    std::size_t site;
    CompoundUse use;
    int entrance;
    unsigned links = 0;
};
struct CompoundSite
{
    std::size_t gate;
    int entrance;
};
struct CompoundLayout
{
    std::vector<CompoundSite> sites;
    std::map<std::size_t, CompoundPlot> plots;
};

inline bool IsCompoundCourt(CompoundUse use) { return use == CompoundUse::Court || use == CompoundUse::SideCourt; }
const CompoundPlotPlan& GetCompoundPlotPlan(CompoundStyle style, CompoundUse use);
CompoundLayout PlaceCompounds(ModuleMap& map, const std::vector<std::size_t>& route,
    const std::vector<std::size_t>& anchors, const std::vector<CompoundProfile>& profiles,
    const std::function<unsigned(std::size_t)>& roadLinks = {});
}
