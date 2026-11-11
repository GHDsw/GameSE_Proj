#include "WatershedPreparation.h"
#include "ContinentHydrology.h"
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <random>

namespace world
{
namespace
{
constexpr std::uint64_t cacheMagic = 0x3152455441573356ULL;
constexpr std::uint64_t cacheVersion = 2;
constexpr std::size_t maxAnalysisCells = 250000;
static_assert(sizeof(WatershedCell) == 9 * sizeof(std::uint32_t), "Cache record layout changed");
using Header = std::array<std::uint64_t, 13>;
bool Canceled(const std::atomic_bool* cancel) { return cancel && cancel->load(std::memory_order_relaxed); }

Header CacheHeader(const PreparedWatershed& data)
{
    const auto& request = data.request;
    return {cacheMagic, cacheVersion, kContinentVersion, kHydrologyVersion, kWaterBalanceVersion, request.seed,
        static_cast<std::uint64_t>(request.slot.x), static_cast<std::uint64_t>(request.slot.z),
        static_cast<std::uint64_t>(request.spacing), request.maximumYears, data.years, data.converged ? 1u : 0u,
        data.cells.size()};
}
std::uint64_t Checksum(const Header& header, const std::vector<WatershedCell>& cells)
{
    std::uint64_t hash = 14695981039346656037ULL;
    const auto add = [&](const void* data, std::size_t bytes)
    {
        const auto* current = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < bytes; ++i) { hash ^= current[i]; hash *= 1099511628211ULL; }
    };
    add(header.data(), sizeof(header));
    add(cells.data(), cells.size() * sizeof(WatershedCell));
    return hash;
}
std::filesystem::path CachePath(const std::filesystem::path& dir, const WatershedRequest& request)
{
    return dir / ("watershed-" + std::to_string(cacheVersion) + "-" + std::to_string(request.seed)
        + "-" + std::to_string(request.slot.x) + "-" + std::to_string(request.slot.z)
        + "-" + std::to_string(request.spacing) + "-" + std::to_string(request.maximumYears) + ".bin");
}
bool ReadCache(const std::filesystem::path& path, PreparedWatershed& result)
{
    std::ifstream file(path, std::ios::binary);
    Header header{};
    if (!file.read(reinterpret_cast<char*>(header.data()), sizeof(header))) return false;
    const auto expected = CacheHeader(result);
    for (std::size_t i = 0; i < 10; ++i) if (header[i] != expected[i]) return false;
    if (!header[10] || header[10] > result.request.maximumYears || header[11] > 1 || header[12] != result.side * result.side)
        return false;
    std::vector<WatershedCell> cells(static_cast<std::size_t>(header[12]));
    std::uint64_t hash = 0;
    if (!file.read(reinterpret_cast<char*>(cells.data()), static_cast<std::streamsize>(cells.size() * sizeof(WatershedCell)))
        || !file.read(reinterpret_cast<char*>(&hash), sizeof(hash)) || file.peek() != std::char_traits<char>::eof()
        || hash != Checksum(header, cells)) return false;
    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        const auto& cell = cells[i];
        if (!std::isfinite(cell.ground)
            || !std::isfinite(cell.lowDepth) || !std::isfinite(cell.highDepth) || cell.lowDepth < 0 || cell.lowDepth > cell.highDepth
            || !std::isfinite(cell.lowFlow) || !std::isfinite(cell.highFlow) || cell.lowFlow < 0 || cell.lowFlow > cell.highFlow
            || !(cell.aridity >= 0 && cell.aridity <= 1) || !(cell.moisture >= 0 && cell.moisture <= 1)
            || !(cell.rainfall >= 0 && cell.rainfall <= 1)
            || (cell.receiver != kNoHydrologyCell && (cell.receiver >= cells.size() || cell.receiver == i))) return false;
    }
    result.cells = std::move(cells);
    result.years = static_cast<unsigned>(header[10]);
    result.converged = header[11] != 0;
    result.fromCache = true;
    return true;
}
void WriteCache(const std::filesystem::path& path, const PreparedWatershed& result, const std::atomic_bool* cancel)
{
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return;
    static std::atomic<std::uint64_t> next{0};
    const auto nonce = Mix64(static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count())
        ^ next.fetch_add(1) ^ std::random_device{}());
    auto temporary = path;
    temporary += "." + std::to_string(nonce) + ".tmp";
    const auto header = CacheHeader(result);
    const auto hash = Checksum(header, result.cells);
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(header.data()), sizeof(header));
    file.write(reinterpret_cast<const char*>(result.cells.data()),
        static_cast<std::streamsize>(result.cells.size() * sizeof(WatershedCell)));
    file.write(reinterpret_cast<const char*>(&hash), sizeof(hash));
    file.close();
    if (file && !Canceled(cancel)) std::filesystem::rename(temporary, path, error);
    std::filesystem::remove(temporary, error);
}
}

PreparedWatershed PrepareWatershed(const WatershedRequest& request, const std::filesystem::path& cacheDirectory,
    const std::atomic_bool* cancel)
{
    PreparedWatershed result;
    result.request = request;
    if (Canceled(cancel)) { result.status = HydrologyStatus::Canceled; return result; }
    if (request.spacing < 128 || request.spacing > 4096 || kContinentAnalysisRadius % request.spacing
        || kContinentSlotMeters % request.spacing || !request.maximumYears || request.maximumYears > 64) return result;
    result.side = static_cast<std::size_t>(2 * kContinentAnalysisRadius / request.spacing + 1);
    if (result.side * result.side > maxAnalysisCells) { result.status = HydrologyStatus::BudgetExceeded; return result; }
    const ContinentField field(request.seed);
    auto descriptor = field.Describe(request.slot);
    if (!descriptor.present)
    {
        result.status = HydrologyStatus::Ready;
        result.ocean = true;
        result.side = 0;
        return result;
    }
    descriptor.offsetX = descriptor.offsetZ = 0;
    WorldPosition center, lower, upper;
    if (!descriptor.TryCenter(center)
        || !TryMove(center, -kContinentAnalysisRadius, -kContinentAnalysisRadius, lower)
        || !TryMove(center, kContinentAnalysisRadius, kContinentAnalysisRadius, upper)) return result;
    result.origin = GridAt(lower, request.spacing);
    const auto path = cacheDirectory.empty() ? std::filesystem::path{} : CachePath(cacheDirectory, request);
    if (!path.empty() && ReadCache(path, result))
    {
        result.status = HydrologyStatus::Ready;
    }
    else
    {
        HydrologyDomain domain;
        if (!TryBuildContinentDomain(field, request.slot, request.spacing, domain, maxAnalysisCells, cancel))
        {
            if (Canceled(cancel)) result.status = HydrologyStatus::Canceled;
            return result;
        }
        const auto drainage = BuildHydrology(domain, cancel);
        domain = {};
        if (drainage.status != HydrologyStatus::Ready) { result.status = drainage.status; return result; }
        WaterBalanceInput climate;
        if (!TryBuildClimateForcing(drainage, request.seed, climate)) return result;
        const auto water = SolveSeasonalWater(drainage, climate, request.maximumYears, cancel);
        if (water.status != HydrologyStatus::Ready) { result.status = water.status; return result; }
        result.cells.reserve(drainage.cells.size());
        for (std::size_t i = 0; i < drainage.cells.size(); ++i)
        {
            const auto& terrain = drainage.cells[i];
            const auto& cell = water.cells[i];
            const auto receiver = terrain.lake == kNoHydrologyCell ? terrain.downstream
                : drainage.lakes[terrain.lake].spillInside == i ? drainage.lakes[terrain.lake].spillOutside : kNoHydrologyCell;
            result.cells.push_back({static_cast<float>(terrain.groundHeight),
                static_cast<float>(cell.lowDepth), static_cast<float>(cell.highDepth), static_cast<float>(cell.lowFlow),
                static_cast<float>(cell.highFlow), static_cast<float>(cell.aridity), static_cast<float>(cell.moisture),
                static_cast<float>(climate.cells[i].rainfall / 1.55), receiver});
        }
        result.years = water.years;
        result.converged = water.converged;
        result.status = HydrologyStatus::Ready;
        if (!path.empty() && !Canceled(cancel))
        {
            try { WriteCache(path, result, cancel); }
            catch (const std::exception&) { /* Disk cache is optional. */ }
        }
    }
    if (Canceled(cancel)) { result.status = HydrologyStatus::Canceled; result.cells.clear(); }
    return result;
}

WatershedPreparation::WatershedPreparation(std::filesystem::path cacheDirectory)
    : cacheDirectory_(std::move(cacheDirectory)) {}

WatershedPreparation::~WatershedPreparation()
{
    if (cancel_) cancel_->store(true, std::memory_order_relaxed);
}

std::shared_ptr<const PreparedWatershed> WatershedPreparation::Request(const WatershedRequest& request)
{
    if (worker_.valid())
    {
        if (!(running_ == request)) cancel_->store(true, std::memory_order_relaxed);
        if (worker_.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            auto finished = worker_.get();
            if (running_ == request && !Canceled(cancel_.get()))
                ready_ = std::make_shared<const PreparedWatershed>(std::move(finished));
        }
    }
    if (ready_ && ready_->request == request) return ready_;
    if (!worker_.valid())
    {
        running_ = request;
        cancel_ = std::make_shared<std::atomic_bool>(false);
        worker_ = std::async(std::launch::async, [request, dir = cacheDirectory_, cancel = cancel_]
        {
            try { return PrepareWatershed(request, dir, cancel.get()); }
            catch (const std::exception&)
            {
                PreparedWatershed failed;
                failed.request = request;
                return failed;
            }
        });
    }
    return {};
}
}
