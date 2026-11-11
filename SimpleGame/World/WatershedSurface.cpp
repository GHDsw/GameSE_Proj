#include "WatershedSurface.h"
#include "TerrainPresentation.h"
#include <algorithm>
#include <cmath>

namespace world
{
namespace
{
constexpr float riverFlow = 0.15f; // m³/s for a mapped high-water reach.
constexpr float lowWaterFlow = 0.015f;
constexpr unsigned waterStep = 4; // metres
float Clamp(float value) { return std::clamp(value, 0.0f, 1.0f); }
float Smooth(float value) { value = Clamp(value); return value * value * (3 - 2 * value); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
bool Canceled(const std::atomic_bool* cancel) { return cancel && cancel->load(std::memory_order_relaxed); }
bool Same(GridCoordinate a, GridCoordinate b) { return a.x == b.x && a.z == b.z; }
float Radius(float flow) { return (std::min)(26.0f, 3.0f + 2.2f * std::sqrt(flow)); }
float Detail(WorldPosition point, std::uint64_t seed, std::int64_t spacing)
{
    const auto cell = GridAt(point, spacing);
    const float x = Smooth(static_cast<float>(FloorMod(point.x, spacing)) / spacing);
    const float z = Smooth(static_cast<float>(FloorMod(point.z, spacing)) / spacing);
    const auto corner = [&](int dx, int dz)
    {
        const auto bits = StableId(seed, SeedCategory::Terrain, {cell.x + dx, cell.z + dz}, 14);
        return static_cast<float>(bits >> 48) / 32767.5f - 1;
    };
    return Lerp(Lerp(corner(0, 0), corner(1, 0), x), Lerp(corner(0, 1), corner(1, 1), x), z);
}
struct ClipVertex { WatershedWaterVertex position; float margin; };
void AppendWetTriangle(const std::array<ClipVertex, 3>& input, std::vector<WatershedWaterVertex>& triangles)
{
    std::array<WatershedWaterVertex, 4> polygon{};
    std::size_t size = 0;
    for (std::size_t i = 0; i < input.size(); ++i)
    {
        const auto& a = input[i];
        const auto& b = input[(i + 1) % input.size()];
        if (a.margin > 0) polygon[size++] = a.position;
        if ((a.margin > 0) != (b.margin > 0))
        {
            const float t = a.margin / (a.margin - b.margin);
            polygon[size++] = {Lerp(a.position.x, b.position.x, t), Lerp(a.position.z, b.position.z, t),
                Lerp(a.position.height, b.position.height, t)};
        }
    }
    for (std::size_t i = 1; i + 1 < size; ++i)
    {
        const auto& a = polygon[0];
        const auto& b = polygon[i];
        const auto& c = polygon[i + 1];
        if (std::abs((b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x)) > 1e-6f)
            triangles.insert(triangles.end(), {a, b, c});
    }
}
}

WatershedSurface::WatershedSurface(std::shared_ptr<const PreparedWatershed> data)
    : data_(std::move(data)), field_(data_->request.seed) {}

std::unique_ptr<WatershedSurface> WatershedSurface::Build(std::shared_ptr<const PreparedWatershed> data,
    const std::atomic_bool* cancel)
{
    if (!data || data->status != HydrologyStatus::Ready || Canceled(cancel)) return {};
    auto result = std::unique_ptr<WatershedSurface>(new WatershedSurface(std::move(data)));
    if (!result->data_->ocean && !result->BuildReaches(cancel)) return {};
    return result;
}

bool WatershedSurface::BuildReaches(const std::atomic_bool* cancel)
{
    const auto& cells = data_->cells;
    const auto side = data_->side;
    const auto spacing = data_->request.spacing;
    if (side < 2 || side > 501 || cells.size() != side * side || spacing < 1024 || spacing > 4096) return false;
    const auto toMeters = [spacing](std::int64_t index, std::int64_t& value)
    {
        if (index < (std::numeric_limits<std::int64_t>::min)() / spacing
            || index > (std::numeric_limits<std::int64_t>::max)() / spacing) return false;
        value = index * spacing;
        return true;
    };
    if (!toMeters(data_->origin.x, analysisOrigin_.x) || !toMeters(data_->origin.z, analysisOrigin_.z)) return false;
    std::vector<std::array<float, 2>> levels(cells.size());
    std::vector<HydrologyIndex> next(cells.size(), kNoHydrologyCell);
    std::vector<unsigned char> marks(cells.size());
    for (HydrologyIndex i = 0; i < cells.size(); ++i)
    {
        const auto& c = cells[i];
        for (unsigned season = 0; season < 2; ++season)
        {
            const auto depth = season ? c.highDepth : c.lowDepth;
            levels[i][season] = c.ground <= 0 ? 0 : depth > 0 ? c.ground + depth : (std::max)(0.0f, c.ground - 0.75f);
        }
        if (c.ground > 0 && c.highFlow >= riverFlow && c.receiver != kNoHydrologyCell)
        {
            if (c.receiver >= cells.size()) return false;
            const auto dx = static_cast<int>(i % side) - static_cast<int>(c.receiver % side);
            const auto dz = static_cast<int>(i / side) - static_cast<int>(c.receiver / side);
            if (std::abs(dx) > 1 || std::abs(dz) > 1 || (!dx && !dz)) return false;
            next[i] = c.receiver;
        }
    }
    std::vector<HydrologyIndex> path;
    for (HydrologyIndex start = 0; start < cells.size(); ++start)
    {
        if ((start & 1023) == 0 && Canceled(cancel)) return false;
        auto current = start;
        while (current != kNoHydrologyCell && marks[current] == 0)
        {
            marks[current] = 1;
            path.push_back(current);
            current = next[current];
        }
        if (current != kNoHydrologyCell && marks[current] == 1) return false;
        while (!path.empty())
        {
            const auto i = path.back();
            path.pop_back();
            if (next[i] != kNoHydrologyCell)
                for (unsigned season = 0; season < 2; ++season)
                    levels[i][season] = (std::max)(levels[i][season], levels[next[i]][season]);
            marks[i] = 2;
        }
    }
    reachAtCell_.assign(cells.size(), kNoHydrologyCell);
    for (HydrologyIndex i = 0; i < cells.size(); ++i)
    {
        if ((i & 1023) == 0 && Canceled(cancel)) return false;
        const auto j = next[i];
        if (j == kNoHydrologyCell) continue;
        RiverReach reach;
        reach.source = i; reach.receiver = j;
        reach.x0 = static_cast<float>((i % side) * spacing);
        reach.z0 = static_cast<float>((i / side) * spacing);
        reach.x1 = static_cast<float>((j % side) * spacing);
        reach.z1 = static_cast<float>((j / side) * spacing);
        reach.startLevel = levels[i];
        reach.endLevel = levels[j];
        if (cells[j].ground <= 0)
        {
            float land = 0, sea = 1;
            for (int step = 0; step < 16; ++step)
            {
                const float t = (land + sea) * 0.5f;
                WorldPosition point;
                if (!TryMove(analysisOrigin_, static_cast<std::int64_t>(std::round(Lerp(reach.x0, reach.x1, t))),
                    static_cast<std::int64_t>(std::round(Lerp(reach.z0, reach.z1, t))), point)) return false;
                if (field_.Sample(point).land) land = t; else sea = t;
            }
            const float mouth = (land + sea) * 0.5f;
            reach.x1 = Lerp(reach.x0, reach.x1, mouth);
            reach.z1 = Lerp(reach.z0, reach.z1, mouth);
        }
        else
        {
            const float dx = reach.x1 - reach.x0, dz = reach.z1 - reach.z0;
            const float length = std::hypot(dx, dz);
            const float offset = (std::min)(70.0f, length * 0.07f)
                / (1 + 12 * (reach.startLevel[1] - reach.endLevel[1]) / length);
            const float ox = -dz * offset / length, oz = dx * offset / length;
            const auto middleHeight = [&](float sign)
            {
                WorldPosition point;
                if (!TryMove(analysisOrigin_, static_cast<std::int64_t>((reach.x0 + reach.x1) * 0.5f + sign * ox),
                    static_cast<std::int64_t>((reach.z0 + reach.z1) * 0.5f + sign * oz), point)) return 1e9;
                const auto sample = field_.Sample(point);
                return sample.land ? sample.height : 1e9;
            };
            const float direction = middleHeight(1) <= middleHeight(-1) ? 1.0f : -1.0f;
            reach.bendX = ox * direction;
            reach.bendZ = oz * direction;
        }
        for (unsigned season = 0; season < 2; ++season)
        {
            const auto flow = season ? cells[i].highFlow : cells[i].lowFlow;
            const auto downstream = season ? cells[j].highFlow : cells[j].lowFlow;
            const auto downstreamDepth = season ? cells[j].highDepth : cells[j].lowDepth;
            const float threshold = season ? riverFlow : lowWaterFlow;
            if (flow < threshold) continue;
            reach.startRadius[season] = Radius(flow);
            if (cells[j].ground <= 0 || downstreamDepth > 0)
                reach.endRadius[season] = reach.startRadius[season];
            else if (next[j] != kNoHydrologyCell && downstream >= threshold)
                reach.endRadius[season] = Radius(downstream);
        }
        reachAtCell_[i] = static_cast<HydrologyIndex>(reaches_.size());
        reaches_.push_back(reach);
    }
    return !Canceled(cancel);
}

bool WatershedSurface::TrySample(WorldPosition point, WaterSeason season, WatershedSurfaceSample& output) const
{
    const auto continent = field_.Sample(point);
    WatershedSurfaceSample result;
    result.ground = static_cast<float>(continent.height);
    result.wetMargin = -result.ground;
    if (!continent.land)
    {
        output = result;
        return true;
    }
    if (data_->ocean || !Same(ContinentField::Owner(point), data_->request.slot)) return false;
    const auto spacing = data_->request.spacing;
    const auto global = GridAt(point, spacing);
    const auto x = global.x - data_->origin.x, z = global.z - data_->origin.z;
    const auto side = static_cast<std::int64_t>(data_->side);
    if (x < 0 || z < 0 || x + 1 >= side || z + 1 >= side) return false;
    const float fx = static_cast<float>(FloorMod(point.x, spacing)) / spacing;
    const float fz = static_cast<float>(FloorMod(point.z, spacing)) / spacing;
    const float px = static_cast<float>(x * spacing + FloorMod(point.x, spacing));
    const float pz = static_cast<float>(z * spacing + FloorMod(point.z, spacing));
    const std::size_t s = season == WaterSeason::High ? 1 : 0;
    const std::array<float, 4> weights{(1 - fx) * (1 - fz), fx * (1 - fz), (1 - fx) * fz, fx * fz};
    std::array<float, 4> lakeLevel{}, lakeWeight{};
    float lakeInfluence = 0;
    for (int i = 0; i < 4; ++i)
    {
        const auto& c = data_->cells[(z + i / 2) * side + x + i % 2];
        result.aridity += c.aridity * weights[i];
        result.moisture += c.moisture * weights[i];
        if (c.highDepth > 0) lakeInfluence += weights[i];
        const float depth = s ? c.highDepth : c.lowDepth;
        if (depth > 0) { lakeLevel[i] = c.ground + depth; lakeWeight[i] = weights[i]; }
    }
    const float relief = (std::min)(8.0f, result.ground * 0.25f) * (1 - Smooth(lakeInfluence * 2));
    result.ground += relief * (0.75f * Detail(point, data_->request.seed, 384) + 0.25f * Detail(point, data_->request.seed, 96));
    const float originalGround = result.ground;
    const auto offer = [&](float level, float extent)
    {
        const float margin = (std::min)(extent, level - result.ground);
        if ((margin > 0 && (result.wetMargin <= 0 || level > result.waterHeight))
            || (result.wetMargin <= 0 && margin > result.wetMargin))
        {
            result.wetMargin = margin;
            result.waterHeight = level;
        }
    };
    const auto nx = x + (fx >= 0.5f), nz = z + (fz >= 0.5f);
    std::array<std::pair<float, float>, 9> riverWater{};
    std::size_t candidateCount = 0;
    for (auto az = (std::max)(std::int64_t{0}, nz - 1); az < side && az <= nz + 1; ++az)
        for (auto ax = (std::max)(std::int64_t{0}, nx - 1); ax < side && ax <= nx + 1; ++ax)
        {
            const auto index = reachAtCell_[az * side + ax];
            if (index == kNoHydrologyCell) continue;
            const auto& r = reaches_[index];
            const float dx = r.x1 - r.x0, dz = r.z1 - r.z0;
            const float length2 = dx * dx + dz * dz;
            if (length2 <= 0) continue;
            const float tx = px - r.x0, tz = pz - r.z0;
            const float straight = Clamp((tx * dx + tz * dz) / length2);
            if (std::hypot(tx - straight * dx, tz - straight * dz) > 190) continue;
            float distance = 1e9f, t = 0, sideOfReach = 0;
            float fromX = 0, fromZ = 0;
            for (int piece = 1; piece <= 4; ++piece)
            {
                const float end = piece * 0.25f;
                const float bend = 4 * end * (1 - end);
                const float toX = dx * end + r.bendX * bend, toZ = dz * end + r.bendZ * bend;
                const float vx = toX - fromX, vz = toZ - fromZ;
                const float sx = tx - fromX, sz = tz - fromZ;
                const float fraction = Clamp((sx * vx + sz * vz) / (vx * vx + vz * vz));
                const float candidate = std::hypot(sx - fraction * vx, sz - fraction * vz);
                if (candidate < distance)
                {
                    distance = candidate;
                    t = (piece - 1 + fraction) * 0.25f;
                    sideOfReach = vx * sz - vz * sx;
                }
                fromX = toX; fromZ = toZ;
            }
            const float channel = (std::max)(3.0f, Lerp(r.startRadius[1], r.endRadius[1], t));
            const float bank = 16 + channel * (sideOfReach < 0 ? 2.0f : 3.0f);
            if (distance >= channel + bank) continue;
            const float bedLevel = Lerp(r.startLevel[0], r.endLevel[0], t);
            const float depth = 0.7f + channel * 0.08f;
            const float crossSection = Clamp(distance / channel);
            const float outer = (std::max)(0.0f, distance - channel);
            const float cut = bedLevel - depth * (1 - 0.65f * crossSection * crossSection) + outer * 0.08f;
            result.ground = (std::min)(result.ground, Lerp(originalGround, (std::min)(originalGround, cut), 1 - Smooth(outer / bank)));
            result.channel = result.channel || distance <= channel;
            result.riverInfluence = (std::max)(result.riverInfluence, 1 - Smooth(distance / (channel + bank)));
            if (r.startRadius[s] > 0)
                riverWater[candidateCount++] = {Lerp(r.startLevel[s], r.endLevel[s], t), Lerp(r.startRadius[s], r.endRadius[s], t) - distance};
        }
    result.wetMargin = -(std::max)(0.001f, originalGround);
    for (std::size_t i = 0; i < candidateCount; ++i) offer(riverWater[i].first, riverWater[i].second);
    for (std::size_t i = 0; i < lakeWeight.size(); ++i)
    {
        if (lakeWeight[i] <= 0) continue;
        float support = 0;
        for (std::size_t j = 0; j < lakeWeight.size(); ++j)
            if (std::abs(lakeLevel[i] - lakeLevel[j]) < 0.02f) support += lakeWeight[j];
        offer(lakeLevel[i], (support - 0.4f) * static_cast<float>(spacing) * 0.5f);
    }
    result.moisture = Clamp(result.moisture + 0.28f * result.riverInfluence + (result.wetMargin > 0 ? 0.45f : 0));
    output = result;
    return true;
}

bool WatershedSurface::TryBuildPatch(WorldPosition origin, unsigned width, unsigned height, WaterSeason season,
    WatershedPatch& output, const std::atomic_bool* cancel) const
{
    if (!width || !height || width > 32 || height > 32 || FloorMod(origin.x, kTerraceCellMeters)
        || FloorMod(origin.z, kTerraceCellMeters) || Canceled(cancel)) return false;
    constexpr unsigned subdivisions = kTerraceCellMeters / waterStep;
    const unsigned sx = width * subdivisions + 1, sz = height * subdivisions + 1;
    std::vector<WatershedSurfaceSample> samples(static_cast<std::size_t>(sx) * sz);
    for (unsigned z = 0; z < sz; ++z)
    {
        if (Canceled(cancel)) return false;
        for (unsigned x = 0; x < sx; ++x)
        {
            WorldPosition point;
            if (!TryMove(origin, x * waterStep, z * waterStep, point)
                || !TrySample(point, season, samples[z * sx + x])) return false;
        }
    }
    WatershedPatch patch;
    patch.origin = origin;
    patch.width = width; patch.height = height;
    patch.terraceHeights.reserve(static_cast<std::size_t>(width) * height);
    for (unsigned z = 0; z < height; ++z)
        for (unsigned x = 0; x < width; ++x)
        {
            const auto bx = x * subdivisions, bz = z * subdivisions;
            float bed = samples[(bz + subdivisions / 2) * sx + bx + subdivisions / 2].ground;
            for (unsigned dz = 0; dz <= subdivisions; ++dz)
                for (unsigned dx = 0; dx <= subdivisions; ++dx)
                {
                    const auto& sample = samples[(bz + dz) * sx + bx + dx];
                    bed = (std::min)(bed, sample.ground);
                }
            patch.terraceHeights.push_back(TerraceHeight(bed));
        }
    const auto vertex = [&](unsigned x, unsigned z)
    {
        const auto& sample = samples[z * sx + x];
        return ClipVertex{{static_cast<float>(x * waterStep), static_cast<float>(z * waterStep), sample.waterHeight}, sample.wetMargin};
    };
    for (unsigned z = 0; z + 1 < sz; ++z)
    {
        if (Canceled(cancel)) return false;
        for (unsigned x = 0; x + 1 < sx; ++x)
        {
            const auto a = vertex(x, z), b = vertex(x + 1, z), c = vertex(x + 1, z + 1), d = vertex(x, z + 1);
            AppendWetTriangle({a, b, c}, patch.waterTriangles);
            AppendWetTriangle({a, c, d}, patch.waterTriangles);
        }
    }
    output = std::move(patch);
    return true;
}
}
