/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)
Licensed under the What The Hell License.
*/
#include "stdafx.h"
#include <Windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <memory>
#include <sstream>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Scene/SceneGraph.h"
#include "World/CoordinateGridActor.h"
#include "World/PlayerMovement.h"
#include "World/EnvironmentActor.h"
#include "World/EnvironmentInspection.h"
#include "World/CitySiteSurvey.h"
#include "World/CityRouteOverlay.h"
#include "World/WuyiLandscape.h"
#include "World/ModulePrototype.h"
#include "World/TerrainPresentation.h"
#include <cstring>
#include <fstream>
#include <iomanip>
#include <variant>

namespace
{
constexpr int kWindowSize = 800;
constexpr float kMinimumPixelsPerMeter = 0.0078125f, kMaximumPixelsPerMeter = 16.0f;
using Clock = std::chrono::steady_clock;
std::unique_ptr<Renderer> gRenderer;
std::unique_ptr<DebugPanel> gDebugPanel;
std::unique_ptr<GameHud> gGameHud;
DebugPanelData gDebugData;
bool gShowDebugPanel = true, gDebugRefresh = true;
double gDebugFps = 0;
Clock::time_point gLastDebugSample;
SceneGraph gScene;
Actor* gPlayer = nullptr;
world::EnvironmentActor* gEnvironment = nullptr;
world::WuyiLandscape* gWuyiLandscape = nullptr;
wuxia::ModulePrototype* gModulePrototype = nullptr;
bool gProceduralWorld = false;
std::size_t gWuyiCheckpoint = 0;
constexpr std::array wuyiCheckpoints{world::WuyiMap::village, world::WuyiMap::pass, world::WuyiMap::gate};
constexpr std::array wuyiObjectives{L"나루터에서 서찰 받기", L"산길 표지 확인", L"산문에 서찰 전하기", L"서찰 전달 완료"};
Actor* gGrid = nullptr;
bool gShowGrid = false;
bool gTerraced = true, gMonochrome = false;
int gEnvironmentMode = 0;
world::FloatingOrigin gOrigin;
world::CameraView gCamera;
world::MovementState gMovement;
Clock::time_point gLastUpdate = Clock::now(), gLastDiagnostics = Clock::now();
std::uint64_t gFrames = 0;
HWND gWindow = nullptr;
bool gVerifyRenderCache = false, gVerifyTravel = false, gVerificationFailed = false;
std::string gVerificationImage;
std::filesystem::path gTravelCaptures;
world::WorldPosition gVerificationStart;
struct TravelLeg
{
    const char* label;
    world::MovementInput input;
    float zoom;
    double seconds;
};
constexpr TravelLeg travelLegs[] = {
    {"walk", {true, false, false, false, false}, 1, 5},
    {"diagonal run", {true, false, false, true, true}, 1, 6},
    {"zoomed-out run", {false, false, true, false, true}, 0.25f, 5},
    {"wide-view walk", {false, true, false, false, false}, 0.0625f, 5},
    {"wide-view run", {false, true, false, false, true}, 0.0625f, 5}
};
struct TravelRun
{
    int leg = -1;
    Clock::time_point started = Clock::now(), legStarted, lastFrame;
    world::WorldPosition previous, legOrigin;
    std::uint64_t initialBuilds = 0, initialWatersheds = 0;
    std::size_t frames = 0, missing = 0, blank = 0, slow = 0;
    double distance = 0, longestFrame = 0;
    std::size_t totalMissing = 0, totalBlank = 0;
};
TravelRun gTravel;

bool SaveFramebuffer(const std::filesystem::path& path, const std::vector<unsigned char>& pixels)
{
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER info{};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(pixels.size());
    info.biSize = sizeof(info);
    info.biWidth = gCamera.width;
    info.biHeight = gCamera.height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;
    std::ofstream image(path, std::ios::binary);
    image.write(reinterpret_cast<const char*>(&file), sizeof(file));
    image.write(reinterpret_cast<const char*>(&info), sizeof(info));
    image.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    return static_cast<bool>(image);
}

bool CaptureTravelFrame(const char* fileName)
{
    if (gTravelCaptures.empty()) return true;
    std::vector<unsigned char> pixels(static_cast<std::size_t>(gCamera.width) * gCamera.height * 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, gCamera.width, gCamera.height, GL_BGRA, GL_UNSIGNED_BYTE, pixels.data());
    return SaveFramebuffer(gTravelCaptures / fileName, pixels);
}

void VerifyTravelFrame()
{
    if (!gVerifyTravel) return;
    auto& run = gTravel;
    const auto now = Clock::now();
    const auto position = gCamera.position;
    const auto fail = [](const char* reason)
    {
        std::cerr << "Travel verification failed: " << reason << '\n';
        gVerificationFailed = true;
        glutLeaveMainLoop();
    };
    if (std::chrono::duration<double>(now - run.started).count() > 120)
    { fail("timeout"); return; }
    if (gEnvironment->PreparationFailed())
    { fail("terrain preparation failed during travel"); return; }
    const auto startLeg = [&](int index)
    {
        run.leg = index;
        run.legStarted = run.lastFrame = now;
        run.previous = run.legOrigin = position;
        run.initialBuilds = gEnvironment->BuildCount();
        run.initialWatersheds = gEnvironment->WatershedRequests();
        run.frames = run.missing = run.blank = run.slow = 0;
        run.distance = run.longestFrame = 0;
        gCamera.pixelsPerMeter = travelLegs[index].zoom;
    };
    if (run.leg < 0)
    {
        if (!gEnvironment->Preparing() && gEnvironment->PatchCount() > 0
            && gEnvironment->PreparedCells() == gEnvironment->RequestedCells())
            startLeg(0);
        return;
    }
    const auto& leg = travelLegs[run.leg];
    const double frameMs = std::chrono::duration<double, std::milli>(now - run.lastFrame).count();
    run.lastFrame = now;
    run.longestFrame = (std::max)(run.longestFrame, frameMs);
    if (frameMs > 50) ++run.slow;
    run.distance += std::hypot(static_cast<double>(position.x - run.previous.x),
        static_cast<double>(position.z - run.previous.z));
    run.previous = position;
    ++run.frames;
    world::EnvironmentSample sample;
    if (!gEnvironment->TrySample(position, sample) && ++run.missing == 1)
        std::cout << "First missing ground during " << leg.label << " at " << position.x << ',' << position.z << '\n';

    // Read a small strip above the player marker on every rendered frame.
    // The clear color indicates the destination has no terrain in this part of the view.
    std::array<unsigned char, 64 * 4> pixels{};
    if (gCamera.width >= 64 && gCamera.height >= 100)
    {
        glReadBuffer(GL_BACK);
        glReadPixels(gCamera.width / 2 - 32, gCamera.height / 2 + 48, 64, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        bool terrain = false;
        for (std::size_t i = 0; i < pixels.size(); i += 4)
            terrain |= pixels[i] > 8 || pixels[i + 1] > 9 || pixels[i + 2] > 14;
        if (!terrain && ++run.blank == 1)
        {
            std::cout << "First blank strip during " << leg.label << " at " << position.x << ',' << position.z << '\n';
            if (!run.totalBlank && !CaptureTravelFrame("travel-first-gap.bmp"))
            { fail("framebuffer capture could not be saved"); return; }
        }
    }
    const double elapsed = std::chrono::duration<double>(now - run.legStarted).count();
    if (elapsed < leg.seconds) return;
    std::cout << "Travel " << leg.label << " | zoom " << leg.zoom << " | " << run.legOrigin.x << ',' << run.legOrigin.z
        << " -> " << position.x << ',' << position.z << " | distance " << run.distance << " m"
        << " | frames " << run.frames << " | FPS " << run.frames / elapsed << " | max frame " << run.longestFrame << " ms"
        << " | frames >50 ms " << run.slow << " | missing ground " << run.missing << " | blank strip " << run.blank
        << " | builds " << gEnvironment->BuildCount() - run.initialBuilds
        << " | watershed requests " << gEnvironment->WatershedRequests() - run.initialWatersheds << '\n';
    if (run.distance < 256) { fail("movement did not advance through the terrain"); return; }
    if (run.leg == 1 && !CaptureTravelFrame("travel-running.bmp"))
    { fail("framebuffer capture could not be saved"); return; }
    run.totalMissing += run.missing;
    run.totalBlank += run.blank;
    if (run.leg + 1 < static_cast<int>(std::size(travelLegs))) { startLeg(run.leg + 1); return; }
    if (run.totalMissing || run.totalBlank) { fail("terrain was missing while moving"); return; }
    std::cout << "Continuous travel OpenGL verification passed.\n";
    glutLeaveMainLoop();
}

void VerifyRenderCacheFrame()
{
    if (!gVerifyRenderCache) return;
    static int stage = 0, frame = 0, warm = 0;
    static std::uint64_t builds = 0, hits = 0, startHash = 0;
    static std::uint64_t watershedRequests = 0;
    static world::WorldPosition coastDestination;
    static std::size_t bluePixels = 0;
    static bool handoffChecked = false;
    static const auto started = Clock::now();
    const auto fail = [](const char* message)
    { std::cerr << "Render cache verification failed: " << message << '\n'; gVerificationFailed = true; glutLeaveMainLoop(); };
    if (std::chrono::duration<double>(Clock::now() - started).count() > 90) { fail("timeout"); return; }
    const auto settled = [] { return !gEnvironment->Preparing() && gEnvironment->PreparedCells() == gEnvironment->RequestedCells(); };
    const auto moveTo = [](world::WorldPosition point)
    {
        gCamera.position = point; gCamera.offset = {}; gCamera.travelVelocity = {}; gMovement = {};
        gPlayer->SetPosition(gCamera.position); gPlayer->SetOffset({}); gOrigin.Rebase(gCamera.position);
    };
    const auto move = [&](std::int64_t x) { moveTo({gVerificationStart.x + x, gVerificationStart.z}); };
    const auto hashFrame = [](bool capture = false)
    {
        std::vector<unsigned char> pixels(static_cast<std::size_t>(gCamera.width) * gCamera.height * 4);
        glReadBuffer(GL_BACK); glReadPixels(0, 0, gCamera.width, gCamera.height, GL_BGRA, GL_UNSIGNED_BYTE, pixels.data());
        if (capture)
        {
            bluePixels = 0;
            for (std::size_t i = 0; i < pixels.size(); i += 4)
                if (pixels[i] > pixels[i + 1] + 12 && pixels[i + 1] > pixels[i + 2] + 15) ++bluePixels;
        }
        if (capture && !gVerificationImage.empty() && !SaveFramebuffer(gVerificationImage, pixels))
            gVerificationFailed = true;
        std::uint64_t hash = 1469598103934665603ULL;
        for (const auto byte : pixels) { hash ^= byte; hash *= 1099511628211ULL; }
        return hash;
    };
    if (stage == 0)
    {
        if (!settled() || gRenderer->FrameTerrainUploadBytes() != 0) { warm = 0; return; }
        if (++warm < 5) return;
        builds = gEnvironment->BuildCount(); stage = 1; frame = 0; move(0); return;
    }
    if (stage == 1) // Warm exactly the path that will be measured.
    {
        if (++frame <= 16) { move(frame); return; }
        stage = 2; frame = 0; move(0); return;
    }
    if (stage == 2)
    {
        if (gEnvironment->BuildCount() != builds) { fail("movement rebuilt a covered terrain window"); return; }
        if (gRenderer->FrameTerrainUploadBytes() != 0) { fail("cached movement uploaded terrain vertices again"); return; }
        if (frame == 0)
        {
            startHash = hashFrame(true);
            if (gVerificationFailed) { fail("framebuffer capture could not be saved"); return; }
            if (!gEnvironment->WaterTriangles() || bluePixels < 4)
            { fail("generated water was not visible in the framebuffer"); return; }
            std::cout << "Watershed water: " << gEnvironment->WaterTriangles()
                << " visible-chunk triangles, " << bluePixels << " blue framebuffer pixels.\n";
        }
        if (frame == 16)
        {
            if (hashFrame() == startHash) { fail("camera movement did not change the rendered image"); return; }
            std::cout << "Cached movement: 17 frames, terrain upload 0 bytes, no terrain rebuild, framebuffer changed.\n";
            stage = 3; move(257); return;
        }
        move(++frame); return;
    }
    if (stage == 3)
    {
        if (gEnvironment->BuildCount() != builds) { fail("256m boundary rebuilt a window with sufficient margin"); return; }
        std::cout << "Covered 256m boundary: reused existing terrain window.\n";
        hits = gEnvironment->SampleCacheHits(); stage = 4; move(1024); return;
    }
    if (stage == 4)
    {
        if (!handoffChecked && gEnvironment->BuildCount() > builds
            && gEnvironment->PatchCount() > 0 && gEnvironment->PatchCount() < gEnvironment->RequestedCells())
        {
            for (int y = 1; y <= 3; ++y) for (int x = 1; x <= 3; ++x)
            {
                unsigned char pixel[4]{};
                glReadBuffer(GL_BACK);
                glReadPixels(gCamera.width * x / 4, gCamera.height * y / 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
                if (pixel[0] <= 8 && pixel[1] <= 9 && pixel[2] <= 14)
                { fail("new window dropped previously covered terrain during its first batches"); return; }
            }
            handoffChecked = true;
        }
        if (!settled() || gEnvironment->BuildCount() == builds) return;
        if (gEnvironment->SampleCacheHits() <= hits + 100) { fail("overlapping terrain samples were not reused"); return; }
        std::cout << "New window: reused " << gEnvironment->SampleCacheHits() - hits << " source samples.\n";
        if (handoffChecked) std::cout << "Window handoff: previous terrain retained during partial generation.\n";
        builds = gEnvironment->BuildCount();
        gEnvironment->SetMonochrome(true); stage = 5; return;
    }
    if (stage == 5)
    {
        if (gRenderer->FrameTerrainUploadBytes() == 0 || gEnvironment->BuildCount() != builds)
        { fail("display change did not invalidate geometry independently of terrain data"); return; }
        std::cout << "Display change: refreshed GPU geometry without rebuilding terrain data.\n";
        gEnvironment->SetTerraced(false); stage = 6; return;
    }
    if (stage == 6)
    {
        if (gEnvironment->WallCount() || !gRenderer->FrameTerrainUploadBytes() || gEnvironment->BuildCount() != builds)
        { fail("continuous surface did not reuse the prepared watershed"); return; }
        std::cout << "Continuous surface: reused watershed chunks and refreshed GPU geometry.\n";
        const world::ContinentField field(gEnvironment->Seed());
        const auto startSlot = world::ContinentField::Owner(gVerificationStart);
        for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x)
        {
            const auto slot = field.Describe({startSlot.x + x, startSlot.z + z});
            world::WorldPosition sea;
            if (slot.present || !slot.TryCenter(sea)) continue;
            gEnvironment->SetTerraced(true);
            gEnvironment->SetMonochrome(false);
            stage = 7;
            moveTo(sea);
            return;
        }
        fail("no ocean verification slot found");
        return;
    }
    if (stage == 7)
    {
        if (!settled() || !gEnvironment->WaterTriangles()) return;
        world::EnvironmentSample sample;
        if (!gEnvironment->TrySample(gCamera.position, sample) || sample.waterCoverage != 1 || sample.waterHeight != 0)
        { fail("ocean slot did not publish sea-level water"); return; }
        std::cout << "Ocean slot: prepared and rendered sea-level water.\n";
        hits = gEnvironment->SampleCacheHits();
        stage = 8;
        move(0);
        return;
    }
    if (stage == 8)
    {
        if (!settled() || !gEnvironment->WaterTriangles()) return;
        world::EnvironmentSample sample;
        if (!gEnvironment->TrySample(gCamera.position, sample) || sample.waterCoverage > 0.1f
            || gEnvironment->SampleCacheHits() <= hits + 100)
        { fail("return from ocean did not reuse the continental bank"); return; }
        std::cout << "Return to continent: reused " << gEnvironment->SampleCacheHits() - hits << " cached ground cells.\n";
        builds = gEnvironment->BuildCount();
        gCamera.pixelsPerMeter = 0.03125f;
        stage = 9;
        return;
    }
    if (stage == 9)
    {
        if (!gEnvironment->PreparationLimited() || gEnvironment->BuildCount() != builds + 1)
        { fail("zoomed-out terrain did not start its bounded window"); return; }
        builds = gEnvironment->BuildCount();
        move(768);
        stage = 10;
        return;
    }
    if (stage == 10)
    {
        if (gEnvironment->BuildCount() != builds)
        { fail("zoomed-out movement restarted a covered terrain window"); return; }
        std::cout << "Zoomed-out movement: crossed three tiles without restarting the bounded window.\n";
        const world::ContinentField field(gEnvironment->Seed());
        const auto start = world::ContinentField::Owner(gVerificationStart);
        for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x)
        {
            if (!x && !z) continue;
            auto slot = field.Describe({start.x + x, start.z + z});
            if (!slot.present) continue;
            slot.offsetX = slot.offsetZ = 0;
            world::WorldPosition center;
            if (!slot.TryCenter(center)) continue;
            const auto edge = center.x - world::kContinentSlotMeters / 2;
            coastDestination = {edge + 4096, center.z};
            watershedRequests = gEnvironment->WatershedRequests();
            gCamera.pixelsPerMeter = 1.0f;
            stage = 11;
            moveTo({edge - 4096, center.z});
            return;
        }
        fail("no distant continental slot for boundary verification");
        return;
    }
    if (stage == 11)
    {
        if (gEnvironment->BuildCount() == builds) return;
        moveTo(coastDestination);
        stage = 12;
        return;
    }
    if (stage == 12)
    {
        if (!settled() || !gEnvironment->WaterTriangles()) return;
        world::EnvironmentSample sample;
        if (!gEnvironment->TrySample(coastDestination, sample) || sample.waterCoverage != 1 || sample.waterHeight != 0
            || gEnvironment->CameraHeight() != sample.height || gEnvironment->WatershedRequests() != watershedRequests)
        { fail("distant coastal slot did not reuse ocean-only preparation and snap to the new height"); return; }
        std::cout << "Distant slot crossing: ocean-only chunks, no watershed requests, camera on destination height.\n";
        std::cout << "Render cache OpenGL verification passed.\n";
        glutLeaveMainLoop();
    }
}
class PreparationIndicator final : public Actor
{
public:
    explicit PreparationIndicator(const world::EnvironmentActor* environment)
        : Actor({}, 0, {}), environment_(environment) {}
    void Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView& camera) const override
    {
        if (!environment_->Preparing() && !environment_->PreparationLimited()) return;
        const float width = (std::min)(320.0f, camera.width * 0.6f);
        const float y = -camera.height * 0.5f + 28;
        const auto total = environment_->RequestedCells();
        const float progress = total ? (std::min)(1.0f, static_cast<float>(environment_->PreparedCells()) / total) : 0;
        const world::ScreenPoint background[4] = { { -width / 2, y }, { width / 2, y },
            { width / 2, y + 8 }, { -width / 2, y + 8 } };
        renderer.DrawSolidQuad(background, 0.18f, 0.20f, 0.24f, 1);
        const float end = -width / 2 + (std::max)(2.0f, width * progress);
        const world::ScreenPoint fill[4] = { { -width / 2, y }, { end, y }, { end, y + 8 }, { -width / 2, y + 8 } };
        renderer.DrawSolidQuad(fill, environment_->PreparationLimited() ? 0.9f : 0.1f, 0.65f, 0.7f, 1);
    }
private:
    const world::EnvironmentActor* environment_;
};
class WuyiTraveler final : public Actor
{
public:
    WuyiTraveler() : Actor({}, 0, {}) {}
    void Render(Renderer& renderer, const world::FloatingOrigin&, const world::CameraView&) const override
    {
        const world::ScreenPoint robe[]{{-7, 1}, {7, 1}, {4, 14}, {-4, 14}};
        const world::ScreenPoint hat[]{{-8, 17}, {8, 17}, {3, 21}, {-3, 21}};
        // The camera follows the fractional player position at ground height.
        // Therefore the projected point at the feet is the centre of the view.
        const world::ScreenPoint rim[]{{-12, 0}, {0, 6}, {12, 0}, {0, -6}};
        const world::ScreenPoint center[]{{-8, 0}, {0, 3}, {8, 0}, {0, -3}};
        renderer.DrawSolidQuad(rim, 0.07f, 0.13f, 0.15f, 1);
        renderer.DrawSolidQuad(center, 0.90f, 0.91f, 0.80f, 1);
        renderer.DrawSolidQuad(robe, 0.76f, 0.79f, 0.66f, 1);
        renderer.DrawSolidRect(0, 15, 0, 6, 0.73f, 0.53f, 0.39f, 1);
        renderer.DrawSolidQuad(hat, 0.37f, 0.26f, 0.19f, 1);
    }
};
enum class InspectionRequest { Profile, Environment, CitySites };
using InspectionResult = std::variant<world::EnvironmentSurvey, world::CitySiteSurvey>;
std::future<InspectionResult> gInspectionJob;
std::shared_ptr<std::atomic_bool> gInspectionCancel;
world::EnvironmentSurvey gSurvey;
world::CitySiteSurvey gCitySurvey;
world::CityRouteOverlay* gCityOverlay = nullptr;
world::WorldPosition gInspectionCenter;
std::uint64_t gInspectionId = 0, gPendingInspectionId = 0, gInspectionSeed = 0;
std::size_t gNextStop = 0;
std::size_t gNextCitySite = 0;
InspectionRequest gInspectionType = InspectionRequest::Profile;
bool gInspectionQueued = false;

void MoveTo(world::WorldPosition position)
{
    gMovement = {}; gCamera.position = position; gCamera.offset = {}; gCamera.travelVelocity = {};
    gPlayer->SetPosition(position); gPlayer->SetOffset({}); gOrigin.Rebase(position);
}
void VisitNextStop()
{
    if (gSurvey.stops.empty()) return;
    const auto& stop = gSurvey.stops[gNextStop++ % gSurvey.stops.size()];
    constexpr const char* names[] = { "저경사 지점", "급경사 지점", "수면 지점", "암반 지점" };
    MoveTo(stop.position);
    gCamera.pixelsPerMeter = 1;
    gShowGrid = false; gGrid->SetVisible(false); gEnvironment->SetVisible(true);
    gEnvironmentMode = 0; gEnvironment->SetView(world::EnvironmentView::Surface);
    std::cout << names[static_cast<int>(stop.kind)] << " | 위치 " << stop.position.x << ',' << stop.position.z
        << " | 높이 " << stop.sample.height << "m | 경사 " << stop.sample.slope << '\n';
}
void RequestInspection(InspectionRequest type)
{
    ++gInspectionId;
    if (gInspectionCancel) gInspectionCancel->store(true);
    gInspectionCenter = gCamera.position; gInspectionSeed = gEnvironment->Seed();
    gInspectionType = type; gInspectionQueued = true;
    if (type == InspectionRequest::Environment) { gSurvey = {}; gNextStop = 0; }
    if (type == InspectionRequest::CitySites)
    {
        gCitySurvey = {}; gNextCitySite = 0;
        gCityOverlay->SetSurvey(gCitySurvey);
    }
}
void ReportCitySites(const world::CitySiteSurvey& survey)
{
    if (survey.status == world::CitySurveyStatus::Canceled) return;
    if (survey.status == world::CitySurveyStatus::TerrainUnavailable)
    {
        std::cout << "도시 부지 조사에 필요한 지형이 준비되지 않았습니다. 주변 지형이 준비된 뒤 F7을 다시 누르세요.\n";
        return;
    }
    std::cout << "도시 부지 조사 | 후보 " << survey.sites.size() << "개 | 연결 후보 "
        << survey.connections.size() << "개\n";
    for (std::size_t i = 0; i < survey.sites.size(); ++i)
    {
        const auto& site = survey.sites[i];
        const auto area = site.plots.size() * world::kCityPlotMeters * world::kCityPlotMeters;
        std::cout << "부지 " << i + 1 << " | 위치 " << site.center.x << ',' << site.center.z
            << " | 기존 후보 " << area << "m² | 도로 확보 " << site.roadReservedArea
            << "m² | 남은 면적 " << area - site.roadReservedArea
            << "m² | 도로변 구획 " << site.lots.size() << "개 (" << site.lotArea << "m²)"
            << " | 내부 도로 " << site.internalRoads.size()
            << "개 | 경계 진입점 " << site.entrances.size() << "개\n";
    }
    for (const auto& connection : survey.connections)
    {
        constexpr const char* names[] = {"도로", "경사로", "교량", "연결 경로 없음", "지형 자료 부족"};
        std::cout << "부지 " << connection.fromSite + 1 << " → " << connection.toSite + 1
            << " | " << names[static_cast<int>(connection.kind)];
        if (!connection.waypoints.empty())
            std::cout << " | 진입점 " << connection.from.x << ',' << connection.from.z << " → "
                << connection.to.x << ',' << connection.to.z << " | 경유점 " << connection.waypoints.size() << "개";
        if (connection.groundRouteCost) std::cout << " | 지상 비용 " << *connection.groundRouteCost;
        if (connection.bridgeRouteCost) std::cout << " | 교량 비용 " << *connection.bridgeRouteCost;
        if (connection.kind == world::CityConnectionKind::Bridge)
            std::cout << " | 경간 " << connection.bridgeSpan << "m | 교대 "
                << connection.bridgeFrom.x << ',' << connection.bridgeFrom.z << " → "
                << connection.bridgeTo.x << ',' << connection.bridgeTo.z;
        std::cout << '\n';
    }
}
void PollInspection()
{
    if (gInspectionJob.valid() && gInspectionJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        try
        {
            auto inspection = gInspectionJob.get();
            if (gPendingInspectionId != gInspectionId) return;
            if (auto* citySites = std::get_if<world::CitySiteSurvey>(&inspection))
            {
                ReportCitySites(*citySites);
                gCitySurvey = std::move(*citySites);
                gCityOverlay->SetSurvey(gCitySurvey);
                gCityOverlay->SetVisible(true);
                return;
            }
            auto& result = std::get<world::EnvironmentSurvey>(inspection);
            if (!result.canceled && result.seed == gEnvironment->Seed())
            {
                if (result.profileValid)
                {
                    const auto assessment = world::AssessSite(result.footprint);
                    std::cout << "32m 부지 표본 | 중심 " << result.center.x << ',' << result.center.z
                        << " | 높이차 " << result.footprint.maximumHeight - result.footprint.minimumHeight
                        << "m | 최대 경사 " << result.footprint.maximumSlope
                        << " | 수면 비중 " << result.footprint.waterFraction
                        << " | 경사 제한 " << assessment.slopeLimited << " | 높이차 제한 " << assessment.reliefLimited
                        << " | 물 제한 " << assessment.waterLimited
                        << " | 후보 " << assessment.Suitable() << " (5x5 표본, 전체 부지 보장 아님)\n";
                }
                else std::cout << "부지의 지형 표본이 아직 준비되지 않았습니다.\n";
                if (!result.profileOnly)
                {
                    std::cout << "환경 조사 | 표본 " << result.samples << " | 발견 유형 " << result.stops.size()
                        << "/4 (없는 유형은 강제로 만들지 않음)\n";
                    gSurvey = std::move(result);
                    VisitNextStop();
                }
            }
        }
        catch (const std::exception& error) { std::cerr << "Inspection failed: " << error.what() << '\n'; }
    }
    if (!gInspectionJob.valid() && gInspectionQueued)
    {
        gPendingInspectionId = gInspectionId; gInspectionQueued = false;
        gInspectionCancel = std::make_shared<std::atomic_bool>(false);
        const auto seed = gInspectionSeed; const auto center = gInspectionCenter;
        const auto cancel = gInspectionCancel; const auto type = gInspectionType;
        const bool terraced = type != InspectionRequest::CitySites && gTerraced;
        gInspectionJob = std::async(std::launch::async,
            [seed, center, type, cancel, sample = gEnvironment->CaptureSampler(terraced)]() -> InspectionResult
            {
                if (type == InspectionRequest::CitySites) return world::SurveyCitySites(center, sample, *cancel);
                return world::SurveyEnvironmentSamples(seed, center, type == InspectionRequest::Profile, cancel, sample);
            });
    }
}

bool IsHeld(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

DebugPanelData CollectDiagnostics()
{
    auto panel = gModulePrototype ? gModulePrototype->Diagnostics() : DebugPanelData{};
    if (gModulePrototype && (gModulePrototype->DestinationsOpen() || gModulePrototype->SchoolPanelOpen()
        || gModulePrototype->ModelPreviewOpen())) return panel;
    const auto add = [&](const auto&... values)
    {
        std::wostringstream line;
        line << std::fixed << std::setprecision(2);
        (line << ... << values);
        panel.rows.push_back(line.str());
    };
    if (gWuyiLandscape)
    {
        panel.heading = L"무이산  ·  지형 디버그";
        panel.feedback = {wuyiObjectives[gWuyiCheckpoint]};
        add(L"고도  ", static_cast<int>(std::lround(gWuyiLandscape->GroundHeight(gCamera))), L" m",
            gWuyiLandscape->GroundOccluded(gCamera) ? L"  ·  산에 가려짐" : L"");
        if (gWuyiCheckpoint < wuyiCheckpoints.size())
        {
            const auto position = gPlayer->Position();
            const auto target = wuyiCheckpoints[gWuyiCheckpoint];
            const auto distance = std::hypot(static_cast<double>(target.x - position.x), static_cast<double>(target.z - position.z));
            if (distance <= 48) panel.feedback.emplace_back(L"E 상호작용");
            else panel.feedback.push_back(L"목표까지 " + std::to_wstring(static_cast<int>(distance)) + L" m");
        }
        panel.controls = L"F2 패널   E 상호작용";
    }
    else if (!gModulePrototype)
    {
        const auto position = gPlayer->Position();
        const auto address = world::AddressAt(position);
        constexpr const wchar_t* modes[] = { L"지표", L"고도", L"경사", L"수분", L"재질", L"부지 참고" };
        panel.heading = L"대륙 수계  ·  환경 디버그";
        add(modes[gEnvironmentMode], gTerraced ? L"  ·  단차" : L"  ·  연속면", L"  ·  시드 ", gEnvironment->Seed());
        add(L"위치  ", position.x, L", ", position.z);
        add(L"청크  ", address.chunk.x, L", ", address.chunk.z);
        world::EnvironmentSample sample;
        if (gEnvironment->TrySample(position, sample))
        {
            add(L"지면  ", sample.height, L" m  ·  경사 ", sample.slope);
            add(L"수분  ", sample.moisture, L"  ·  암반 ", sample.rock);
        }
        add(gEnvironment->PreparationFailed() ? L"환경 준비 실패  " :
            gEnvironment->Preparing() ? L"환경 준비 중  " : L"준비  ",
            gEnvironment->PreparedCells(), L"/", gEnvironment->RequestedCells());
        if (gEnvironment->PreparationLimited()) panel.feedback.emplace_back(L"표시 범위 한도  ·  근처 원본 셀 표시");
        if (gInspectionQueued || gInspectionJob.valid()) panel.feedback.emplace_back(L"환경 조사 중");
        panel.controls = L"F2 패널   F6 환경 조사   F7 부지 조사";
    }
    add(L"FPS  ", static_cast<int>(gDebugFps), L"  ·  드로우 콜 ", gRenderer->FrameDrawCallCount(),
        L"  ·  배율 ", gCamera.pixelsPerMeter);
    return panel;
}
void RenderScene()
{
    if (gWuyiLandscape || gModulePrototype) glClearColor(0.10f, 0.14f, 0.14f, 1.0f);
    else glClearColor(0.015f, 0.019f, 0.035f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (gRenderer && (gPlayer || gModulePrototype))
    {
        const auto renderStarted = Clock::now();
        gRenderer->BeginFrame();
        if (gModulePrototype) gModulePrototype->BeginHudFrame();
        gScene.Render(*gRenderer, gOrigin, gCamera);
        gRenderer->EndFrame();
        ++gFrames;
        const auto now = Clock::now();
        const double seconds = std::chrono::duration<double>(now - gLastDiagnostics).count();
        if (seconds >= 1.0)
        {
            const double fps = gFrames / seconds;
            if (gWuyiLandscape || gModulePrototype)
            {
                std::cout << "FPS " << fps << " | draw calls " << gRenderer->FrameDrawCallCount()
                    << " | terrain upload bytes " << gRenderer->FrameTerrainUploadBytes() << '\n';
            }
            else
            {
                std::cout << "FPS " << fps << " | draw calls " << gRenderer->FrameDrawCallCount()
                    << " | quads " << gRenderer->FrameQuadCount()
                    << " | water triangles " << gEnvironment->WaterTriangles()
                    << " | cached terrain " << gEnvironment->PatchCount()
                    << " | prepare ms " << gEnvironment->PreparationMilliseconds()
                    << " | ready " << gEnvironment->PreparedCells() << '/' << gEnvironment->RequestedCells()
                    << " | first display ms " << gEnvironment->FirstDisplayMilliseconds() << '\n';
                std::cout << "Terrain upload bytes " << gRenderer->FrameTerrainUploadBytes()
                    << " | builds " << gEnvironment->BuildCount()
                    << " | sample cache " << gEnvironment->SampleCacheHits() << '/' << gEnvironment->SampleCacheMisses()
                    << " | render CPU ms " << std::chrono::duration<double, std::milli>(Clock::now() - renderStarted).count() << '\n';
            }
            gDebugFps = fps;
            gFrames = 0; gLastDiagnostics = now;
        }
        VerifyRenderCacheFrame();
        VerifyTravelFrame();
        const bool inventory = gGameHud && gModulePrototype && gModulePrototype->InventoryOpen();
        if (gGameHud && gModulePrototype && !inventory)
            gGameHud->DrawNpcLabels(gModulePrototype->NpcHeadLabels(), gCamera.width, gCamera.height);
        if (!inventory && gDebugPanel && (gShowDebugPanel || (gModulePrototype
            && (gModulePrototype->EditingSeed() || gModulePrototype->DestinationsOpen()
                || gModulePrototype->SchoolPanelOpen() || gModulePrototype->ModelPreviewOpen()))))
        {
            if (gDebugRefresh || now - gLastDebugSample >= std::chrono::milliseconds(200))
            {
                gDebugData = CollectDiagnostics();
                gLastDebugSample = now;
                gDebugRefresh = false;
            }
            gDebugPanel->Draw(gDebugData, gCamera.width, gCamera.height);
        }
        if (inventory) gGameHud->DrawInventory(gModulePrototype->ReadInventory(), gCamera.width, gCamera.height);
    }
    glutSwapBuffers();
}
void Update(int)
{
    if (!gRenderer || !glutGetWindow()) return;
    const auto now = Clock::now();
    const double seconds = std::chrono::duration<double>(now - gLastUpdate).count();
    gLastUpdate = now;
    gCamera.travelVelocity = {};
    if (gModulePrototype)
    {
        const bool focused = GetForegroundWindow() == gWindow;
        const auto input = focused
            ? world::MovementInput{IsHeld('W'), IsHeld('S'), IsHeld('A'), IsHeld('D'), IsHeld(VK_SHIFT)}
            : world::MovementInput{};
        gModulePrototype->Tick(seconds, input, focused && IsHeld('Z'), focused && IsHeld(VK_CONTROL));
        gModulePrototype->Follow(gCamera);
        gOrigin.Rebase(gCamera.position);
        glutPostRedisplay();
        glutTimerFunc(16, Update, 0);
        return;
    }
    if (!gVerifyRenderCache && gPlayer
        && (gVerifyTravel ? gTravel.leg >= 0 : GetForegroundWindow() == gWindow))
    {
        const world::MovementInput input = gVerifyTravel ? travelLegs[gTravel.leg].input
            : world::MovementInput{IsHeld('W'), IsHeld('S'), IsHeld('A'), IsHeld('D'), IsHeld(VK_SHIFT)};
        const auto previous = gMovement;
        const auto step = gWuyiLandscape
            ? world::AdvanceMovement(gMovement, input, seconds, 1, {22, 2.2})
            : world::AdvanceMovement(gMovement, input, seconds, gCamera.pixelsPerMeter);
        world::WorldPosition moved;
        if (world::TryMove(gPlayer->Position(), step.x, step.z, moved)
            && (!gWuyiLandscape || world::WuyiMap::Contains(moved)))
        {
            if (seconds > 0)
                gCamera.travelVelocity = {static_cast<float>(step.x / seconds), static_cast<float>(step.z / seconds)};
            gPlayer->SetPosition(moved); gCamera.position = moved; gOrigin.Rebase(moved);
        }
        else gMovement = previous;
        gCamera.offset = { static_cast<float>(gMovement.remainderX), static_cast<float>(gMovement.remainderZ) };
        gPlayer->SetOffset(gCamera.offset);
    }
    PollInspection();
    glutPostRedisplay();
    glutTimerFunc(16, Update, 0);
}
void KeyInput(unsigned char key, int, int)
{
    gDebugRefresh = true;
    if (gModulePrototype)
    {
        if (gModulePrototype->ModelPreviewOpen())
        {
            if (key == 27) gModulePrototype->ToggleModelPreview();
            return;
        }
        if (key == '\t' && gGameHud)
        {
            if (gModulePrototype->InventoryOpen()) gModulePrototype->CloseInventory();
            else if (gModulePrototype->OpenInventory()) gGameHud->Open();
            return;
        }
        if (gModulePrototype->InventoryOpen())
        {
            if (key == 27) gModulePrototype->CloseInventory();
            return;
        }
        if (key == 27)
        {
            if (gModulePrototype->SchoolPanelOpen()) gModulePrototype->CloseSchoolPanel();
            else if (gModulePrototype->DestinationsOpen()) gModulePrototype->CancelDestinations();
            else if (gModulePrototype->EditingSeed()) gModulePrototype->CancelSeedEdit();
            else if (!gModulePrototype->CloseAtlas()) glutLeaveMainLoop();
            return;
        }
        try
        {
            if (!gModulePrototype->EditingSeed() && !gModulePrototype->SchoolPanelOpen() && (key == '+' || key == '='))
            {
                if (!gModulePrototype->ZoomWorldAtlas(1))
                    gCamera.pixelsPerMeter = (std::min)(32.0f, gCamera.pixelsPerMeter * 1.35f);
            }
            else if (!gModulePrototype->EditingSeed() && !gModulePrototype->SchoolPanelOpen() && (key == '-' || key == '_'))
            {
                if (!gModulePrototype->ZoomWorldAtlas(-1))
                    gCamera.pixelsPerMeter = (std::max)(gModulePrototype->MinimumZoom(gCamera), gCamera.pixelsPerMeter / 1.35f);
            }
            else gModulePrototype->Key(key);
            gModulePrototype->Follow(gCamera);
        }
        catch (const std::exception& error) { std::cerr << "모듈 생성 실패 | " << error.what() << '\n'; }
        return;
    }
    if (key == 27) { glutLeaveMainLoop(); return; }
    if (gWuyiLandscape)
    {
        if (key == '+' || key == '=') gCamera.pixelsPerMeter = (std::min)(2.0f, gCamera.pixelsPerMeter * 1.4f);
        if (key == '-' || key == '_') gCamera.pixelsPerMeter = (std::max)(0.15f, gCamera.pixelsPerMeter / 1.4f);
        if (key == 'r' || key == 'R')
        {
            MoveTo(world::WuyiMap::village);
            gWuyiCheckpoint = 0;
            gWuyiLandscape->SetDestination(wuyiCheckpoints.front());
        }
        if ((key == 'e' || key == 'E') && gWuyiCheckpoint < wuyiCheckpoints.size())
        {
            const auto target = wuyiCheckpoints[gWuyiCheckpoint], current = gPlayer->Position();
            if (std::hypot(static_cast<double>(target.x - current.x), static_cast<double>(target.z - current.z)) <= 48)
            {
                constexpr const char* messages[]{
                    "나루터 사공 | 이 서찰을 청운문에 전해 주시오. 산길 표지를 따라 올라가면 됩니다.",
                    "산길 표지 | 청운문 산문은 북쪽 능선 너머에 있다.",
                    "청운문 문지기 | 서찰을 잘 받았소. 먼 길 오시느라 수고하셨소."};
                std::cout << messages[gWuyiCheckpoint++] << '\n';
                if (gWuyiCheckpoint < wuyiCheckpoints.size())
                    gWuyiLandscape->SetDestination(wuyiCheckpoints[gWuyiCheckpoint]);
                else gWuyiLandscape->SetDestination(std::nullopt);
            }
        }
        return;
    }
    if (key == '+' || key == '=') gCamera.pixelsPerMeter = (std::min)(kMaximumPixelsPerMeter, gCamera.pixelsPerMeter * 2);
    if (key == '-' || key == '_') gCamera.pixelsPerMeter = (std::max)(kMinimumPixelsPerMeter, gCamera.pixelsPerMeter * 0.5f);
    if (key >= '1' && key <= '6')
    {
        gEnvironmentMode = key - '1';
        gEnvironment->SetView(static_cast<world::EnvironmentView>(gEnvironmentMode));
    }
    if (key == 'g' || key == 'G')
    {
        gShowGrid = !gShowGrid; gGrid->SetVisible(gShowGrid); gEnvironment->SetVisible(!gShowGrid);
    }
    if (key == 'n' || key == 'N')
    {
        static int index = 0;
        constexpr std::uint64_t seeds[] = { world::kWorldSeed, 42, 987654321 };
        index = (index + 1) % 3;
        gEnvironment->SetSeed(seeds[index]);
        ++gInspectionId; gInspectionQueued = false; gSurvey = {}; gNextStop = 0;
        gCitySurvey = {}; gNextCitySite = 0;
        gCityOverlay->SetSurvey(gCitySurvey);
        if (gInspectionCancel) gInspectionCancel->store(true);
    }
    if (key == 'p' || key == 'P') RequestInspection(InspectionRequest::Profile);
    if (key == 'v' || key == 'V') { gTerraced = !gTerraced; gEnvironment->SetTerraced(gTerraced); }
    if (key == 't' || key == 'T') { gMonochrome = !gMonochrome; gEnvironment->SetMonochrome(gMonochrome); }
}
void SpecialInput(int key, int, int)
{
    gDebugRefresh = true;
    if (key == GLUT_KEY_F2)
    {
        gShowDebugPanel = !gShowDebugPanel;
        glutPostRedisplay();
        return;
    }
    if (gModulePrototype)
    {
        try
        {
            if (key == GLUT_KEY_F5 && (glutGetModifiers() & GLUT_ACTIVE_CTRL))
            {
                gModulePrototype->ToggleModelPreview();
                return;
            }
            if (gModulePrototype->ModelPreviewOpen())
            {
                if (key == GLUT_KEY_LEFT) gModulePrototype->BrowseModels(-1);
                if (key == GLUT_KEY_RIGHT) gModulePrototype->BrowseModels(1);
                if (key == GLUT_KEY_PAGE_UP) gModulePrototype->BrowseModels(-10);
                if (key == GLUT_KEY_PAGE_DOWN) gModulePrototype->BrowseModels(10);
                return;
            }
            if ((key == GLUT_KEY_F1 || key == GLUT_KEY_F11) && gGameHud)
            {
                if (key == GLUT_KEY_F1 && gModulePrototype->InventoryOpen()) gModulePrototype->CloseInventory();
                else if (gModulePrototype->OpenInventory()) gGameHud->Open(key == GLUT_KEY_F11);
                return;
            }
            if (gModulePrototype->InventoryOpen()) return;
            if (key == GLUT_KEY_F11) { gModulePrototype->ToggleManuals(); return; }
            if (key == GLUT_KEY_F12) { gModulePrototype->BeginSeedEdit(); return; }
            if (gModulePrototype->SchoolPanelOpen())
            {
                if (key == GLUT_KEY_UP) gModulePrototype->SelectManual(-1);
                if (key == GLUT_KEY_DOWN) gModulePrototype->SelectManual(1);
                return;
            }
            if (key == GLUT_KEY_F7) { gModulePrototype->ToggleDestinations(); return; }
            if (gModulePrototype->DestinationsOpen())
            {
                if (key == GLUT_KEY_UP) gModulePrototype->SelectDestination(-1);
                if (key == GLUT_KEY_DOWN) gModulePrototype->SelectDestination(1);
                if (key == GLUT_KEY_PAGE_UP) gModulePrototype->SelectDestination(-7);
                if (key == GLUT_KEY_PAGE_DOWN) gModulePrototype->SelectDestination(7);
                return;
            }
            if (gDebugPanel && gShowDebugPanel)
            {
                if (key == GLUT_KEY_PAGE_UP) { gModulePrototype->AdjustMovementSpeed(1); return; }
                if (key == GLUT_KEY_PAGE_DOWN) { gModulePrototype->AdjustMovementSpeed(-1); return; }
                if (key == GLUT_KEY_F10) { gModulePrototype->ToggleClickTravel(); return; }
            }
            if (key == GLUT_KEY_F3) gModulePrototype->ToggleDebug();
            if (key == GLUT_KEY_F4) gModulePrototype->CycleAtlas();
            if (key == GLUT_KEY_F5) gModulePrototype->TogglePreviewSize();
            if (key == GLUT_KEY_F6) gModulePrototype->VisitNextVillage();
            if (key == GLUT_KEY_F8) gModulePrototype->ToggleNationalAtlas();
            if (key == GLUT_KEY_F9) gModulePrototype->ToggleLocalAtlas();
            if (key == GLUT_KEY_LEFT && !gModulePrototype->CombatDirection(-1, 0)) gModulePrototype->SelectRegion(-1, 0);
            if (key == GLUT_KEY_RIGHT && !gModulePrototype->CombatDirection(1, 0)) gModulePrototype->SelectRegion(1, 0);
            if (key == GLUT_KEY_DOWN && !gModulePrototype->CombatDirection(0, -1)) gModulePrototype->SelectRegion(0, -1);
            if (key == GLUT_KEY_UP && !gModulePrototype->CombatDirection(0, 1)) gModulePrototype->SelectRegion(0, 1);
            gModulePrototype->Follow(gCamera);
        }
        catch (const std::exception& error) { std::cerr << "모듈 생성 실패 | " << error.what() << '\n'; }
        return;
    }
    if (gWuyiLandscape) return;
    if (key == GLUT_KEY_F6)
    {
        if ((glutGetModifiers() & GLUT_ACTIVE_SHIFT) || gSurvey.stops.empty()) RequestInspection(InspectionRequest::Environment);
        else VisitNextStop();
        return;
    }
    if (key == GLUT_KEY_F7) { RequestInspection(InspectionRequest::CitySites); return; }
    if (key == GLUT_KEY_F9) { gCityOverlay->SetVisible(!gCityOverlay->Visible()); return; }
    if (key == GLUT_KEY_F8)
    {
        if (gCitySurvey.sites.empty()) return;
        const auto index = gNextCitySite++ % gCitySurvey.sites.size();
        MoveTo(gCitySurvey.sites[index].center);
        std::cout << "도시 부지 " << index + 1 << " 방문\n";
        return;
    }
    if (key != GLUT_KEY_PAGE_UP && key != GLUT_KEY_PAGE_DOWN) return;
    world::WorldPosition moved;
    if (world::TryMove(gCamera.position, key == GLUT_KEY_PAGE_UP ? 4096 : -4096, 0, moved))
    {
        MoveTo(moved);
    }
}
void MouseInput(int button, int state, int x, int y)
{
    if (button != GLUT_LEFT_BUTTON || state != GLUT_DOWN || !gModulePrototype) return;
    try
    {
        if (gGameHud && gModulePrototype->InventoryOpen())
        {
            gModulePrototype->ApplyInventory(gGameHud->Click(x, y));
            gDebugRefresh = true;
            glutPostRedisplay();
            return;
        }
        if (!gDebugPanel || !gShowDebugPanel || gDebugPanel->Contains(x, y)) return;
        if (!gModulePrototype->JumpToClickedTile(gCamera, x, y)) return;
        gModulePrototype->Follow(gCamera);
        gOrigin.Rebase(gCamera.position);
        gDebugRefresh = true;
        glutPostRedisplay();
    }
    catch (const std::exception& error) { std::cerr << "타일 이동 실패 | " << error.what() << '\n'; }
}
void Resize(int width, int height)
{
    gCamera.width = (std::max)(1, width); gCamera.height = (std::max)(1, height);
    if (gModulePrototype)
        gCamera.pixelsPerMeter = (std::max)(gCamera.pixelsPerMeter, gModulePrototype->MinimumZoom(gCamera));
    if (gRenderer) gRenderer->Resize(gCamera.width, gCamera.height);
    glutPostRedisplay();
}
void Close()
{
    if (gInspectionCancel) gInspectionCancel->store(true);
    gDebugPanel.reset();
    gGameHud.reset();
    gRenderer.reset();
}
std::filesystem::path WuyiElevationPath()
{
    wchar_t executable[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (!length || length >= MAX_PATH) throw std::runtime_error("실행 파일 경로를 읽을 수 없습니다.");
    return std::filesystem::path(executable).parent_path() / "Assets" / "WuyiElevation.bin";
}
}
int main(int argc, char** argv)
{
    bool wuyiMap = false, wudangDem = false, jianghuDem = false, expandedDem = false;
    bool moduleOnly = false, syntheticDem = false;
    for (int i = 1; i < argc; ++i)
    {
        constexpr const char* imagePrefix = "--verify-render-cache-image=";
        constexpr const char* travelCapturePrefix = "--verify-travel-captures=";
        const bool verify = std::strcmp(argv[i], "--verify-render-cache") == 0;
        const bool travel = std::strcmp(argv[i], "--verify-travel") == 0;
        const bool image = std::strncmp(argv[i], imagePrefix, std::strlen(imagePrefix)) == 0;
        const bool travelCapture = std::strncmp(argv[i], travelCapturePrefix, std::strlen(travelCapturePrefix)) == 0;
        const bool procedural = std::strcmp(argv[i], "--procedural-world") == 0;
        const bool wuyi = std::strcmp(argv[i], "--wuyi-world") == 0;
        const bool wudang = std::strcmp(argv[i], "--wudang-dem") == 0;
        const bool jianghu = std::strcmp(argv[i], "--jianghu-dem") == 0;
        const bool expanded = std::strcmp(argv[i], "--expanded-dem") == 0;
        const bool oldModules = std::strcmp(argv[i], "--module-only") == 0;
        const bool synthetic = std::strcmp(argv[i], "--synthetic-dem") == 0;
        if (verify || image || travel || travelCapture || procedural || wuyi || wudang || jianghu || expanded || oldModules || synthetic)
        {
            wuyiMap |= wuyi;
            wudangDem |= wudang;
            jianghuDem |= jianghu;
            expandedDem |= expanded;
            moduleOnly |= oldModules;
            syntheticDem |= synthetic;
            gProceduralWorld |= procedural;
            gVerifyRenderCache |= verify || image;
            gVerifyTravel |= travel || travelCapture;
            if (image) gVerificationImage = argv[i] + std::strlen(imagePrefix);
            if (travelCapture) gTravelCaptures = argv[i] + std::strlen(travelCapturePrefix);
            for (int j = i; j + 1 < argc; ++j) argv[j] = argv[j + 1];
            --argc; --i;
        }
    }
    argv[argc] = nullptr;
    const int selectedDemModes = static_cast<int>(wudangDem) + static_cast<int>(jianghuDem) + static_cast<int>(expandedDem);
    const bool otherMode = wuyiMap || moduleOnly || syntheticDem || gProceduralWorld || gVerifyRenderCache || gVerifyTravel;
    if (selectedDemModes > 1 || (selectedDemModes > 0 && otherMode))
    {
        std::cerr << "Select a single terrain mode.\n";
        return 1;
    }
    if (gVerifyRenderCache && gVerifyTravel)
    {
        std::cerr << "Select one terrain verification mode.\n";
        return 1;
    }
    const bool continuousWorld = selectedDemModes == 0 && !otherMode;
    SetConsoleOutputCP(CP_UTF8);
    std::cout << std::unitbuf;
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    const bool moduleMap = !wuyiMap && !gProceduralWorld && !gVerifyRenderCache && !gVerifyTravel;
    glutInitContextProfile(moduleMap ? GLUT_CORE_PROFILE : GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(kWindowSize, kWindowSize);
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glutCreateWindow("v3 Render and Movement");
    if (glewInit() != GLEW_OK) { std::cerr << "OpenGL 초기화 실패\n"; return 1; }
    gWindow = WindowFromDC(wglGetCurrentDC());
    gRenderer = std::make_unique<Renderer>(kWindowSize, kWindowSize);
    if (!gRenderer->IsInitialized()) { std::cerr << "렌더러 초기화 실패\n"; return 1; }
    if (moduleMap)
    {
        try
        {
            std::optional<wuxia::MacroTerrain> macro;
            std::vector<wuxia::MacroTerrain> expansionTemplates;
            if (wudangDem || jianghuDem)
            {
                const auto asset = WuyiElevationPath().parent_path() / (jianghuDem ? "JianghuElevation.bin" : "WudangElevation.bin");
                const world::WuyiMap dem(asset);
                macro = wuxia::GenerateMacroTerrain({}, [&](double x, double y)
                { return dem.Height(static_cast<float>(x), static_cast<float>(world::WuyiMap::extent - y)); });
                std::cout << (jianghuDem ? "중원 강호" : "무당산") << " | 사전 변환한 실지형 사용\n";
            }
            else if (!moduleOnly && !continuousWorld)
            {
                const auto asset = WuyiElevationPath();
                if (!syntheticDem && std::filesystem::exists(asset))
                {
                    const world::WuyiMap dem(asset);
                    macro = wuxia::GenerateMacroTerrain({}, [&](double x, double y)
                    {
                        return dem.Height(static_cast<float>(x), static_cast<float>(world::WuyiMap::extent - y));
                    });
                    for (const auto filename : {"WuyiRegion.bin", "HuangshanRegion.bin", "HuaiPlainRegion.bin"})
                    {
                        const auto regional = asset.parent_path() / filename;
                        if (!std::filesystem::exists(regional)) continue;
                        const world::WuyiMap regionalDem(regional);
                        expansionTemplates.push_back(wuxia::GenerateMacroTerrain({}, [&](double x, double y)
                        {
                            return regionalDem.Height(static_cast<float>(x),static_cast<float>(world::WuyiMap::extent-y));
                        }));
                    }
                    std::cout << "확장 지형 | 중국 DEM 지역 템플릿 " << expansionTemplates.size() << "개\n";
                }
                else
                {
                    std::cout << "합성 고도 데이터 사용\n";
                    macro = wuxia::GenerateMacroTerrain({}, wuxia::SyntheticElevation);
                }
            }
            auto prototype = std::make_unique<wuxia::ModulePrototype>(20261116, std::move(macro),
                std::move(expansionTemplates), continuousWorld ? wuxia::ModuleWorld::Continuous
                    : jianghuDem ? wuxia::ModuleWorld::Jianghu
                    : wudangDem ? wuxia::ModuleWorld::Wudang : wuxia::ModuleWorld::Expanded,
                WuyiElevationPath().parent_path());
            gModulePrototype = prototype.get();
            gScene.AddRootActor(std::move(prototype));
            gScene.AddRootActor(std::make_unique<wuxia::ModuleFigure>(*gModulePrototype, true));
            gScene.AddRootActor(std::make_unique<wuxia::ModuleFigure>(*gModulePrototype, false));
            gScene.AddRootActor(std::make_unique<wuxia::ResidentsActor>(*gModulePrototype));
            gCamera.pixelsPerMeter = 8;
            gModulePrototype->Follow(gCamera);
            gOrigin.Rebase(gCamera.position);
        }
        catch (const std::exception& error) { std::cerr << "모듈 생성 실패 | " << error.what() << '\n'; return 1; }
    }
    else
    {
        auto environment = std::make_unique<world::EnvironmentActor>();
        gEnvironment = environment.get(); gScene.AddRootActor(std::move(environment));
        if (wuyiMap && !gProceduralWorld && !gVerifyRenderCache && !gVerifyTravel)
        {
            try
            {
                auto landscape = std::make_unique<world::WuyiLandscape>(WuyiElevationPath());
                gWuyiLandscape = landscape.get();
                gScene.AddRootActor(std::move(landscape));
                gEnvironment->SetVisible(false);
            }
            catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
        }
        gGrid = &gScene.AddRootActor(std::make_unique<CoordinateGridActor>()); gGrid->SetVisible(false);
        auto cityOverlay = std::make_unique<world::CityRouteOverlay>(*gEnvironment);
        gCityOverlay = cityOverlay.get();
        gScene.AddRootActor(std::move(cityOverlay));
        gCamera.pixelsPerMeter = gWuyiLandscape ? 0.65f : 1.0f;
        if (gWuyiLandscape) gPlayer = &gScene.AddRootActor(std::make_unique<WuyiTraveler>());
        else gPlayer = &gScene.AddRootActor(std::make_unique<Actor>(world::WorldPosition{}, 16.0f, ActorColor{0.1f, 0.9f, 0.95f, 1}));
        if (!gWuyiLandscape) gScene.AddRootActor(std::make_unique<PreparationIndicator>(gEnvironment));
        gVerificationStart = gWuyiLandscape ? world::WuyiMap::village : world::EnvironmentActor::StartPosition(gEnvironment->Seed());
        MoveTo(gVerificationStart);
    }
    gLastUpdate = gLastDiagnostics = Clock::now();
    if (gWindow) SetWindowTextW(gWindow, continuousWorld ? L"연속 강호 · 무협 프로토타입"
        : jianghuDem ? L"중원 강호 · 무협 프로토타입"
        : wudangDem ? L"무당산 · 무협 프로토타입" : L"무협 프로토타입");
    if (!gVerifyRenderCache && !gVerifyTravel)
    {
        try { gDebugPanel = std::make_unique<DebugPanel>(); }
        catch (const std::exception& error) { std::cerr << "디버그 패널 초기화 실패 | " << error.what() << '\n'; }
        if (gModulePrototype)
        {
            try { gGameHud = std::make_unique<GameHud>(); }
            catch (const std::exception& error) { std::cerr << "게임 UI 초기화 실패 | " << error.what() << '\n'; }
        }
    }
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(RenderScene); glutReshapeFunc(Resize); glutKeyboardFunc(KeyInput); glutCloseFunc(Close);
    glutSpecialFunc(SpecialInput);
    glutMouseFunc(MouseInput);
    glutTimerFunc(16, Update, 0);
    glutMainLoop();
    gPlayer = nullptr; gDebugPanel.reset(); gGameHud.reset(); gRenderer.reset();
    return gVerificationFailed ? 1 : 0;
}
