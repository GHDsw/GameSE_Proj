#pragma once

#include <cstdint>
#include <array>
#include <vector>
#include "Dependencies/glew.h"
#include "World/ViewProjection.h"
#include "World/TerrainCacheMath.h"

class Renderer
{
public:
    enum class GroundMaterial { Solid, Meadow, Scrub, Earth, Paving, RockAlongX, RockAlongZ, Trail, TrailAlongX, TrailAlongZ };
    struct SurfaceVertex { world::ScreenPoint point; float depth, r, g, b, a; GroundMaterial ground = GroundMaterial::Solid; };
    struct RetainedSurface
    {
        std::vector<SurfaceVertex> vertices;
        GLuint buffer = 0;
        std::size_t uploadedVertices = 0, capacity = 0;
        RetainedSurface() = default;
        ~RetainedSurface();
        RetainedSurface(const RetainedSurface&) = delete;
        RetainedSurface& operator=(const RetainedSurface&) = delete;
    };
    using SurfaceTransform = world::TerrainViewTransform;
    struct TerrainFade
    {
        float depth, innerRadius, outerRadius, opacity;
    };
    Renderer(int width, int height);
    ~Renderer();
    bool IsInitialized() const { return initialized_; }
    void Resize(int width, int height);
    void BeginFrame();
    void EndFrame();
    std::uint64_t FrameDrawCallCount() const { return drawCalls_; }
    std::size_t FrameQuadCount() const { return quadCount_; }
    std::size_t FrameTerrainUploadBytes() const { return terrainUploadBytes_; }
    void DrawRetainedSurface(RetainedSurface& surface, const std::vector<GLint>& starts,
        const std::vector<GLsizei>& counts, SurfaceTransform transform, bool transparent,
        const TerrainFade* fade = nullptr);
    void DeferOccluders(RetainedSurface& surface, std::vector<GLint> starts,
        std::vector<GLsizei> counts, SurfaceTransform transform);
    void DeferActorOccluder(const std::vector<SurfaceVertex>& vertices, SurfaceTransform transform);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);
    void DrawSolidQuad(const world::ScreenPoint (&corners)[4], float r, float g, float b, float a);
    void DrawSurfaceQuad(const std::array<SurfaceVertex, 4>& corners);
    void DrawSurfaceTriangles(const std::vector<SurfaceVertex>& triangles, SurfaceTransform transform);

private:
    struct OccluderBatch
    {
        GLuint buffer;
        std::vector<GLint> starts;
        std::vector<GLsizei> counts;
        SurfaceTransform transform;
    };
    struct Vertex { float x, y, z, r, g, b, a; GroundMaterial ground = GroundMaterial::Solid; };
    static GLuint CompileShader(const char* source, GLenum type);
    static GLuint CreateProgram();
    void FlushDynamic();
    void BindVertices(GLuint buffer);
    void UploadSurface(RetainedSurface& surface, bool terrain = true);
    void DrawDeferredOccluders();
    void SetSurfaceTransform(SurfaceTransform transform);
    void SetTerrainFade(const TerrainFade& fade);
    void DrawRanges(const std::vector<GLint>& starts, const std::vector<GLsizei>& counts);
    std::vector<Vertex> vertices_;
    std::vector<OccluderBatch> occluders_;
    RetainedSurface actorOccluders_;
    GLuint buffer_ = 0, program_ = 0, vertexArray_ = 0;
    GLuint groundTexture_ = 0;
    int width_ = 800, height_ = 800;
    std::uint64_t drawCalls_ = 0;
    std::size_t quadCount_ = 0, terrainUploadBytes_ = 0;
    GLint retainedLocation_ = -1, viewLocation_ = -1, depthLocation_ = -1;
    GLint fadePassLocation_ = -1, fadeLocation_ = -1, fadeCenterLocation_ = -1;
    GLint groundOriginLocation_ = -1;
    bool initialized_ = false;
};
