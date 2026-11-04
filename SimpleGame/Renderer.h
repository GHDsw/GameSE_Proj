#pragma once

#include <cstdint>
#include <array>
#include <vector>
#include "Dependencies/glew.h"
#include "World/ViewProjection.h"

class Renderer
{
public:
    struct SurfaceVertex { world::ScreenPoint point; float depth, r, g, b, a; };
    Renderer(int width, int height);
    ~Renderer();
    bool IsInitialized() const { return initialized_; }
    void Resize(int width, int height);
    void BeginFrame();
    void EndFrame();
    std::uint64_t FrameDrawCallCount() const { return drawCalls_; }
    std::size_t FrameQuadCount() const { return vertices_.size() / 6; }
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);
    void DrawSolidQuad(const world::ScreenPoint (&corners)[4], float r, float g, float b, float a);
    void DrawSurfaceQuad(const std::array<SurfaceVertex, 4>& corners);

private:
    struct Vertex { float x, y, z, r, g, b, a; };
    static GLuint CompileShader(const char* source, GLenum type);
    static GLuint CreateProgram();
    std::vector<Vertex> vertices_;
    GLuint buffer_ = 0, program_ = 0;
    int width_ = 800, height_ = 800;
    std::uint64_t drawCalls_ = 0;
    bool initialized_ = false;
};
