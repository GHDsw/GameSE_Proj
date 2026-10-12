/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/

#include "stdafx.h"

#include <Windows.h>
#include <cstdint>
#include <iostream>
#include <memory>
#include <sstream>

#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Scene/SceneGraph.h"
#include "World/WorldSeed.h"

namespace
{
constexpr int kWindowSize = 800;
constexpr float kPixelsPerMeter = 4.0f;

std::unique_ptr<Renderer> gRenderer;
SceneGraph gScene;
Actor* gPlayer = nullptr;
world::FloatingOrigin gOrigin;

void UpdateDebugTitle()
{
    if (!gPlayer)
        return;

    const world::WorldPosition position = gPlayer->Position();
    const world::Address address = world::AddressAt(position);
    const world::WorldPosition anchor = gOrigin.Anchor();
    std::wostringstream title;
    title << L"월드 좌표 실험 | 위치 " << position.x << L"," << position.z
        << L" | 청크 " << address.chunk.x << L"," << address.chunk.z
        << L" | 섹터 " << address.sector.x << L"," << address.sector.z
        << L" | 지역 " << address.region.x << L"," << address.region.z
        << L" | 대지역 " << address.macroRegion.x << L"," << address.macroRegion.z
        << L" | 원점 " << anchor.x << L"," << anchor.z
        << L" | 시드 " << world::kWorldSeed
        << L" | 생성기 " << world::kGeneratorVersion;

    HWND window = WindowFromDC(wglGetCurrentDC());
    if (window)
        SetWindowTextW(window, title.str().c_str());
}

void DrawCoordinateGrid()
{
    const world::WorldPosition player = gPlayer->Position();
    const world::GridCoordinate center = world::GridAt(player, world::kChunkSize);
    const float offsetX = static_cast<float>(world::FloorMod(player.x, world::kChunkSize));
    const float offsetZ = static_cast<float>(world::FloorMod(player.z, world::kChunkSize));
    const float cellSize = static_cast<float>(world::kChunkSize) * kPixelsPerMeter;

    // This grid visualizes coordinates; it is not generated terrain or a world object.
    for (std::int64_t dz = -2; dz <= 2; ++dz)
    {
        for (std::int64_t dx = -2; dx <= 2; ++dx)
        {
            world::GridCoordinate coordinate;
            if (!world::TryAdd(center.x, dx, coordinate.x)
                || !world::TryAdd(center.z, dz, coordinate.z))
                continue;

            const std::uint64_t key = world::DeriveSeed(world::kWorldSeed,
                world::SeedCategory::Debug, coordinate);
            const float tint = static_cast<float>(key % 5) * 0.012f;
            const float x = (static_cast<float>(dx * world::kChunkSize)
                + world::kChunkSize / 2.0f - offsetX) * kPixelsPerMeter;
            const float z = (static_cast<float>(dz * world::kChunkSize)
                + world::kChunkSize / 2.0f - offsetZ) * kPixelsPerMeter;
            gRenderer->DrawSolidRect(x, z, 0.0f, cellSize - 2.0f,
                0.055f + tint, 0.065f + tint, 0.095f + tint, 1.0f);
        }
    }
}

void RenderScene()
{
    glClearColor(0.015f, 0.019f, 0.035f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (gRenderer && gRenderer->IsInitialized() && gPlayer)
    {
        DrawCoordinateGrid();
        gScene.Render(*gRenderer, gOrigin, gPlayer->Position(), kPixelsPerMeter);
    }
    glutSwapBuffers();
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

    const std::int64_t step = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) ? 8 : 1;
    std::int64_t dx = 0;
    std::int64_t dz = 0;
    switch (key)
    {
    case 'a': case 'A': dx = -step; break;
    case 'd': case 'D': dx = step; break;
    case 'w': case 'W': dz = step; break;
    case 's': case 'S': dz = -step; break;
    default: return;
    }

    world::WorldPosition moved;
    if (world::TryMove(gPlayer->Position(), dx, dz, moved))
    {
        gPlayer->SetPosition(moved);
        gOrigin.Rebase(moved);
        UpdateDebugTitle();
        glutPostRedisplay();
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
    glutCreateWindow("World Coordinates");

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
    glutMainLoop();

    gPlayer = nullptr;
    gRenderer.reset();
    return 0;
}
