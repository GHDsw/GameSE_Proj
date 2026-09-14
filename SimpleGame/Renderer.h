#pragma once
#include "Dependencies/glew.h"
#include <string>
#include <map>

// Owns the scene render target, bloom passes and the Unicode text textures.
// Must be destroyed while the window's GL context is still current.
class Renderer {
public:
    Renderer(int width,int height);
    ~Renderer();
    Renderer(const Renderer&)=delete;
    Renderer& operator=(const Renderer&)=delete;
    bool IsInitialized() const { return initialized_; }
    void Resize(int width,int height);
    void BeginScene();
    void Composite();
    void DrawText(float x,float baseline,const std::wstring& text,float r,float g,float b,int size=22);
    void DrawWorldText(float x,float y,float z,const std::wstring& text,float r,float g,float b);
    void DrawSolidRect(float x,float y,float z,float size,float r,float g,float b,float a);
    bool PostEnabled() const { return postEnabled_; }
    void TogglePost() { postEnabled_=!postEnabled_; }
private:
    struct TextImage { GLuint texture=0; int width=0,height=0; };
    TextImage MakeText(const std::wstring& text,int size);
    void ReleaseTargets();
    GLuint CreateProgram(const char* fragment);
    void Quad();
    bool initialized_=false,postReady_=false,postEnabled_=true;
    int width_=1,height_=1,bloomW_=1,bloomH_=1;
    GLuint sceneFbo_=0,sceneColor_=0,depth_=0;
    GLuint bloomFbo_[2]={},bloomColor_[2]={};
    GLuint bloomProgram_=0,composeProgram_=0;
    void* fontDC_=nullptr;
    std::map<std::wstring,TextImage> textCache_;
};
