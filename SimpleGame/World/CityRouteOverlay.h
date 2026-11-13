#pragma once

#include "CitySiteSurvey.h"
#include "EnvironmentActor.h"

namespace world
{
class CityRouteOverlay final : public Actor
{
public:
    explicit CityRouteOverlay(const EnvironmentActor& environment) : Actor({}, 0, {}), environment_(environment) {}
    void SetSurvey(const CitySiteSurvey& survey);
    void Render(Renderer& renderer, const FloatingOrigin&, const CameraView& camera) const override;

private:
    struct Line
    {
        WorldPosition from, to;
        ActorColor color;
        float width = 2;
        std::vector<double> cuts{};
    };
    struct RoadStrip
    {
        std::array<WorldPosition, 4> corners;
        std::array<float, 2> heights;
        ActorColor color;
        bool deck;
    };
    void AddLine(Line line);
    const EnvironmentActor& environment_;
    std::vector<Line> lines_;
    std::vector<RoadStrip> strips_;
};
}
