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
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <chrono>
#include <cstring>
#include <vector>
#include <initializer_list>

#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Scene/SceneGraph.h"
#include "World/WorldSeed.h"
#include "World/TerrainDebugView.h"
#include "World/TerrainSurvey.h"
#include "World/ContinuousMovement.h"

namespace
{
constexpr int kWindowSize = 800;

std::unique_ptr<Renderer> gRenderer;
SceneGraph gScene;
Actor* gPlayer = nullptr;
world::FloatingOrigin gOrigin;
world::TerrainGenerator gTerrain;
world::TerrainDebugView gTerrainView;
world::TerrainViewMode gViewMode = world::TerrainViewMode::Biome;
float gPixelsPerMeter = 0.5f;
bool gRelief = true, gMonochrome = false;
std::array<world::TerrainLandmark, 5> gLandmarks;
int gLandmarkIndex = -1;
world::ContinuousMovement gMovement;
world::MovementVelocity gVelocity;
HWND gGameWindow = nullptr;
auto gLastUpdate = std::chrono::steady_clock::now();
world::MovementInput gTapped;
bool gVerifyPan = false, gVerificationStarted = false;
auto gVerificationStart = std::chrono::steady_clock::now();
unsigned int gVerificationFrames = 0, gVerificationBlankFrames = 0, gVerificationErrors = 0;
unsigned int gVerificationCoverageSamples = 0, gVerificationCoverageFailures = 0;
std::vector<double> gVerificationTimes;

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
    case world::TerrainViewMode::Continentalness: return L"대륙성";
    case world::TerrainViewMode::Erosion: return L"침식 성향";
    case world::TerrainViewMode::PeaksAndValleys: return L"능선과 계곡";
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
    title << L"지형 " << ViewName(gViewMode)
        << L" | " << BiomeName(terrain.biome)
        << L" | 높이 " << terrain.elevationMeters << L"m"
        << (gRelief ? L" | 높이 표시" : L" | 평면 표시")
        << L" | 침식 " << terrain.erosion
        << L" | 능선/계곡 " << terrain.peaksAndValleys
        << L" | 습도 " << terrain.moisture
        << L" | 대지역 " << address.macroRegion.x << L"," << address.macroRegion.z
        << L" | 위치 " << position.x << L"," << position.z
        << L" | 청크 " << address.chunk.x << L"," << address.chunk.z
        << L" | 섹터 " << address.sector.x << L"," << address.sector.z
        << L" | 지역 " << address.region.x << L"," << address.region.z
        << L" | 원점 " << anchor.x << L"," << anchor.z
        << L" | 시드 " << world::kWorldSeed
        << L" | 지형 생성기 " << world::kTerrainGeneratorVersion
        << L" | 배율 " << gPixelsPerMeter;
    if (gTerrainView.Metrics().preparing) title << L" | 지형 준비 중";

    HWND window = WindowFromDC(wglGetCurrentDC());
    if (window)
        SetWindowTextW(window, title.str().c_str());
}

void MovePlayer(std::int64_t dx, std::int64_t dz)
{
    world::WorldPosition moved;
    if (world::TryMove(gPlayer->Position(), dx, dz, moved))
    {
        gPlayer->SetPosition(moved);
        gMovement.Reset(moved);
        gOrigin.Rebase(moved);
        UpdateDebugTitle();
        glutPostRedisplay();
    }
}

void RenderScene()
{
    const auto start = std::chrono::steady_clock::now();
    if (gRenderer) gRenderer->BeginFrame();
    glClearColor(0.015f, 0.019f, 0.035f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (gRenderer && gRenderer->IsInitialized() && gPlayer)
    {
        gTerrainView.Render(*gRenderer, gTerrain, gPlayer->Position(),
            gPixelsPerMeter, kWindowSize, gViewMode, gRelief, gMonochrome,
            gMovement.FractionX(), gMovement.FractionZ(), static_cast<float>(gVelocity.x), static_cast<float>(gVelocity.z));
        const GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
        glDisable(GL_DEPTH_TEST);
        gScene.Render(*gRenderer, gOrigin, gPlayer->Position(), gPixelsPerMeter);
        if (depth) glEnable(GL_DEPTH_TEST);
    }
    if (gVerifyPan && gVerificationStarted && gVerificationFrames % 15 == 0)
    {
        GLint viewport[4]; glGetIntegerv(GL_VIEWPORT, viewport);
        bool uncovered = false;
        for (const int x : { 1, viewport[2] / 2, viewport[2] - 2 })
        for (const int y : { 1, viewport[3] / 2, viewport[3] - 2 })
        {
            unsigned char rgb[4]{};
            glReadPixels(x, y, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, rgb);
            if (std::abs(static_cast<int>(rgb[0]) - 4) <= 1 && std::abs(static_cast<int>(rgb[1]) - 5) <= 1
                && std::abs(static_cast<int>(rgb[2]) - 9) <= 1) uncovered = true;
        }
        ++gVerificationCoverageSamples;
        if (uncovered) ++gVerificationCoverageFailures;
    }
    glutSwapBuffers();
    static auto reportStart = std::chrono::steady_clock::now();
    static unsigned int frames = 0;
    static double totalMs = 0, maximumMs = 0;
    const double milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (gVerifyPan && gVerificationStarted)
    {
        ++gVerificationFrames; gVerificationTimes.push_back(milliseconds);
        if (gTerrainView.Metrics().visibleBatches == 0) ++gVerificationBlankFrames;
        if (glGetError() != GL_NO_ERROR) ++gVerificationErrors;
    }
    totalMs += milliseconds; maximumMs = (std::max)(maximumMs, milliseconds); ++frames;
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - reportStart).count();
    if (gRenderer && elapsed >= 1)
    {
        const auto metrics = gTerrainView.Metrics();
        std::cout << "Terrain | FPS " << frames / elapsed << " | draw ranges " << gRenderer->DrawCalls()
            << " | batches " << metrics.visibleBatches << '/' << metrics.totalBatches
            << " | frame ms avg/max " << totalMs / frames << '/' << maximumMs
            << " | worker build ms " << metrics.buildMilliseconds << " | height cache hits " << metrics.cachedHeightHits
            << " | preparing " << metrics.preparing << std::endl;
        frames = 0; totalMs = maximumMs = 0; reportStart = std::chrono::steady_clock::now();
    }
}

void UpdateMovement(int)
{
    const auto now = std::chrono::steady_clock::now();
    const double seconds = (std::min)(0.05, std::chrono::duration<double>(now - gLastUpdate).count());
    gLastUpdate = now;
    world::MovementInput input;
    if (GetForegroundWindow() == gGameWindow)
    {
        const auto held = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
        input.left = held('A'); input.right = held('D'); input.up = held('W'); input.down = held('S');
        input.sprint = held(VK_SHIFT);
        input.left = input.left || gTapped.left; input.right = input.right || gTapped.right;
        input.up = input.up || gTapped.up; input.down = input.down || gTapped.down;
        input.sprint = input.sprint || gTapped.sprint;
    }
    gTapped = {};
    if (gVerifyPan)
    {
        if (!gVerificationStarted && gTerrainView.Metrics().patches > 0 && !gTerrainView.Metrics().preparing)
        { gVerificationStarted = true; gVerificationStart = now; }
        if (gVerificationStarted)
        {
            const double elapsed = std::chrono::duration<double>(now - gVerificationStart).count();
            const int phase = static_cast<int>(elapsed / 3);
            if (phase >= 4)
            {
                std::sort(gVerificationTimes.begin(), gVerificationTimes.end());
                const auto count = gVerificationTimes.size();
                std::cout << "PAN VERIFY | frames " << gVerificationFrames << " | FPS " << gVerificationFrames / elapsed
                    << " | p95 render ms " << (count ? gVerificationTimes[static_cast<std::size_t>((count - 1) * 0.95)] : 0)
                    << " | max render ms " << (count ? gVerificationTimes.back() : 0)
                    << " | empty terrain frames " << gVerificationBlankFrames << " | GL errors " << gVerificationErrors << std::endl;
                std::cout << "PAN COVERAGE | samples " << gVerificationCoverageSamples << " | uncovered " << gVerificationCoverageFailures << std::endl;
                gTerrainView.Shutdown(); glutLeaveMainLoop(); return;
            }
            gPixelsPerMeter = phase == 1 ? 0.0078125f : phase == 2 ? 0.125f : phase == 3 ? 4.0f : 0.25f;
            input = { false, true, true, false, phase == 1 || phase == 2 };
        }
    }
    gVelocity = world::ScreenMovementVelocity(input, (std::max)(gPixelsPerMeter, gTerrainView.DisplayScale(gPixelsPerMeter)));
    if (gPlayer && gMovement.Advance(gVelocity, seconds))
    {
        gPlayer->SetPosition(gMovement.Position());
        gOrigin.Rebase(gPlayer->Position());
    }
    static auto titleTime = now;
    if (now - titleTime >= std::chrono::milliseconds(250)) { UpdateDebugTitle(); titleTime = now; }
    glutPostRedisplay();
    glutTimerFunc(16, UpdateMovement, 0);
}

void KeyInput(unsigned char key, int, int)
{
    if (key == 27)
    {
        gTerrainView.Shutdown();
        glutLeaveMainLoop();
        return;
    }

    if (!gPlayer)
        return;

    if (key == 'w' || key == 'W' || key == 'a' || key == 'A' || key == 's' || key == 'S' || key == 'd' || key == 'D')
    {
        // Preserve a quick tap even if key-down/up both arrive between ticks.
        gTapped.up = gTapped.up || key == 'w' || key == 'W';
        gTapped.left = gTapped.left || key == 'a' || key == 'A';
        gTapped.down = gTapped.down || key == 's' || key == 'S';
        gTapped.right = gTapped.right || key == 'd' || key == 'D';
        gTapped.sprint = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
        return;
    }

    if (key == 'h' || key == 'H') gRelief = !gRelief;
    else if (key == 't' || key == 'T') gMonochrome = !gMonochrome;
    else if (key == '+' || key == '=')
        gPixelsPerMeter = (std::min)(4.0f, gPixelsPerMeter * 2.0f);
    else if (key == '-' || key == '_')
        gPixelsPerMeter = (std::max)(0.0078125f, gPixelsPerMeter * 0.5f);
    else if (key == '0')
        gViewMode = world::TerrainViewMode::PeaksAndValleys;
    else if (key >= '1' && key <= '9')
        gViewMode = static_cast<world::TerrainViewMode>(key - '1');
    else return; // Movement is sampled every update, independently of key repeat.

    UpdateDebugTitle();
    glutPostRedisplay();
}

void SpecialKeyInput(int key, int, int)
{
    if (!gPlayer)
        return;
    if (key == GLUT_KEY_F6)
    {
        for (int attempts = 0; attempts < 5; ++attempts)
        {
            gLandmarkIndex = (gLandmarkIndex + 1) % 5;
            if (!gLandmarks[gLandmarkIndex].found) continue;
            gPlayer->SetPosition(gLandmarks[gLandmarkIndex].position);
            gMovement.Reset(gPlayer->Position());
            gOrigin.Rebase(gPlayer->Position());
            gPixelsPerMeter = gLandmarkIndex == 2 ? 0.125f : gLandmarkIndex >= 3 ? 0.03125f : 0.25f;
            UpdateDebugTitle(); glutPostRedisplay();
            return;
        }
    }
    if (key == GLUT_KEY_F7 || key == GLUT_KEY_F8)
    {
        gPixelsPerMeter = key == GLUT_KEY_F7 ? 0.0078125f : 4.0f;
        UpdateDebugTitle(); glutPostRedisplay(); return;
    }
    if (key == GLUT_KEY_PAGE_UP)
        MovePlayer(world::kMacroRegionSize, world::kMacroRegionSize);
    else if (key == GLUT_KEY_PAGE_DOWN)
        MovePlayer(-world::kMacroRegionSize, -world::kMacroRegionSize);
}
}

int main(int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--verify-terrain-pan") == 0) gVerifyPan = true;
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(kWindowSize, kWindowSize);
    glutCreateWindow("Quarter-view World Terrain");
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glutIgnoreKeyRepeat(1);
    gGameWindow = WindowFromDC(wglGetCurrentDC());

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

    gLandmarks = world::SurveyTerrain(gTerrain);
    const auto spawn = gVerifyPan && gLandmarks[1].found ? gLandmarks[1].position
        : gLandmarks[0].found ? gLandmarks[0].position : world::WorldPosition{ 0, 0 };
    if (gVerifyPan) gPixelsPerMeter = 0.25f;
    gPlayer = &gScene.AddRootActor(std::unique_ptr<Actor>(new Actor(
        spawn, 16.0f, { 0.1f, 0.9f, 0.95f, 1.0f })));
    gOrigin.Rebase(gPlayer->Position());
    gMovement.Reset(gPlayer->Position());
    UpdateDebugTitle();

    glutDisplayFunc(RenderScene);
    glutKeyboardFunc(KeyInput);
    glutSpecialFunc(SpecialKeyInput);
    gLastUpdate = std::chrono::steady_clock::now();
    glutTimerFunc(0, UpdateMovement, 0);
    glutMainLoop();

    gTerrainView.Shutdown();
    gPlayer = nullptr;
    gRenderer.reset();
    return gVerificationErrors || (gVerifyPan && (gVerificationFrames < 100 || gVerificationBlankFrames > 0
        || gVerificationCoverageFailures > 0)) ? 1 : 0;
}
