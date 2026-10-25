#pragma once

#include <future>
#include "CityLayout.h"
#include "CityViewMode.h"
#include "CityInspection.h"
#include "CityDesignRules.h"
#include "CityDiagnostics.h"
#include "../Scene/SceneGraph.h"

namespace world
{
// One opt-in city preview at a time, not unrestricted city streaming.
class CityPrototypeView
{
public:
    void Request(const TerrainGenerator& terrain, const CityGenerator& cities,
        const TransportGenerator& transport, CitySampleKind sample = CitySampleKind::Representative);
    void RequestNextSample(const TerrainGenerator& terrain, const CityGenerator& cities,
        const TransportGenerator& transport) { Request(terrain, cities, transport, NextCitySample(sampleCursor_)); }
    CitySampleKind SampleKind() const { return sampleKind_; }
    // Consumes completed CPU generation and creates Actors on the main thread.
    bool Update(WorldPosition& arrival);
    bool IsLoading() const { return pending_.valid(); }
    bool HasLayout() const { return ready_; }
    std::size_t DiagnosticObservationCount() const { return observations_; }
    void WriteDiagnostics() const;
    void CycleViewMode() { viewMode_ = NextCityViewMode(viewMode_); }
    CityViewMode ViewMode() const { return viewMode_; }
    bool FocusFacility(WorldPosition& arrival, bool reverse);
    const CityInspectionTarget* InspectedFacility() const
    { return inspectionSelected_ ? &inspectionTargets_[inspectionIndex_] : nullptr; }
    std::size_t InspectionCount() const { return inspectionTargets_.size(); }
    std::size_t InspectionNumber() const { return inspectionSelected_ ? inspectionIndex_ + 1 : 0; }
    void Render(Renderer& renderer, const FloatingOrigin& origin, WorldPosition camera,
        float pixelsPerMeter, int viewportSize) const;

private:
    struct Result
    {
        bool success = false;
        CityLayout layout;
        std::string report;
        std::size_t observations = 0;
        CitySampleKind sample = CitySampleKind::Representative;
        CityComparisonSummary summary;
    };
    std::future<Result> pending_;
    SceneGraph groundScene_;
    SceneGraph parcelScene_;
    SceneGraph publicSpaceScene_;
    SceneGraph streetScene_;
    SceneGraph buildingScene_;
    SceneGraph markerScene_;
    SceneGraph inspectionScene_;
    std::vector<CityInspectionTarget> inspectionTargets_;
    std::size_t inspectionIndex_ = 0;
    bool inspectionSelected_ = false;
    CityViewMode viewMode_ = CityViewMode::Buildings;
    CitySampleKind sampleKind_ = CitySampleKind::Representative;
    CitySampleKind sampleCursor_ = CitySampleKind::Representative;
    CityLayout layout_;
    bool ready_ = false;
    std::string lastReport_;
    std::size_t observations_ = 0;
    std::vector<CityComparisonSummary> comparisonSummaries_; // Up to four distinct successful cities this session.
};
}
