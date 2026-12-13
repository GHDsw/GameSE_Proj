#include "CompoundLayout.h"

#include <algorithm>
#include <cstdlib>

namespace wuxia
{
namespace
{
using Use = CompoundUse;
using Style = CompoundStyle;
using Plans = std::array<CompoundPlotPlan, 6>;

const std::array<Plans, 6> plans{{
    Plans{{
        {L"산문", {{-9,-11,9,4}},
            {{{-8,-9,-3.5,-5},4,1.6}, {{3.5,-9,8,-5},4,1.6}}},
        {L"참배마당", {{-12,-10,10,4}, {-9,-4,12,12}}, {}},
        {L"본전", {{-10,-10,10,8}},
            {{{-14,4,-3.5,14},6,2.5}, {{4,6,12,12},3.7,1.4}}},
        {L"전망마당", {{-9,-9,11,11}},
            {{{-13,7,-7,13},3,1.4}}},
        {L"도관과 객사", {{-3,-11,3,11}},
            {{{-13,5,-4,12},3.4,1.2}, {{5,-11,12,-4},3,1.1}}},
        {L"별전", {{-10,-10,10,8}},
            {{{4,4,13,13},4.7,1.8}, {{-12,6,-5,12},3.2,1.2}}}
    }},
    Plans{{
        {L"산문", {{-12,-10,12,10}},
            {{{-10,-10,-3.5,-5},4.3,1.6}, {{3.5,-10,10,-5},4.3,1.6}}},
        {L"대연무장", {{-12,-12,12,12}}, {}},
        {L"중심 전각", {{-12,-11,12,8}},
            {{{-14,4,-3.5,14},6,2.2}, {{3.5,4,14,14},5.3,1.9}}},
        {L"보조 연무장", {{-12,-12,12,12}}, {}},
        {L"승방과 식당", {{-4,-11,4,11}},
            {{{-14,-12,-4,-4},3.3,1.2}, {{4,-12,14,-4},3.3,1.2},
             {{-14,4,-4,12},3.3,1.2}, {{4,4,14,12},3.3,1.2}}},
        {L"종루와 별전", {{-10,-10,10,9}},
            {{{-10,5,-4,11},6.4,1.5}, {{5,4,13,13},4.2,1.7}}}
    }},
    Plans{{
        {L"세가 정문", {{-7,-11,7,10}},
            {{{-8,-10,-3.5,-5},4.1,1.4}, {{3.5,-10,8,-5},4.1,1.4}}},
        {L"앞마당과 골목", {{-9,-10,10,10}},
            {{{-14,5,-10,13},3.6,1.2}, {{10,-13,14,-5},3.4,1.1}}},
        {L"사당", {{-10,-11,10,10}},
            {{{-14,4,-3.5,14},5.8,1.9}, {{5,5,12,12},4.1,1.4}}},
        {L"주거 안뜰", {{-10,-9,10,10}},
            {{{-14,4,-10,13},3.8,1.1}, {{10,4,14,13},3.8,1.1}}},
        {L"주거 골목", {{-4,-11,4,11}, {-10,-4,10,4}},
            {{{-14,4,-5,13},3.9,1.2}, {{5,4,14,13},3.8,1.2},
             {{-14,-13,-5,-4},3.5,1.1}, {{5,-13,14,-4},3.5,1.1}}},
        {L"사랑채와 창고", {{-7,-10,7,10}},
            {{{-13,4,-4,13},4.1,1.4}, {{5,-12,13,-4},3.2,1.1}}}
    }},
    Plans{{
        {L"수비 정문", {{-8,-11,8,8}},
            {{{-10,-11,-3.5,-5},5,1.3}, {{3.5,-11,10,-5},5,1.3}}},
        {L"연병마당", {{-12,-12,12,12}}, {}},
        {L"가주 대청", {{-11,-10,11,8}},
            {{{-14,4,-3.5,14},5.3,1.8}, {{5,5,13,13},4.2,1.4}}},
        {L"무기 점검마당", {{-10,-12,10,11}},
            {{{-14,5,-10,13},3.1,1.0}}},
        {L"가솔 숙소", {{-5,-11,5,11}},
            {{{-14,-12,-4,-4},3.2,1.0}, {{4,4,14,13},3.2,1.0}}},
        {L"병기고", {{-6,-10,6,10}},
            {{{-13,4,-4,13},4.3,1.2}, {{4,-12,13,-4},4.3,1.2}}}
    }},
    Plans{{
        {L"분타 입구", {{-6,-10,6,8}},
            {{{-7,-10,-3.5,-6},2.3,0.9}, {{3.5,-10,7,-6},2.3,0.9}}},
        {L"공동 마당", {{-10,-10,10,10}},
            {{{-14,6,-10,12},2.2,0.8}}},
        {L"분타 회합소", {{-9,-9,9,9}},
            {{{-13,5,-4,13},3.4,1.3}}},
        {L"배식 마당", {{-9,-11,9,9}},
            {{{6,6,13,12},2.1,0.8}}},
        {L"공동 숙소", {{-4,-10,4,10}},
            {{{-13,-12,-4,-4},2.7,1.0}, {{4,4,13,12},2.7,1.0}}},
        {L"구휼 창고", {{-7,-10,7,9}},
            {{{-13,4,-4,13},3.0,1.0}}}
    }},
    Plans{{
        {L"수운문 관문", {{-7,-11,7,11}},
            {{{-9,-11,-3.5,-6},3.3,1.4}, {{3.5,-11,9,-6},3.3,1.4}}},
        {L"화물 집결장", {{-12,-9,12,9}},
            {{{-14,6,-10,13},2.6,0.9}, {{10,-13,14,-6},2.6,0.9}}},
        {L"수운 회합소", {{-10,-12,10,9}},
            {{{-14,4,-4,14},4.9,1.5}, {{5,5,13,12},3.7,1.3}}},
        {L"짐 검수마당", {{-11,-8,11,8}},
            {{{6,8,13,13},2.5,1.0}}},
        {L"선원 숙소", {{-4,-12,4,12}},
            {{{-13,-12,-4,-4},3.2,1.1}, {{5,4,13,12},3.2,1.1}}},
        {L"수운 창고", {{-6,-11,6,11}},
            {{{-14,4,-4,13},4.0,1.2}, {{4,-13,14,-4},4.0,1.2}}}
    }}
}};

int DirectionTo(const ModuleMap& map, std::size_t from, std::size_t to)
{
    for (int d = North; d <= West; ++d)
        if (map.Neighbor(from, d) == to) return d;
    return -1;
}

int RouteEntrance(const ModuleMap& map, const std::vector<std::size_t>& route, std::size_t cell,
    std::size_t excluded)
{
    const auto it = std::find(route.begin(), route.end(), cell);
    if (it == route.end()) return -1;
    if (it != route.begin() && it[-1] != excluded) return DirectionTo(map, cell, it[-1]);
    if (it + 1 != route.end() && it[1] != excluded) return DirectionTo(map, cell, it[1]);
    return -1;
}

void LinkPlots(CompoundLayout& layout, std::size_t from, std::size_t to, int direction)
{
    layout.plots.at(from).links |= Port(direction);
    layout.plots.at(to).links |= Port(Opposite(direction));
}
}

const CompoundPlotPlan& GetCompoundPlotPlan(CompoundStyle style, CompoundUse use)
{
    return plans[static_cast<std::size_t>(style)][static_cast<std::size_t>(use)];
}

CompoundLayout PlaceCompounds(ModuleMap& map, const std::vector<std::size_t>& route,
    const std::vector<std::size_t>& anchors, const std::vector<CompoundProfile>& profiles,
    const std::function<unsigned(std::size_t)>& roadLinks)
{
    CompoundLayout layout;
    constexpr auto noCell = static_cast<std::size_t>(-1);
    const auto count = roadLinks ? map.Modules().size() : map.InitialCount();
    std::vector<bool> onRoute(count);
    for (const auto cell : route) onRoute[cell] = true;
    const auto entranceTowardRoad = [&](std::size_t cell, std::size_t excluded)
    {
        if (!roadLinks) return RouteEntrance(map, route, cell, excluded);
        const auto links = roadLinks(cell);
        for (int d = North; d <= West; ++d)
            if ((links & Port(d)) && map.Neighbor(cell, d) != excluded) return d;
        return -1;
    };
    for (std::size_t i = 0; i < anchors.size(); ++i)
    {
        const auto anchor = anchors[i];
        const int entrance = entranceTowardRoad(anchor, noCell);
        layout.plots.emplace(anchor, CompoundPlot{i, Use::Court, entrance < 0 ? South : entrance});
    }
    // Reserve every road-facing gate before looking for any optional plots.
    for (std::size_t i = 0; i < anchors.size(); ++i)
    {
        const auto anchor = anchors[i];
        const int towardGate = layout.plots.at(anchor).entrance;
        const auto gate = map.Neighbor(anchor, towardGate);
        if (!gate || map.Seam(anchor, towardGate) == SeamKind::Closed || layout.plots.count(*gate))
        {
            layout.sites.push_back({anchor, towardGate});
            layout.plots.at(anchor).use = Use::Gate;
            continue;
        }
        const int approach = entranceTowardRoad(*gate, anchor);
        const int entrance = approach < 0 ? towardGate : approach;
        layout.sites.push_back({*gate, entrance});
        layout.plots.emplace(*gate, CompoundPlot{i, Use::Gate, entrance});
        LinkPlots(layout, anchor, *gate, towardGate);
    }
    std::vector<std::size_t> buildOrder;
    for (std::size_t i = 0; i < anchors.size(); ++i) buildOrder.push_back(i);
    std::stable_sort(buildOrder.begin(), buildOrder.end(), [&](auto a, auto b)
    { return profiles[a].plotCount > profiles[b].plotCount; });
    for (const auto i : buildOrder)
    {
        const auto anchor = anchors[i];
        const auto profile = profiles[i];
        const int forward = Opposite(layout.plots.at(anchor).entrance);
        const auto origin = map.Modules()[anchor];
        auto court = anchor;
        auto hall = anchor;
        std::size_t plotCount = layout.sites[i].gate == anchor ? 1 : 2;
        const auto addPlot = [&](Use use, std::size_t preferred, int heading, bool higher)
        {
            if (plotCount >= profile.plotCount) return preferred;
            struct Choice { std::size_t from, to; int direction; };
            std::optional<Choice> best;
            int bestScore = 0;
            for (const auto& [from, plot] : layout.plots)
            {
                if (plot.site != i) continue;
                for (int d = North; d <= West; ++d)
                {
                    const auto next = map.Neighbor(from, d);
                    const auto seam = map.Seam(from, d);
                    if (!next || *next >= count || layout.plots.count(*next) || seam == SeamKind::Closed) continue;
                    const auto& terrain = map.Modules()[*next];
                    const auto distance = std::abs(terrain.x - origin.x) + std::abs(terrain.y - origin.y);
                    const auto rise = terrain.heightLevel - map.Modules()[from].heightLevel;
                    const bool rough = terrain.terrain == TerrainKind::Gorge || terrain.terrain == TerrainKind::Cliff;
                    const int grade = higher ? (rise > 0 ? -5 : rise < 0 ? 5 : 0) : (seam == SeamKind::Ramp ? 7 : 0);
                    const bool levelCourt = use == Use::SideCourt && profile.style == Style::Shaolin;
                    const int courtPenalty = levelCourt && (from != preferred || seam != SeamKind::Flat) ? 24 : 0;
                    const int score = courtPenalty + (from == preferred ? 0 : 10)
                        + (plot.use == Use::Gate ? 10 : 0) + (d == heading ? 0 : 3)
                        + grade + (rough ? 5 : 0) + ((onRoute[*next] || (roadLinks && roadLinks(*next))) ? 8 : 0)
                        + static_cast<int>(distance);
                    if (!best || score < bestScore)
                    {
                        best = Choice{from, *next, d};
                        bestScore = score;
                    }
                }
            }
            if (!best) return preferred;
            const auto [from, to, direction] = *best;
            layout.plots.emplace(to, CompoundPlot{i, use, Opposite(direction)});
            LinkPlots(layout, from, to, direction);
            ++plotCount;
            return to;
        };
        if (layout.sites[i].gate == anchor)
            court = addPlot(Use::Court, anchor, forward, false);
        if (profile.style == Style::Shaolin)
            court = addPlot(Use::SideCourt, court, forward, false);
        hall = addPlot(Use::Hall, court, forward, profile.style == Style::Wudang);
        if (profile.style != Style::Shaolin)
            court = addPlot(Use::SideCourt, court, (forward + 1) % 4, false);
        const auto lodging = addPlot(Use::Lodging, court, (forward + 1) % 4, false);
        addPlot(Use::Annex, hall, forward, profile.style == Style::Wudang);
        addPlot(Use::Lodging, lodging, forward, false);
        // Larger compounds grow around their established functional courts and halls.
        while (plotCount < profile.plotCount)
        {
            const auto before = plotCount;
            court = addPlot(Use::SideCourt, court, (forward + 3) % 4, false);
            hall = addPlot(Use::Annex, hall, forward, profile.style == Style::Wudang);
            addPlot(Use::Lodging, court, (forward + 1) % 4, false);
            if (plotCount == before) break;
        }
    }
    for (const auto& [cell, plot] : layout.plots)
    {
        const auto& plan = GetCompoundPlotPlan(profiles[plot.site].style, plot.use);
        const auto turns = (plot.entrance - South + 4) % 4;
        std::vector<Rect> footprints;
        footprints.reserve(plan.buildings.size());
        for (const auto& building : plan.buildings)
            footprints.push_back(ModuleMap::Rotate(building.footprint, turns));
        map.SetCompoundFootprints(cell, std::move(footprints));
    }
    return layout;
}
}
