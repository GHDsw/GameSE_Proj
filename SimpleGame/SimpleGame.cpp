/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/

#include "stdafx.h"

#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Scene/SceneGraph.h"
#include "World/CityDebugView.h"
#include "World/CityPrototypeView.h"
#include "World/PlayerMovement.h"
#include "World/WorldSeed.h"
#include "World/TerrainDebugView.h"
#include "World/TransportDebugView.h"

namespace
{
constexpr int kWindowSize = 800;
constexpr unsigned int kMovementTickMilliseconds = 16;

std::unique_ptr<Renderer> gRenderer;
HWND gWindow = nullptr;
SceneGraph gScene;
Actor* gPlayer = nullptr;
world::MovementState gMovement;
int gLastMovementTick = 0;
int gLastTitleUpdate = 0;
bool gTitleDirty = false;
world::FloatingOrigin gOrigin;
world::TerrainGenerator gTerrain;
world::CityGenerator gCities(gTerrain);
world::TransportGenerator gTransport(gTerrain, gCities);
world::TerrainDebugView gTerrainView;
world::TransportDebugView gTransportView;
world::CityDebugView gCityView;
world::CityPrototypeView gCityPrototype;
world::TerrainViewMode gViewMode = world::TerrainViewMode::Biome;
bool gTerrainRelief = true;
bool gTerrainMonochrome = false;
bool gTerrainShowcase = false;
bool gTerrainFeatures = false;
int gTerrainShowcaseIndex = -1;
world::WorldPosition gBeforeShowcase{};
float gBeforeShowcaseZoom = 4.0f;
bool gBeforeShowcaseRelief = true, gBeforeShowcaseMonochrome = false;
world::TerrainViewMode gBeforeShowcaseView = world::TerrainViewMode::Biome;
float gPixelsPerMeter = 4.0f;

struct Phase4Verification
{
    bool enabled = false;
    std::string capturePath;
    int stage = 0;
    int stageStart = 0;
    int exitCode = 0;
    std::size_t frames = 0;
    std::uint64_t maximumDrawCalls = 0;
    double totalFrameMilliseconds = 0.0;
    double maximumFrameMilliseconds = 0.0;
    std::vector<world::GridCoordinate> locations;
};
Phase4Verification gVerification;
void RenderScene();

bool ConfigureVerificationStages()
{
    gVerification.locations = { { 0, 0 }, { -9, 15 }, { -8, 16 } };
    const int span = world::TransportParameters{}.planningRegionMacroRegions;
    std::vector<world::CityAnchor> plannedCities;
    for (int z = 0; z < span; ++z)
    {
        for (int x = 0; x < span; ++x)
        {
            std::vector<world::CityAnchor> cities;
            if (!gCities.TryGenerateMacroRegion({ x, z }, cities))
                return false;
            plannedCities.insert(plannedCities.end(), cities.begin(), cities.end());
        }
    }
    const auto representative = world::SelectRegionalRepresentative(plannedCities);
    if (!representative)
        return false;
    gVerification.locations.push_back(world::GridAt(representative->position,
        world::kMacroRegionSize));
    gVerification.locations.push_back({ 4, -3 });
    gVerification.locations.push_back({ -9, 15 });
    world::TransportJunction junction;
    if (!world::TryMakeTransportJunction({ 0, 0 }, world::kWorldSeed,
        world::kTransportGeneratorVersion, junction))
        return false;
    gVerification.locations.push_back(world::GridAt(junction.position,
        world::kMacroRegionSize));
    if (!world::TryMakeTransportJunction({ 12, 0 }, world::kWorldSeed,
        world::kTransportGeneratorVersion, junction))
        return false;
    const auto emptyFocus = world::GridAt(junction.position,
        world::kMacroRegionSize);
    for (int dz = -1; dz <= 1; ++dz)
    {
        for (int dx = -1; dx <= 1; ++dx)
        {
            const world::GridCoordinate candidate = { emptyFocus.x + dx, emptyFocus.z + dz };
            std::vector<world::CityAnchor> cities;
            if (!gCities.TryGenerateMacroRegion(candidate, cities))
                return false;
            if (cities.empty())
            {
                gVerification.locations.push_back(candidate);
                std::cout << "Phase4 empty backbone focus " << candidate.x << ','
                    << candidate.z << '\n';
                return true;
            }
        }
    }
    return false;
}

void SetVerificationStage(int stage)
{
    gVerification.stage = stage;
    gVerification.stageStart = glutGet(GLUT_ELAPSED_TIME);
    gVerification.frames = 0;
    gVerification.totalFrameMilliseconds = 0.0;
    gVerification.maximumFrameMilliseconds = 0.0;
    gVerification.maximumDrawCalls = 0;
    gPixelsPerMeter = stage == 0 ? 0.0625f : 0.0078125f;
    const auto location = gVerification.locations[stage];
    gPlayer->SetPosition({ location.x * world::kMacroRegionSize
        + world::kMacroRegionSize / 2,
        location.z * world::kMacroRegionSize + world::kMacroRegionSize / 2 });
    gOrigin.Rebase(gPlayer->Position());
    gMovement = {};
}

bool SaveVerificationCapture(const std::string& path)
{
    std::vector<unsigned char> pixels(kWindowSize * kWindowSize * 3);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, kWindowSize, kWindowSize, GL_BGR, GL_UNSIGNED_BYTE,
        pixels.data());
    BITMAPFILEHEADER fileHeader = {};
    BITMAPINFOHEADER imageHeader = {};
    fileHeader.bfType = 0x4d42;
    fileHeader.bfOffBits = sizeof(fileHeader) + sizeof(imageHeader);
    fileHeader.bfSize = fileHeader.bfOffBits + static_cast<DWORD>(pixels.size());
    imageHeader.biSize = sizeof(imageHeader);
    imageHeader.biWidth = kWindowSize;
    imageHeader.biHeight = kWindowSize;
    imageHeader.biPlanes = 1;
    imageHeader.biBitCount = 24;
    imageHeader.biSizeImage = static_cast<DWORD>(pixels.size());
    std::ofstream output(path, std::ios::binary);
    output.write(reinterpret_cast<const char*>(&fileHeader), sizeof(fileHeader));
    output.write(reinterpret_cast<const char*>(&imageHeader), sizeof(imageHeader));
    output.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    return output.good();
}

void VerifyRenderedFrame(double milliseconds)
{
    ++gVerification.frames;
    gVerification.totalFrameMilliseconds += milliseconds;
    gVerification.maximumFrameMilliseconds = (std::max)(
        gVerification.maximumFrameMilliseconds, milliseconds);
    gVerification.maximumDrawCalls = (std::max)(
        gVerification.maximumDrawCalls, gRenderer->FrameDrawCallCount());
    const auto fail = [](const char* message)
    {
        std::cerr << "Phase4 verification failed: " << message << '\n';
        gVerification.exitCode = 1;
        glutLeaveMainLoop();
    };
    if (glGetError() != GL_NO_ERROR)
    {
        fail("OpenGL error");
        return;
    }
    if (glutGet(GLUT_ELAPSED_TIME) - gVerification.stageStart > 30000)
    {
        fail("region loading timeout");
        return;
    }
    const std::size_t expectedTransport = gVerification.stage == 0 ? 25 : 49;
    if (gCityView.CachedRegionCount() != 49 || gCityView.IsLoading()
        || gTransportView.CachedRegionCount() != expectedTransport
        || gTransportView.IsLoading() || gTransportView.IsAuditing())
        return;
    const auto& audit = gTransportView.LastAudit();
    if (audit.verifiedBackboneRegions != expectedTransport || audit.junctions == 0)
    {
        fail("incomplete global backbone");
        return;
    }
    for (const auto& issue : audit.issues)
    {
        const bool boundaryWarning = audit.hasOpenBoundary
            && (issue.kind == world::TransportAuditIssueKind::DisconnectedObservedGraph
                || issue.kind == world::TransportAuditIssueKind::DisconnectedMajorCities);
        if (!boundaryWarning)
        {
            fail("transport audit issue");
            return;
        }
    }
    std::cout << "Phase4 stage " << gVerification.stage
        << " | frames " << gVerification.frames << " | mean render ms "
        << gVerification.totalFrameMilliseconds / gVerification.frames
        << " | max render ms " << gVerification.maximumFrameMilliseconds
        << " | max draws " << gVerification.maximumDrawCalls
        << " | cities " << audit.ownedSettlements << " | links "
        << audit.uniqueLinks << " | major components "
        << audit.observedMajorComponents << " | junctions " << audit.junctions << '\n';
    if ((gVerification.stage == 1 || gVerification.stage == 3
        || gVerification.stage == 6 || gVerification.stage == 7)
        && !SaveVerificationCapture(gVerification.capturePath
            + (gVerification.stage == 3 ? ".regional.bmp"
                : gVerification.stage == 6 ? ".backbone.bmp"
                : gVerification.stage == 7 ? ".empty.bmp" : "")))
    {
        fail("frame capture failed");
        return;
    }
    if (static_cast<std::size_t>(gVerification.stage + 1)
        == gVerification.locations.size())
    {
        std::cout << "Phase4 OpenGL verification passed.\n";
        glutLeaveMainLoop();
        return;
    }
    SetVerificationStage(gVerification.stage + 1);
}

const wchar_t* BiomeName(world::BiomeType biome)
{
    switch (biome)
    {
    case world::BiomeType::Desert: return L"사막";
    case world::BiomeType::DryPlain: return L"건조 평야";
    case world::BiomeType::Grassland: return L"초원";
    case world::BiomeType::Forest: return L"숲";
    case world::BiomeType::Mountain: return L"산악";
    case world::BiomeType::Wetland: return L"습지";
    case world::BiomeType::Coastal: return L"해안";
    }
    return L"알 수 없음";
}

const wchar_t* ViewName(world::TerrainViewMode mode)
{
    switch (mode)
    {
    case world::TerrainViewMode::Biome: return L"바이옴";
    case world::TerrainViewMode::Elevation: return L"고도";
    case world::TerrainViewMode::Moisture: return L"습도";
    case world::TerrainViewMode::Temperature: return L"기온";
    case world::TerrainViewMode::Resources: return L"자원";
    case world::TerrainViewMode::Hazard: return L"위험도";
    case world::TerrainViewMode::HumanEnvironment: return L"인간 환경";
    case world::TerrainViewMode::CityScore: return L"도시 입지";
    }
    return L"알 수 없음";
}

void UpdateDebugTitle()
{
    if (!gPlayer)
        return;

    const world::WorldPosition position = gPlayer->Position();
    const world::Address address = world::AddressAt(position);
    const world::WorldPosition anchor = gOrigin.Anchor();
    const world::TerrainSample terrain = gTerrainShowcase ? gTerrain.SampleShowcase(position) : gTerrain.Sample(position);
    std::wostringstream title;
    title << std::fixed << std::setprecision(2);
    if (gCityPrototype.IsLoading())
        title << L"도시 구조 준비 중 | ";
    else if (gCityPrototype.HasLayout())
        title << L"도시 진단 관찰 " << gCityPrototype.DiagnosticObservationCount() << L"건 | ";
    if (gPixelsPerMeter <= 0.12f && gTransportView.AuditRevision() != 0)
    {
        const world::TransportAuditReport& audit = gTransportView.LastAudit();
        const std::size_t exhausted = static_cast<std::size_t>(std::count_if(
            audit.issues.begin(), audit.issues.end(),
            [](const world::TransportAuditIssue& issue)
            {
                return issue.kind
                    == world::TransportAuditIssueKind::GatewaySearchExhausted;
            }));
        title << L"주변 교통: 도시 " << audit.ownedSettlements
            << L", 길 " << audit.uniqueLinks
            << L", 관측 연결망 " << audit.observedComponents
            << L", 경고 " << audit.issues.size()
            << L"(탐색한계 " << exhausted << L")"
            << (audit.hasOpenBoundary ? L", 미조사 경계 있음" : L"")
            << L" | ";
    }
    if (gViewMode == world::TerrainViewMode::CityScore && !gTerrainShowcase)
    {
        const world::CityScore score = gCities.EvaluateSite(position);
        title << L"도시 입지 " << score.total
            << L" | 평탄 " << score.flatness
            << L" | 물 " << score.waterAccess
            << L" | 자원 " << score.resourceAccess
            << L" | 교통 " << score.transportPotential
            << L" | 산악 " << score.mountainPenalty
            << L" | 위험 " << score.hazardPenalty;
    }
    else
    {
        title << L"지형 " << ViewName(gViewMode)
            << L" | " << BiomeName(terrain.biome)
            << L" | 높이 " << terrain.elevationMeters << L"m"
            << L" | 습도 " << terrain.moisture;
    }
    title << L" | 대지역 " << address.macroRegion.x << L"," << address.macroRegion.z
        << L" | 위치 " << position.x << L"," << position.z
        << L" | 청크 " << address.chunk.x << L"," << address.chunk.z
        << L" | 섹터 " << address.sector.x << L"," << address.sector.z
        << L" | 지역 " << address.region.x << L"," << address.region.z
        << L" | 원점 " << anchor.x << L"," << anchor.z
        << L" | 시드 " << world::kWorldSeed
        << L" | 지형 생성기 " << gTerrain.Version()
        << L" | 배율 " << gPixelsPerMeter
        << (gTerrainRelief ? L" | 지형 높이 켜짐 (H)" : L" | 지형 높이 꺼짐 (H)")
        << (gTerrainMonochrome ? L" | 단색 (T)" : L" | 환경색 (T)")
        << (gTerrainFeatures ? L" | 지형 후보 켜짐 (F8)" : L" | 지형 후보 꺼짐 (F8)");
    const wchar_t* landforms[] = { L"평야", L"구릉", L"산지", L"고원", L"분지" };
    title << L" | 형태 " << landforms[static_cast<std::size_t>(terrain.landform)]
        << (gTerrainShowcase ? L" | 비교 구역 (F6 다음/F7 월드 복귀)" : L" | F6 형태 비교");

    if (gWindow)
        SetWindowTextW(gWindow, title.str().c_str());
}

bool MovePlayer(std::int64_t dx, std::int64_t dz)
{
    if (!gPlayer || (dx == 0 && dz == 0))
        return false;
    world::WorldPosition moved;
    if (world::TryMove(gPlayer->Position(), dx, dz, moved))
    {
        gPlayer->SetPosition(moved);
        gOrigin.Rebase(moved);
        gTitleDirty = true;
        glutPostRedisplay();
        return true;
    }
    return false;
}

bool IsKeyHeld(int key)
{
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}

void UpdateMovement(int)
{
    const int now = glutGet(GLUT_ELAPSED_TIME);
    const double elapsedSeconds = now >= gLastMovementTick
        ? static_cast<double>(now - gLastMovementTick) / 1000.0 : 0.0;
    gLastMovementTick = now;

    if (!gVerification.enabled && gPlayer && gWindow
        && GetForegroundWindow() == GetAncestor(gWindow, GA_ROOT))
    {
        const world::MovementInput input = {
            IsKeyHeld('W'), IsKeyHeld('S'), IsKeyHeld('A'),
            IsKeyHeld('D'), IsKeyHeld(VK_SHIFT)
        };
        const world::MovementStep step = world::AdvanceMovement(
            gMovement, input, elapsedSeconds, gPixelsPerMeter);
        MovePlayer(step.x, step.z);
    }
    if (gPlayer && !gTerrainShowcase)
    {
        world::WorldPosition arrival;
        const bool cityWasLoading = gCityPrototype.IsLoading();
        if (gCityPrototype.Update(arrival))
        {
            gPlayer->SetPosition(arrival);
            gOrigin.Rebase(arrival);
            gMovement = {};
            gPixelsPerMeter = 0.125f;
            gTitleDirty = true;
            glutPostRedisplay();
        }
        else if (cityWasLoading && !gCityPrototype.IsLoading())
        {
            gTitleDirty = true;
            glutPostRedisplay();
        }
        bool cacheChanged = gCityView.Update(gCities, gPlayer->Position(),
            gPixelsPerMeter);
        cacheChanged = gTransportView.Update(gTransport, gPlayer->Position(),
            gPixelsPerMeter) || cacheChanged;
        if (cacheChanged)
        {
            gTitleDirty = true;
            glutPostRedisplay();
        }
    }
    if (gTitleDirty && now - gLastTitleUpdate >= 200)
    {
        UpdateDebugTitle();
        gLastTitleUpdate = now;
        gTitleDirty = false;
    }
    if (gVerification.enabled)
        RenderScene();
    glutTimerFunc(kMovementTickMilliseconds, UpdateMovement, 0);
}

struct FrameDiagnostics
{
    std::uint64_t terrainDrawCalls = 0;
    std::uint64_t transportDrawCalls = 0;
    std::uint64_t cityDrawCalls = 0;
    std::uint64_t actorDrawCalls = 0;
    double terrainMilliseconds = 0.0;
    double transportMilliseconds = 0.0;
    double cityMilliseconds = 0.0;
    double actorMilliseconds = 0.0;
};

double ElapsedMilliseconds(std::chrono::steady_clock::time_point start,
    std::chrono::steady_clock::time_point end)
{
    return std::chrono::duration<double, std::milli>(end - start).count();
}

void PrintFrameDiagnostics(const Renderer* renderer,
    const FrameDiagnostics& diagnostics, double frameMilliseconds)
{
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point firstFrame = Clock::now();
    static Clock::time_point fpsWindowStart = firstFrame;
    static std::uint64_t fpsWindowFrames = 0;
    static std::uint64_t frameNumber = 0;
    static double fps = 0.0;

    ++frameNumber;
    ++fpsWindowFrames;
    const Clock::time_point now = Clock::now();
    const double elapsed = std::chrono::duration<double>(
        now - fpsWindowStart).count();
    if (elapsed >= 1.0)
    {
        fps = fpsWindowFrames / elapsed;
        fpsWindowFrames = 0;
        fpsWindowStart = now;
    }

    const std::uint64_t rectCalls = renderer
        ? renderer->FrameRectDrawCallCount() : 0;
    const std::uint64_t quadCalls = renderer
        ? renderer->FrameQuadDrawCallCount() : 0;
    std::cout << std::fixed << std::setprecision(1)
        << "Frame " << frameNumber << " | draw calls "
        << (renderer ? renderer->FrameDrawCallCount() : 0)
        << " (rect " << rectCalls << ", quad " << quadCalls << ")"
        << " [terrain " << diagnostics.terrainDrawCalls
        << ", transport " << diagnostics.transportDrawCalls
        << ", city " << diagnostics.cityDrawCalls
        << ", actor " << diagnostics.actorDrawCalls << "]"
        << " | frame ms " << frameMilliseconds
        << " [terrain " << diagnostics.terrainMilliseconds
        << ", transport " << diagnostics.transportMilliseconds
        << ", city " << diagnostics.cityMilliseconds
        << ", actor " << diagnostics.actorMilliseconds << "]"
        << " | cache city " << gCityView.CachedRegionCount()
        << (gCityView.IsLoading() ? "+" : "")
        << ", transport " << gTransportView.CachedRegionCount()
        << (gTransportView.IsLoading() ? "+" : "")
        << " | FPS ";
    if (fps > 0.0)
        std::cout << fps;
    else
        std::cout << "sampling";
    std::cout << '\n';
}

void RenderScene()
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point frameStart = Clock::now();
    FrameDiagnostics diagnostics;
    if (gRenderer)
        gRenderer->BeginFrame();
    glClearColor(0.015f, 0.019f, 0.035f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (gRenderer && gRenderer->IsInitialized() && gPlayer)
    {
        const Clock::time_point terrainStart = Clock::now();
        gTerrainView.Render(*gRenderer, gTerrain, gPlayer->Position(),
            gPixelsPerMeter, kWindowSize, gViewMode, &gCities, gTerrainRelief && !gVerification.enabled,
            gTerrainMonochrome, gTerrainShowcase, gTerrainFeatures);
        diagnostics.terrainMilliseconds = ElapsedMilliseconds(terrainStart,
            Clock::now());
        diagnostics.terrainDrawCalls = gRenderer->FrameDrawCallCount();

        const Clock::time_point transportStart = Clock::now();
        if ((!gTerrainRelief && !gTerrainShowcase) || gVerification.enabled) gTransportView.Render(*gRenderer, gPlayer->Position(),
            gPixelsPerMeter, kWindowSize);
        diagnostics.transportMilliseconds = ElapsedMilliseconds(
            transportStart, Clock::now());
        const std::uint64_t afterTransport = gRenderer->FrameDrawCallCount();
        diagnostics.transportDrawCalls = afterTransport
            - diagnostics.terrainDrawCalls;

        const Clock::time_point cityStart = Clock::now();
        if ((!gTerrainRelief && !gTerrainShowcase) || gVerification.enabled) gCityView.Render(*gRenderer, gPlayer->Position(),
            gPixelsPerMeter, kWindowSize);
        diagnostics.cityMilliseconds = ElapsedMilliseconds(cityStart,
            Clock::now());
        const std::uint64_t afterCity = gRenderer->FrameDrawCallCount();
        diagnostics.cityDrawCalls = afterCity - afterTransport;

        const Clock::time_point actorStart = Clock::now();
        if ((!gTerrainRelief && !gTerrainShowcase) || gVerification.enabled)
            gCityPrototype.Render(*gRenderer, gOrigin, gPlayer->Position(), gPixelsPerMeter, kWindowSize);
        gScene.Render(*gRenderer, gOrigin, gPlayer->Position(), gPixelsPerMeter);
        diagnostics.actorMilliseconds = ElapsedMilliseconds(actorStart,
            Clock::now());
        diagnostics.actorDrawCalls = gRenderer->FrameDrawCallCount()
            - afterCity;
    }
    const double milliseconds = ElapsedMilliseconds(frameStart, Clock::now());
    if (gVerification.enabled)
        VerifyRenderedFrame(milliseconds);
    glutSwapBuffers();
    if (!gVerification.enabled)
        PrintFrameDiagnostics(gRenderer.get(), diagnostics,
            ElapsedMilliseconds(frameStart, Clock::now()));
}

void KeyInput(unsigned char key, int, int)
{
    if (key == 27)
    {
        glutLeaveMainLoop();
        return;
    }

    if (!gPlayer)
        return;

    if (key == 'h' || key == 'H')
        gTerrainRelief = !gTerrainRelief;
    else if (key == 't' || key == 'T')
        gTerrainMonochrome = !gTerrainMonochrome;
    else if ((key == 'c' || key == 'C') && !gTerrainShowcase)
        gCityPrototype.Request(gTerrain, gCities, gTransport);
    else if (key == '+' || key == '=')
        gPixelsPerMeter = (std::min)(4.0f, gPixelsPerMeter * 2.0f);
    else if (key == '-' || key == '_')
        gPixelsPerMeter = (std::max)(0.0078125f, gPixelsPerMeter * 0.5f);
    else if (key >= '1' && key <= '8')
        gViewMode = static_cast<world::TerrainViewMode>(key - '1');
    else
        return;

    UpdateDebugTitle();
    gTitleDirty = false;
    glutPostRedisplay();
}

void SpecialKeyInput(int key, int, int)
{
    if (!gPlayer)
        return;
    if (key == GLUT_KEY_F6)
    {
        // Do not let a pending city teleport the comparison camera on completion.
        if (gCityPrototype.IsLoading()) return;
        if (!gTerrainShowcase)
        {
            gBeforeShowcase = gPlayer->Position(); gBeforeShowcaseZoom = gPixelsPerMeter; gTerrainShowcaseIndex = -1;
            gBeforeShowcaseRelief = gTerrainRelief; gBeforeShowcaseMonochrome = gTerrainMonochrome; gBeforeShowcaseView = gViewMode;
        }
        gTerrainShowcase = true;
        gTerrainShowcaseIndex = (gTerrainShowcaseIndex + 1) % static_cast<int>(world::kLandformCount);
        gPlayer->SetPosition({ world::kTerrainShowcaseMeters / 2 + gTerrainShowcaseIndex * world::kTerrainShowcaseMeters, 0 });
        gOrigin.Rebase(gPlayer->Position()); gMovement = {};
        gPixelsPerMeter = 0.75f; gTerrainRelief = true; gTerrainMonochrome = true;
        gViewMode = world::TerrainViewMode::Biome;
        UpdateDebugTitle(); glutPostRedisplay(); return;
    }
    if (key == GLUT_KEY_F8)
    {
        gTerrainFeatures = !gTerrainFeatures;
        UpdateDebugTitle(); glutPostRedisplay(); return;
    }
    if (key == GLUT_KEY_F7 && gTerrainShowcase)
    {
        gTerrainShowcase = false;
        gPlayer->SetPosition(gBeforeShowcase); gOrigin.Rebase(gBeforeShowcase);
        gPixelsPerMeter = gBeforeShowcaseZoom; gMovement = {};
        gTerrainRelief = gBeforeShowcaseRelief; gTerrainMonochrome = gBeforeShowcaseMonochrome; gViewMode = gBeforeShowcaseView;
        UpdateDebugTitle(); glutPostRedisplay(); return;
    }
    if (key == GLUT_KEY_F2)
    {
        gCityPrototype.WriteDiagnostics();
        return;
    }
    if (key == GLUT_KEY_PAGE_UP)
    {
        gMovement = {};
        if (MovePlayer(world::kMacroRegionSize, world::kMacroRegionSize))
        {
            UpdateDebugTitle();
            gTitleDirty = false;
        }
    }
    else if (key == GLUT_KEY_PAGE_DOWN)
    {
        gMovement = {};
        if (MovePlayer(-world::kMacroRegionSize, -world::kMacroRegionSize))
        {
            UpdateDebugTitle();
            gTitleDirty = false;
        }
    }
}
}

int main(int argc, char** argv)
{
    if (argc == 3 && std::string(argv[1]) == "--verify-phase4")
    {
        gVerification.enabled = true;
        // Preserve the legacy verification route explicitly. It does not
        // certify the new terrain/profile generation or its visuals.
        gTerrain = world::TerrainGenerator(world::kWorldSeed, 1);
        gVerification.capturePath = argv[2];
        argc = 1;
    }
    glutInit(&argc, argv);
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(kWindowSize, kWindowSize);
    glutCreateWindow("Quarter-view World Terrain");
    gWindow = WindowFromDC(wglGetCurrentDC());
    if (!gWindow)
        gWindow = GetActiveWindow();

    if (glewInit() != GLEW_OK)
    {
        std::cerr << "GLEW initialization failed.\n";
        return 1;
    }

    gRenderer.reset(new Renderer(kWindowSize, kWindowSize));
    if (!gRenderer->IsInitialized())
    {
        std::cerr << "Renderer initialization failed.\n";
        return 1;
    }

    gPlayer = &gScene.AddRootActor(std::unique_ptr<Actor>(new Actor(
        { 0, 0 }, 16.0f, { 0.1f, 0.9f, 0.95f, 1.0f })));
    gOrigin.Rebase(gPlayer->Position());
    if (gVerification.enabled)
    {
        if (!ConfigureVerificationStages())
        {
            std::cerr << "Phase4 verification setup failed.\n";
            return 1;
        }
        SetVerificationStage(0);
        glutHideWindow();
    }
    UpdateDebugTitle();

    glutDisplayFunc(RenderScene);
    glutKeyboardFunc(KeyInput);
    glutSpecialFunc(SpecialKeyInput);
    glutIgnoreKeyRepeat(1);
    gLastMovementTick = glutGet(GLUT_ELAPSED_TIME);
    gLastTitleUpdate = gLastMovementTick;
    glutTimerFunc(kMovementTickMilliseconds, UpdateMovement, 0);
    glutMainLoop();

    gPlayer = nullptr;
    gWindow = nullptr;
    gRenderer.reset();
    return gVerification.exitCode;
}
