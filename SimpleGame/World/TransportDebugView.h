#pragma once

#include <cstddef>
#include <future>
#include <map>
#include <memory>
#include <set>
#include <utility>

#include "TransportAudit.h"
#include "Transport.h"
#include "../Renderer.h"

namespace world
{
class TransportDebugView
{
public:
    // Returns true when visible data or the audit report changes.
    bool Update(const TransportGenerator& generator, WorldPosition focus,
        float pixelsPerMeter);
    void Render(Renderer& renderer, WorldPosition focus,
        float pixelsPerMeter, int viewportSize, GroundOffset cameraOffset = {});
    std::size_t CachedRegionCount() const { return regions_.size(); }
    bool IsLoading() const { return pending_.valid(); }
    bool IsAuditing() const { return auditDirty_ || auditPending_.valid(); }

    const TransportAuditReport& LastAudit() const { return audit_; }
    std::uint64_t AuditRevision() const { return auditRevision_; }

private:
    using RegionKey = std::pair<std::int64_t, std::int64_t>;
    struct PendingRegion
    {
        bool success = false;
        TransportNetwork network;
        TransportGenerationStats stats;
        double generationMilliseconds = 0.0;
    };
    struct KnownLink
    {
        std::shared_ptr<const TransportNetwork> network;
        std::size_t index = 0;
        GridCoordinate minimum;
        GridCoordinate maximum;
    };

    std::map<RegionKey, std::shared_ptr<const TransportNetwork>> regions_;
    std::map<std::uint64_t, KnownLink> knownLinks_;
    std::set<RegionKey> failedRegions_;
    std::future<PendingRegion> pending_;
    RegionKey pendingKey_;
    std::future<TransportAuditReport> auditPending_;
    bool auditDirty_ = false;
    TransportAuditReport audit_;
    std::uint64_t auditRevision_ = 0;
};
}
