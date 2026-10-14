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
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>

#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Scene/SceneGraph.h"
#include "World/CityDebugView.h"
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
world::TerrainViewMode gViewMode = world::TerrainViewMode::Biome;
float gPixelsPerMeter = 4.0f;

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
    const world::TerrainSample terrain = gTerrain.Sample(position);
    std::wostringstream title;
    title << std::fixed << std::setprecision(2);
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
    if (gViewMode == world::TerrainViewMode::CityScore)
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
        << L" | 생성기 " << world::kGeneratorVersion
        << L" | 배율 " << gPixelsPerMeter;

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

    if (gPlayer && gWindow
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
    if (gPlayer)
    {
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
            gPixelsPerMeter, kWindowSize, gViewMode, &gCities);
        diagnostics.terrainMilliseconds = ElapsedMilliseconds(terrainStart,
            Clock::now());
        diagnostics.terrainDrawCalls = gRenderer->FrameDrawCallCount();

        const Clock::time_point transportStart = Clock::now();
        gTransportView.Render(*gRenderer, gPlayer->Position(),
            gPixelsPerMeter, kWindowSize);
        diagnostics.transportMilliseconds = ElapsedMilliseconds(
            transportStart, Clock::now());
        const std::uint64_t afterTransport = gRenderer->FrameDrawCallCount();
        diagnostics.transportDrawCalls = afterTransport
            - diagnostics.terrainDrawCalls;

        const Clock::time_point cityStart = Clock::now();
        gCityView.Render(*gRenderer, gPlayer->Position(),
            gPixelsPerMeter, kWindowSize);
        diagnostics.cityMilliseconds = ElapsedMilliseconds(cityStart,
            Clock::now());
        const std::uint64_t afterCity = gRenderer->FrameDrawCallCount();
        diagnostics.cityDrawCalls = afterCity - afterTransport;

        const Clock::time_point actorStart = Clock::now();
        gScene.Render(*gRenderer, gOrigin, gPlayer->Position(), gPixelsPerMeter);
        diagnostics.actorMilliseconds = ElapsedMilliseconds(actorStart,
            Clock::now());
        diagnostics.actorDrawCalls = gRenderer->FrameDrawCallCount()
            - afterCity;
    }
    glutSwapBuffers();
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

    if (key == '+' || key == '=')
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
    glutInit(&argc, argv);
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
    return 0;
}
