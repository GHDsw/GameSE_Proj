#pragma once

#include "CityLayout.h"
#include "ViewProjection.h"
#include <algorithm>

namespace wuxia
{
struct AtlasGeoPoint { double longitude, latitude; };
#include "NationalOutline.inc"

struct NationalAtlasView
{
    double centerLongitude, centerLatitude, scale;
    float centerY;
    static constexpr double longitudeScale = 0.82;

    world::ScreenPoint Project(AtlasGeoPoint location) const
    {
        return {static_cast<float>((location.longitude - centerLongitude) * longitudeScale * scale),
            static_cast<float>((location.latitude - centerLatitude) * scale) + centerY};
    }
};

inline NationalAtlasView FitNationalAtlas(float width, float height)
{
    auto low = mainlandOutline[0], high = low;
    const auto include = [&](AtlasGeoPoint point)
    {
        low.latitude = (std::min)(low.latitude, point.latitude);
        low.longitude = (std::min)(low.longitude, point.longitude);
        high.latitude = (std::max)(high.latitude, point.latitude);
        high.longitude = (std::max)(high.longitude, point.longitude);
    };
    for (const auto& point : mainlandOutline) include(point);
    for (const auto& point : hainanOutline) include(point);
    for (const auto& city : citySites) include({city.longitude, city.latitude});
    const float padding = (std::min)({28.0f, width * 0.08f, height * 0.08f});
    const float header = (std::min)(250.0f, height * 0.35f);
    const auto horizontalScale = (width - padding * 2) / ((high.longitude - low.longitude) * NationalAtlasView::longitudeScale);
    const auto verticalScale = (height - padding * 2 - header) / (high.latitude - low.latitude);
    return {(low.longitude + high.longitude) * 0.5, (low.latitude + high.latitude) * 0.5,
        (std::min)(horizontalScale, verticalScale), -header * 0.5f};
}
}
