#include "LakeTopology.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace world
{
namespace
{
template<class Function>
void Neighbors(HydrologyIndex index, const HydrologyResult& result, Function function)
{
    const auto x = static_cast<std::int64_t>(index % result.width), z = static_cast<std::int64_t>(index / result.width);
    for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx)
    {
        const auto nx = x + dx, nz = z + dz;
        if ((dx || dz) && nx >= 0 && nz >= 0 && nx < static_cast<std::int64_t>(result.width) && nz < static_cast<std::int64_t>(result.height))
            function(static_cast<HydrologyIndex>(nz * result.width + nx));
    }
}
bool Canceled(const std::atomic_bool* cancel) { return cancel && cancel->load(std::memory_order_relaxed); }
}
bool BuildLakeTopology(HydrologyResult& result, const std::atomic_bool* cancel)
{
    // Lower-star union sweep: process an entire equal-height event together, so a
    // saddle plateau joins all touching pools once, without artificial binary chains.
    std::vector<HydrologyIndex> parent(result.cells.size(), kNoHydrologyCell), rootNode(result.cells.size(), kNoHydrologyCell);
    const auto find = [&](HydrologyIndex cell)
    {
        auto root = cell;
        while (parent[root] != root) root = parent[root];
        while (parent[cell] != cell) { const auto next = parent[cell]; parent[cell] = root; cell = next; }
        return root;
    };
    struct Contact { HydrologyIndex added, lower, node; };
    struct Event
    {
        std::vector<HydrologyIndex> added;
        std::map<HydrologyIndex, std::pair<HydrologyIndex, HydrologyIndex>> lower;
    };
    for (HydrologyIndex l = 0; l < result.lakes.size(); ++l)
    {
        auto& lake = result.lakes[l];
        auto sorted = lake.cells;
        std::sort(sorted.begin(), sorted.end(), [&](HydrologyIndex a, HydrologyIndex b)
        { return result.cells[a].groundHeight != result.cells[b].groundHeight
            ? result.cells[a].groundHeight < result.cells[b].groundHeight : a < b; });
        const auto firstNode = result.depressions.size();
        for (std::size_t begin = 0; begin < sorted.size();)
        {
            if (Canceled(cancel)) return false;
            const double level = result.cells[sorted[begin]].groundHeight;
            auto end = begin + 1;
            while (end < sorted.size() && result.cells[sorted[end]].groundHeight == level) ++end;
            std::vector<Contact> contacts;
            for (auto i = begin; i < end; ++i)
                Neighbors(sorted[i], result, [&](HydrologyIndex next)
                {
                    if (result.cells[next].lake == l && parent[next] != kNoHydrologyCell)
                        contacts.push_back({sorted[i], next, rootNode[find(next)]});
                });
            for (auto i = begin; i < end; ++i) parent[sorted[i]] = sorted[i];
            for (auto i = begin; i < end; ++i)
                Neighbors(sorted[i], result, [&](HydrologyIndex next)
                {
                    if (result.cells[next].lake != l || parent[next] == kNoHydrologyCell) return;
                    const auto a = find(sorted[i]), b = find(next);
                    parent[(std::max)(a, b)] = (std::min)(a, b);
                });
            std::map<HydrologyIndex, Event> events;
            for (auto i = begin; i < end; ++i) events[find(sorted[i])].added.push_back(sorted[i]);
            for (const auto& contact : contacts)
            {
                auto& lower = events[find(contact.added)].lower;
                const auto pair = std::make_pair(contact.lower, contact.added);
                const auto found = lower.find(contact.node);
                if (found == lower.end() || pair < found->second) lower[contact.node] = pair;
            }
            for (auto& entry : events)
            {
                auto& event = entry.second;
                HydrologyIndex node;
                if (event.lower.size() == 1) node = event.lower.begin()->first;
                else
                {
                    node = static_cast<HydrologyIndex>(result.depressions.size());
                    DepressionNode added; added.lake = l; added.activationHeight = level;
                    for (const auto& lower : event.lower)
                    {
                        added.children.push_back(lower.first);
                        auto& child = result.depressions[lower.first];
                        child.parent = node; child.spillHeight = level;
                        child.spillInside = lower.second.first; child.spillOutside = lower.second.second;
                    }
                    result.depressions.push_back(std::move(added));
                }
                rootNode[entry.first] = node;
                auto& target = result.depressions[node];
                target.ownCells.insert(target.ownCells.end(), event.added.begin(), event.added.end());
                for (const auto cell : event.added) result.cells[cell].depression = node;
            }
            begin = end;
        }
        lake.hierarchyRoot = rootNode[find(sorted.front())];
        auto& root = result.depressions[lake.hierarchyRoot];
        root.spillHeight = lake.spillHeight; root.spillInside = lake.spillInside; root.spillOutside = lake.spillOutside;
        const double datum = lake.sortedGround.front();
        for (auto n = firstNode; n < result.depressions.size(); ++n)
        {
            auto& node = result.depressions[n];
            node.subtreeCells = node.ownCells.size();
            for (const auto cell : node.ownCells) node.relativeGroundSum += result.cells[cell].groundHeight - datum;
            for (const auto child : node.children)
            {
                node.subtreeCells += result.depressions[child].subtreeCells;
                node.relativeGroundSum += result.depressions[child].relativeGroundSum;
                node.capacityAtActivation += result.depressions[child].capacityAtSpill;
            }
            node.capacityAtSpill = (std::max)(0.0, (node.subtreeCells * (node.spillHeight - datum) - node.relativeGroundSum) * lake.cellArea);
            if (!std::isfinite(node.capacityAtSpill) || node.activationHeight >= node.spillHeight
                || node.capacityAtActivation > node.capacityAtSpill + 1e-6 * (std::max)(1.0, node.capacityAtSpill)) return false;
        }
    }

    // Contract each potential lake to its earliest drainage cell. Its canonical
    // outgoing receiver always precedes it, preserving a DAG after contraction.
    std::vector<HydrologyIndex> lakeNode(result.lakes.size(), kNoHydrologyCell);
    result.flowGraph.reserve(result.cells.size());
    for (const auto index : result.drainageOrder)
    {
        if (Canceled(cancel)) return false;
        auto& cell = result.cells[index];
        if (cell.lake != kNoHydrologyCell && lakeNode[cell.lake] != kNoHydrologyCell)
        { cell.flowNode = lakeNode[cell.lake]; continue; }
        cell.flowNode = static_cast<HydrologyIndex>(result.flowGraph.size());
        result.flowGraph.push_back({index, cell.lake, kNoHydrologyCell});
        if (cell.lake != kNoHydrologyCell) lakeNode[cell.lake] = cell.flowNode;
    }
    for (HydrologyIndex i = 0; i < result.flowGraph.size(); ++i)
    {
        auto& node = result.flowGraph[i];
        const auto receiver = node.lake == kNoHydrologyCell ? result.cells[node.cell].downstream : result.lakes[node.lake].spillOutside;
        if (receiver == kNoHydrologyCell) continue;
        node.downstream = result.cells[receiver].flowNode;
        if (node.downstream >= i) return false;
    }
    return !Canceled(cancel);
}
}
