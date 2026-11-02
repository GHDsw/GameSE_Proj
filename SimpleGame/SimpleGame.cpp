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

#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Scene/SceneGraph.h"
#include "World/WorldSeed.h"
#include "World/TerrainDebugView.h"
#include "World/TerrainSurvey.h"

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
            gPixelsPerMeter, kWindowSize, gViewMode, gRelief, gMonochrome);
        const GLboolean depth = glIsEnabled(GL_DEPTH_TEST);
        glDisable(GL_DEPTH_TEST);
        gScene.Render(*gRenderer, gOrigin, gPlayer->Position(), gPixelsPerMeter);
        if (depth) glEnable(GL_DEPTH_TEST);
    }
    glutSwapBuffers();
    if (gRenderer) std::cout << "Terrain frame | draw calls " << gRenderer->DrawCalls()
        << " | render ms " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() << std::endl;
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
    else
    {
        const std::int64_t stride = (std::max)(std::int64_t{ 1 },
            static_cast<std::int64_t>(4.0f / gPixelsPerMeter));
        const std::int64_t step = stride
            * ((glutGetModifiers() & GLUT_ACTIVE_SHIFT) ? 8 : 1);
        std::int64_t dx = 0;
        std::int64_t dz = 0;
        switch (key)
        {
        case 'a': case 'A': dx = -step; dz = step; break;
        case 'd': case 'D': dx = step; dz = -step; break;
        case 'w': case 'W': dx = step; dz = step; break;
        case 's': case 'S': dx = -step; dz = -step; break;
        default: return;
        }
        MovePlayer(dx, dz);
        return;
    }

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
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(kWindowSize, kWindowSize);
    glutCreateWindow("Quarter-view World Terrain");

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
    const auto spawn = gLandmarks[0].found ? gLandmarks[0].position : world::WorldPosition{ 0, 0 };
    gPlayer = &gScene.AddRootActor(std::unique_ptr<Actor>(new Actor(
        spawn, 16.0f, { 0.1f, 0.9f, 0.95f, 1.0f })));
    gOrigin.Rebase(gPlayer->Position());
    UpdateDebugTitle();

    glutDisplayFunc(RenderScene);
    glutKeyboardFunc(KeyInput);
    glutSpecialFunc(SpecialKeyInput);
    glutMainLoop();

    gPlayer = nullptr;
    gRenderer.reset();
    return 0;
}
