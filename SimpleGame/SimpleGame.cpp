/* Original template copyright 2022 Lee Taek Hee (Tech University of Korea).
   Original template distributed under the What The Hell License. */
#include "stdafx.h"
#include <windows.h>
#include "Dependencies/glew.h"
#include "Dependencies/freeglut.h"
#include "Renderer.h"
#include "TutorialGame.h"
#include "ProceduralWorld.h"
#include <cstdio>
#pragma comment(lib,"opengl32.lib")
#pragma comment(lib,"gdi32.lib")

namespace Tutorial { Renderer* renderer=nullptr; }
void CloseGame() {
    Tutorial::SaveWorld();
    delete Tutorial::renderer;
    Tutorial::renderer=nullptr;
}
int main(int argc,char** argv) {
    glutInit(&argc,argv);
    // 3.0 compatibility: existing fixed-function geometry plus GLSL/FBO post passes.
    glutInitContextVersion(3,0);
    glutInitDisplayMode(GLUT_RGBA|GLUT_DOUBLE|GLUT_DEPTH);
    glutInitWindowSize(1280,800);
    if(glutCreateWindow("District 09")<=0) return 1;
    SetWindowTextW(WindowFromDC(wglGetCurrentDC()),L"제9구역 - 첫 회수");
    GLenum status=glewInit();
    if(status!=GLEW_OK || !GLEW_VERSION_3_0) {
        MessageBoxW(nullptr,L"OpenGL 3.0 이상을 지원하는 그래픽 드라이버가 필요합니다.",L"그래픽 초기화 오류",MB_OK|MB_ICONERROR);
        glutDestroyWindow(glutGetWindow()); return 1;
    }
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE,GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glutIgnoreKeyRepeat(1);
    Tutorial::renderer=new Renderer(1280,800);
    if(!Tutorial::renderer->IsInitialized()) {
        MessageBoxW(nullptr,L"한글 표시용 그래픽 리소스를 생성하지 못했습니다.",L"초기화 오류",MB_OK|MB_ICONERROR);
        CloseGame(); glutDestroyWindow(glutGetWindow()); return 1;
    }
    Tutorial::BuildLevel(); Tutorial::Reset();
    glutDisplayFunc(Tutorial::Render); glutReshapeFunc(Tutorial::Reshape);
    glutKeyboardFunc(Tutorial::KeyDown); glutKeyboardUpFunc(Tutorial::KeyUp);
    glutEntryFunc(Tutorial::Entry); glutCloseFunc(CloseGame);
    glutTimerFunc(16,Tutorial::Update,0);
    glutMainLoop();
    return 0;
}
