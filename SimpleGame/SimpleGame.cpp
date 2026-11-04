/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)
Licensed under the What The Hell License.
*/
#include "stdafx.h"
#include <Windows.h>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <sstream>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "Scene/SceneGraph.h"
#include "World/CoordinateGridActor.h"
#include "World/PlayerMovement.h"
#include "World/EnvironmentActor.h"

namespace
{
constexpr int kWindowSize = 800;
constexpr float kMinimumPixelsPerMeter = 0.0078125f, kMaximumPixelsPerMeter = 16.0f;
using Clock = std::chrono::steady_clock;
std::unique_ptr<Renderer> gRenderer;
SceneGraph gScene;
Actor* gPlayer = nullptr;
world::EnvironmentActor* gEnvironment = nullptr;
Actor* gGrid = nullptr;
bool gShowGrid = false;
int gEnvironmentMode = 0;
world::EnvironmentGenerator gInspector;
world::FloatingOrigin gOrigin;
world::CameraView gCamera;
world::MovementState gMovement;
Clock::time_point gLastUpdate = Clock::now(), gLastDiagnostics = Clock::now();
std::uint64_t gFrames = 0;
HWND gWindow = nullptr;

bool IsHeld(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

void UpdateTitle(double fps)
{
    const auto position = gPlayer->Position();
    const auto address = world::AddressAt(position);
    const auto sample = gInspector.Sample(position);
    constexpr const wchar_t* modes[] = { L"지표", L"고도", L"경사", L"수분", L"재질" };
    std::wostringstream title;
    title << L"v3 지형·환경 | " << modes[gEnvironmentMode] << L" | 높이 " << sample.height << L"m | 경사 " << sample.slope
        << L" | 수분 " << sample.moisture << L" | 암반 " << sample.rock
        << (gEnvironment->Preparing() ? L" | 환경 준비 중" : L"")
        << L" | 시드 " << gEnvironment->Seed() << L" | 위치 " << position.x << L"," << position.z
        << L" | 청크 " << address.chunk.x << L"," << address.chunk.z
        << L" | 배율 " << gCamera.pixelsPerMeter << L" | FPS " << static_cast<int>(fps)
        << L" | draw " << gRenderer->FrameDrawCallCount();
    if (gWindow) SetWindowTextW(gWindow, title.str().c_str());
}
void RenderScene()
{
    glClearColor(0.015f, 0.019f, 0.035f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (gRenderer && gPlayer)
    {
        gRenderer->BeginFrame();
        gScene.Render(*gRenderer, gOrigin, gCamera);
        gRenderer->EndFrame();
        ++gFrames;
        const auto now = Clock::now();
        const double seconds = std::chrono::duration<double>(now - gLastDiagnostics).count();
        if (seconds >= 1.0)
        {
            const double fps = gFrames / seconds;
            std::cout << "FPS " << fps << " | draw calls " << gRenderer->FrameDrawCallCount()
                << " | quads " << gRenderer->FrameQuadCount()
                << " | cached terrain " << gEnvironment->PatchCount()
                << " | prepare ms " << gEnvironment->PreparationMilliseconds() << '\n';
            UpdateTitle(fps); gFrames = 0; gLastDiagnostics = now;
        }
    }
    glutSwapBuffers();
}
void Update(int)
{
    const auto now = Clock::now();
    const double seconds = std::chrono::duration<double>(now - gLastUpdate).count();
    gLastUpdate = now;
    bool moving = false;
    if (gPlayer && GetForegroundWindow() == gWindow)
    {
        const world::MovementInput input{ IsHeld('W'), IsHeld('S'), IsHeld('A'), IsHeld('D'), IsHeld(VK_SHIFT) };
        moving = (input.forward != input.backward) || (input.left != input.right);
        const auto previous = gMovement;
        const auto step = world::AdvanceMovement(gMovement, input, seconds, gCamera.pixelsPerMeter);
        world::WorldPosition moved;
        if (world::TryMove(gPlayer->Position(), step.x, step.z, moved))
        {
            gPlayer->SetPosition(moved); gCamera.position = moved; gOrigin.Rebase(moved);
        }
        else gMovement = previous;
        gCamera.offset = { static_cast<float>(gMovement.remainderX), static_cast<float>(gMovement.remainderZ) };
        gPlayer->SetOffset(gCamera.offset);
    }
    if (gEnvironment) gEnvironment->SetMoving(moving);
    glutPostRedisplay();
    glutTimerFunc(16, Update, 0);
}
void KeyInput(unsigned char key, int, int)
{
    if (key == 27) { glutLeaveMainLoop(); return; }
    if (key == '+' || key == '=') gCamera.pixelsPerMeter = (std::min)(kMaximumPixelsPerMeter, gCamera.pixelsPerMeter * 2);
    if (key == '-' || key == '_') gCamera.pixelsPerMeter = (std::max)(kMinimumPixelsPerMeter, gCamera.pixelsPerMeter * 0.5f);
    if (key >= '1' && key <= '5')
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
        gEnvironment->SetSeed(seeds[index]); gInspector = world::EnvironmentGenerator(seeds[index]);
    }
}
void SpecialInput(int key, int, int)
{
    if (key != GLUT_KEY_PAGE_UP && key != GLUT_KEY_PAGE_DOWN) return;
    world::WorldPosition moved;
    if (world::TryMove(gCamera.position, key == GLUT_KEY_PAGE_UP ? 4096 : -4096, 0, moved))
    {
        gMovement = {}; gCamera.position = moved; gCamera.offset = {};
        gPlayer->SetPosition(moved); gPlayer->SetOffset({}); gOrigin.Rebase(moved);
    }
}
void Resize(int width, int height)
{
    gCamera.width = (std::max)(1, width); gCamera.height = (std::max)(1, height);
    if (gRenderer) gRenderer->Resize(gCamera.width, gCamera.height);
    glutPostRedisplay();
}
void Close() { gRenderer.reset(); }
}
int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DEPTH | GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(kWindowSize, kWindowSize);
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glutCreateWindow("v3 Render and Movement");
    if (glewInit() != GLEW_OK) { std::cerr << "OpenGL 초기화 실패\n"; return 1; }
    gWindow = WindowFromDC(wglGetCurrentDC());
    gRenderer = std::make_unique<Renderer>(kWindowSize, kWindowSize);
    if (!gRenderer->IsInitialized()) { std::cerr << "렌더러 초기화 실패\n"; return 1; }
    auto environment = std::make_unique<world::EnvironmentActor>();
    gEnvironment = environment.get(); gScene.AddRootActor(std::move(environment));
    gGrid = &gScene.AddRootActor(std::make_unique<CoordinateGridActor>()); gGrid->SetVisible(false);
    gCamera.pixelsPerMeter = 0.25f;
    gPlayer = &gScene.AddRootActor(std::make_unique<Actor>(world::WorldPosition{}, 16, ActorColor{ 0.1f, 0.9f, 0.95f, 1 }));
    gOrigin.Rebase(gPlayer->Position());
    gLastUpdate = gLastDiagnostics = Clock::now();
    UpdateTitle(0);
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(RenderScene); glutReshapeFunc(Resize); glutKeyboardFunc(KeyInput); glutCloseFunc(Close);
    glutSpecialFunc(SpecialInput);
    glutTimerFunc(16, Update, 0);
    glutMainLoop();
    gPlayer = nullptr; gRenderer.reset();
    return 0;
}
