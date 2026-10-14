#pragma once

#include <map>
#include <utility>

#include "TransportAudit.h"
#include "Transport.h"
#include "../Renderer.h"

namespace world
{
class TransportDebugView
{
public:
    void Render(Renderer& renderer, const TransportGenerator& generator,
        WorldPosition focus, float pixelsPerMeter, int viewportSize);

    const TransportAuditReport& LastAudit() const { return audit_; }
    std::uint64_t AuditRevision() const { return auditRevision_; }

private:
    std::map<std::pair<std::int64_t, std::int64_t>, TransportNetwork> regions_;
    std::map<std::uint64_t, TransportLink> knownLinks_;
    TransportAuditReport audit_;
    std::uint64_t auditRevision_ = 0;
};
}
