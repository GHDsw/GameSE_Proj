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

namespace
{
constexpr int kWindowSize = 800;
constexpr float kMinimumPixelsPerMeter = 0.0078125f, kMaximumPixelsPerMeter = 16.0f;
using Clock = std::chrono::steady_clock;
std::unique_ptr<Renderer> gRenderer;
SceneGraph gScene;
Actor* gPlayer = nullptr;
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
    std::wostringstream title;
    title << L"v3 렌더링·이동 확인 | 위치 " << position.x << L"," << position.z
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
                << " | quads " << gRenderer->FrameQuadCount() << '\n';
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
    if (gPlayer && GetForegroundWindow() == gWindow)
    {
        const world::MovementInput input{ IsHeld('W'), IsHeld('S'), IsHeld('A'), IsHeld('D'), IsHeld(VK_SHIFT) };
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
    glutPostRedisplay();
    glutTimerFunc(16, Update, 0);
}
void KeyInput(unsigned char key, int, int)
{
    if (key == 27) { glutLeaveMainLoop(); return; }
    if (key == '+' || key == '=') gCamera.pixelsPerMeter = (std::min)(kMaximumPixelsPerMeter, gCamera.pixelsPerMeter * 2);
    if (key == '-' || key == '_') gCamera.pixelsPerMeter = (std::max)(kMinimumPixelsPerMeter, gCamera.pixelsPerMeter * 0.5f);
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
    gScene.AddRootActor(std::make_unique<CoordinateGridActor>());
    // Fixed landmarks make fractional camera motion and axis alignment visible.
    for (const auto position : { world::WorldPosition{ 32, 0 }, world::WorldPosition{ 0, 32 }, world::WorldPosition{ -32, 0 } })
        gScene.AddRootActor(std::make_unique<Actor>(position, 12, ActorColor{ 0.9f, 0.55f, 0.2f, 1 }));
    gPlayer = &gScene.AddRootActor(std::make_unique<Actor>(world::WorldPosition{}, 16, ActorColor{ 0.1f, 0.9f, 0.95f, 1 }));
    gOrigin.Rebase(gPlayer->Position());
    gLastUpdate = gLastDiagnostics = Clock::now();
    UpdateTitle(0);
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(RenderScene); glutReshapeFunc(Resize); glutKeyboardFunc(KeyInput); glutCloseFunc(Close);
    glutTimerFunc(16, Update, 0);
    glutMainLoop();
    gPlayer = nullptr; gRenderer.reset();
    return 0;
}
