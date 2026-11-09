#include "Continent.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace world
{
namespace
{
constexpr double pi = 3.14159265358979323846;
double Unit(std::uint64_t bits) { return static_cast<double>(bits >> 11) * (1.0 / 9007199254740992.0); }
double Clamp(double v) { return (std::max)(0.0, (std::min)(1.0, v)); }
double Smooth(double v) { v = Clamp(v); return v * v * (3 - 2 * v); }
double Noise(double x, double z, std::uint64_t seed)
{
    // All inputs are bounded slot-local coordinates, never global doubles.
    const auto ix = static_cast<std::int64_t>(std::floor(x)), iz = static_cast<std::int64_t>(std::floor(z));
    const auto corner = [&](std::int64_t dx, std::int64_t dz)
    { return Unit(Mix64(seed ^ Mix64(static_cast<std::uint64_t>(ix + dx))
        ^ Mix64(static_cast<std::uint64_t>(iz + dz) + 0x632BE59BD9B4E019ULL))) * 2 - 1; };
    const double a = Smooth(x - ix), b = Smooth(z - iz);
    const double low = corner(0, 0) * (1 - a) + corner(1, 0) * a;
    const double high = corner(0, 1) * (1 - a) + corner(1, 1) * a;
    return low * (1 - b) + high * b;
}
bool Scale(std::int64_t value, std::int64_t& output)
{
    if (value < (std::numeric_limits<std::int64_t>::min)() / kContinentSlotMeters
        || value > (std::numeric_limits<std::int64_t>::max)() / kContinentSlotMeters) return false;
    output = value * kContinentSlotMeters; return true;
}
double Local(std::int64_t coordinate)
{
    const auto remainder = FloorMod(coordinate, kContinentSlotMeters);
    return static_cast<double>(remainder >= kContinentSlotMeters / 2 ? remainder - kContinentSlotMeters : remainder);
}
}
bool ContinentDescriptor::TryCenter(WorldPosition& output) const
{
    WorldPosition base;
    return Scale(slot.x, base.x) && Scale(slot.z, base.z) && TryMove(base, offsetX, offsetZ, output);
}
GridCoordinate ContinentField::Owner(WorldPosition point)
{
    return { FloorDiv(point.x, kContinentSlotMeters) + (FloorMod(point.x, kContinentSlotMeters) >= kContinentSlotMeters / 2 ? 1 : 0),
        FloorDiv(point.z, kContinentSlotMeters) + (FloorMod(point.z, kContinentSlotMeters) >= kContinentSlotMeters / 2 ? 1 : 0) };
}
ContinentDescriptor ContinentField::Describe(GridCoordinate slot) const
{
    const auto key = std::make_pair(slot.x, slot.z);
    const auto found = descriptors_.find(key);
    if (found != descriptors_.end()) return found->second;
    ContinentDescriptor result; result.slot = slot;
    result.id = StableId(seed_, SeedCategory::Continent, slot, 1, kContinentVersion);
    result.present = Unit(Mix64(result.id ^ 1)) < 0.65;
    result.sizeScale = 0.7 + Unit(Mix64(result.id ^ 8)) * 0.3;
    result.radiusX = (100000 + Unit(Mix64(result.id ^ 4)) * 75000) * result.sizeScale;
    result.radiusZ = (70000 + Unit(Mix64(result.id ^ 5)) * 80000) * result.sizeScale;
    // Small groups can move farther from the slot center. The complete group
    // still fits its fixed ocean-bounded analysis domain, including warped coast/islands.
    const double support = (std::max)((std::max)(result.radiusX, result.radiusZ) * 1.2 + 10000, 205000 * result.sizeScale);
    const double jitter = kContinentAnalysisRadius - support - 12000;
    result.offsetX = static_cast<std::int64_t>((Unit(Mix64(result.id ^ 2)) * 2 - 1) * jitter);
    result.offsetZ = static_cast<std::int64_t>((Unit(Mix64(result.id ^ 3)) * 2 - 1) * jitter);
    result.rotation = Unit(Mix64(result.id ^ 6)) * 2 * pi;
    for (int i = 0; i < 3; ++i) result.phase[i] = Unit(Mix64(result.id ^ (10 + i))) * 2 * pi;
    result.islands = static_cast<int>(Mix64(result.id ^ 7) % 4);
    if (descriptors_.size() >= 128) descriptors_.clear();
    descriptors_.emplace(key, result); return result;
}
ContinentSample ContinentField::Sample(WorldPosition point) const
{
    const auto descriptor = Describe(Owner(point));
    // A constant seabed outside all candidate supports makes neighboring slots agree
    // exactly at their boundary, without clamping a square land shape.
    ContinentSample sample; sample.height = -180; sample.coastDistance = -50000;
    if (!descriptor.present) return sample;
    const double x = Local(point.x) - descriptor.offsetX, z = Local(point.z) - descriptor.offsetZ;
    const double c = std::cos(descriptor.rotation), s = std::sin(descriptor.rotation);
    const double u = c * x + s * z, v = -s * x + c * z;
    const double wx = u + Noise(u / 30000, v / 30000, descriptor.id ^ 101) * 7000;
    const double wz = v + Noise(u / 30000, v / 30000, descriptor.id ^ 102) * 7000;
    const double angle = std::atan2(wz / descriptor.radiusZ, wx / descriptor.radiusX);
    const double shape = 1 + 0.12 * std::sin(3 * angle + descriptor.phase[0])
        + 0.055 * std::sin(5 * angle + descriptor.phase[1]) + 0.025 * std::sin(7 * angle + descriptor.phase[2]);
    const double radial = std::hypot(wx / descriptor.radiusX, wz / descriptor.radiusZ);
    double distance = (shape - radial) * (std::min)(descriptor.radiusX, descriptor.radiusZ);
    for (int i = 0; i < descriptor.islands; ++i)
    {
        const auto key = Mix64(descriptor.id ^ (201 + i));
        const double theta = Unit(key) * 2 * pi, radius = (155000 + Unit(Mix64(key)) * 25000) * descriptor.sizeScale;
        const double size = (6000 + Unit(Mix64(key ^ 1)) * 14000) * descriptor.sizeScale;
        const double ix = u - std::cos(theta) * radius, iz = v - std::sin(theta) * radius;
        const double irregular = 1 + 0.1 * std::sin(3 * std::atan2(iz, ix) + descriptor.phase[i]);
        distance = (std::max)(distance, size * irregular - std::hypot(ix, iz));
    }
    sample.coastDistance = (std::max)(-50000.0, distance);
    if (distance <= 0)
    {
        sample.height = -180 * Smooth(-distance / 18000); return sample;
    }
    sample.land = true; sample.continentId = descriptor.id;
    sample.inland = Smooth(distance / 16000);
    const double broad = 0.5 + 0.5 * Noise(u / 45000, v / 45000, descriptor.id ^ 301);
    // A warped mountain belt crosses a continent; height does not simply follow radius.
    const double belt = v / 34000 + 1.1 * Noise(u / 55000, v / 55000, descriptor.id ^ 302);
    const double ridge = std::exp(-belt * belt) * Smooth(0.55 + 0.5 * Noise(u / 18000, v / 18000, descriptor.id ^ 303));
    sample.mountain = ridge * sample.inland;
    sample.height = sample.inland * (35 + 190 * broad + 750 * ridge);
    return sample;
}
}
