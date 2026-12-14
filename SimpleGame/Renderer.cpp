#include "stdafx.h"
#include "Renderer.h"

#include <Windows.h>
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>

namespace
{
std::string ReadShader(const char* name)
{
    // Support both Visual Studio's working directory and direct exe launches.
    wchar_t executable[MAX_PATH]{};
    GetModuleFileNameW(nullptr, executable, MAX_PATH);
    const auto executableDirectory = std::filesystem::path(executable).parent_path();
    for (const auto& directory : { std::filesystem::path("Shaders"), executableDirectory / "Shaders" })
    {
        std::ifstream stream(directory / name, std::ios::binary);
        if (!stream) continue;
        std::string source((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        if (source.compare(0, 3, "\xEF\xBB\xBF") == 0) source.erase(0, 3);
        return source;
    }
    std::cerr << "Shader file not found: " << name << '\n';
    return {};
}
}

GLuint Renderer::CompileShader(const char* source, GLenum type)
{
    const GLuint shader = glCreateShader(type);
    if (!shader) return 0;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint success = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (success == GL_TRUE) return shader;
    char log[2048]{};
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    std::cerr << "Shader compilation failed: " << log << '\n';
    glDeleteShader(shader);
    return 0;
}

GLuint Renderer::CreateProgram()
{
    const auto vertexSource = ReadShader("SolidRect.vs");
    const auto fragmentSource = ReadShader("SolidRect.fs");
    if (vertexSource.empty() || fragmentSource.empty()) return 0;
    const GLuint vertex = CompileShader(vertexSource.c_str(), GL_VERTEX_SHADER);
    const GLuint fragment = CompileShader(fragmentSource.c_str(), GL_FRAGMENT_SHADER);
    if (!vertex || !fragment)
    {
        if (vertex) glDeleteShader(vertex);
        if (fragment) glDeleteShader(fragment);
        return 0;
    }
    const GLuint program = glCreateProgram();
    if (program)
    {
        glAttachShader(program, vertex); glAttachShader(program, fragment);
        glLinkProgram(program);
    }
    glDeleteShader(vertex); glDeleteShader(fragment);
    if (!program) return 0;
    GLint success = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (success == GL_TRUE) return program;
    char log[2048]{};
    glGetProgramInfoLog(program, sizeof(log), nullptr, log);
    std::cerr << "Shader linking failed: " << log << '\n';
    glDeleteProgram(program);
    return 0;
}

namespace
{
float GroundRandom(int x, int y, unsigned seed)
{
    unsigned bits = static_cast<unsigned>(x) * 0x9e3779b9u + static_cast<unsigned>(y) * 0x85ebca6bu + seed;
    bits = (bits ^ (bits >> 16)) * 0x7feb352du;
    bits = (bits ^ (bits >> 15)) * 0x846ca68bu;
    return static_cast<float>((bits ^ (bits >> 16)) & 0xffffu) / 65535.0f;
}

float GroundNoise(float x, float y, int period, unsigned seed)
{
    const float px = x * period, py = y * period;
    const int ix = static_cast<int>(px), iy = static_cast<int>(py);
    const auto fade = [](float t) { return t * t * (3 - 2 * t); };
    const float u = fade(px - ix), v = fade(py - iy);
    const auto sample = [&](int dx, int dy) { return GroundRandom((ix + dx) % period, (iy + dy) % period, seed); };
    return std::lerp(std::lerp(sample(0, 0), sample(1, 0), u), std::lerp(sample(0, 1), sample(1, 1), u), v);
}

float Flagstone(float x, float y, float grain)
{
    constexpr int columns = 12, rows = 16;
    const float row = y * rows, column = x * columns + (static_cast<int>(row) % 2) * 0.5f;
    const float columnOffset = column - std::floor(column), rowOffset = row - std::floor(row);
    const float edge = (std::min)({columnOffset, 1 - columnOffset, rowOffset, 1 - rowOffset});
    const float joint = std::clamp((edge + (grain - 0.5f) * 0.05f) * 27.0f, 0.0f, 1.0f);
    const float slab = GroundRandom(static_cast<int>(column) % columns, static_cast<int>(row), 607u);
    return std::lerp(0.21f, 0.42f + 0.33f * slab + 0.19f * grain, joint);
}

GLuint CreateGroundTexture()
{
    constexpr int size = 256;
    std::vector<std::uint8_t> pixels(size * size * 4);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            const float u = (x + 0.5f) / size, v = (y + 0.5f) / size;
            const float grain = GroundRandom(x, y, 8191u);
            const float leaf = GroundNoise(u, v, 17, 557u);
            const float shortGrass = 0.46f * leaf + 0.36f * GroundNoise(u, v, 47, 911u) + 0.18f * grain;
            const float earth = 0.58f * GroundNoise(u, v, 7, 41u) + 0.28f * GroundNoise(u, v, 29, 83u) + 0.14f * grain;
            constexpr float tau = 6.2831853f;
            const float stratum = 0.5f + 0.5f * std::sin(tau * (14 * v + GroundNoise(u, v, 6, 375u) * 0.55f));
            const float rock = 0.45f * earth + 0.35f * stratum + 0.2f * leaf;
            const auto offset = (y * size + x) * 4;
            // Each channel is a separate grayscale material used with the plot's palette.
            pixels[offset] = static_cast<std::uint8_t>(shortGrass * 255);
            pixels[offset + 1] = static_cast<std::uint8_t>(earth * 255);
            pixels[offset + 2] = static_cast<std::uint8_t>(Flagstone(u, v, grain) * 255);
            pixels[offset + 3] = static_cast<std::uint8_t>(rock * 255);
        }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}
}

Renderer::Renderer(int width, int height)
{
    Resize(width, height);
    program_ = CreateProgram();
    if (!program_) return;
    retainedLocation_ = glGetUniformLocation(program_, "u_Retained");
    viewLocation_ = glGetUniformLocation(program_, "u_View");
    depthLocation_ = glGetUniformLocation(program_, "u_Depth");
    fadePassLocation_ = glGetUniformLocation(program_, "u_FadePass");
    fadeLocation_ = glGetUniformLocation(program_, "u_Fade");
    fadeCenterLocation_ = glGetUniformLocation(program_, "u_FadeCenter");
    groundOriginLocation_ = glGetUniformLocation(program_, "u_GroundOrigin");
    glUseProgram(program_);
    glUniform1i(glGetUniformLocation(program_, "u_GroundTexture"), 0);
    groundTexture_ = CreateGroundTexture();
    glGenBuffers(1, &buffer_);
    glGenVertexArrays(1, &vertexArray_);
    vertices_.reserve(24000);
    initialized_ = buffer_ != 0 && vertexArray_ != 0;
}

Renderer::~Renderer()
{
    if (!wglGetCurrentContext()) return;
    if (buffer_) glDeleteBuffers(1, &buffer_);
    if (vertexArray_) glDeleteVertexArrays(1, &vertexArray_);
    if (groundTexture_) glDeleteTextures(1, &groundTexture_);
    if (program_) glDeleteProgram(program_);
}

void Renderer::Resize(int width, int height)
{
    width_ = (std::max)(1, width); height_ = (std::max)(1, height);
    glViewport(0, 0, width_, height_);
}
Renderer::RetainedSurface::~RetainedSurface()
{
    if (buffer && wglGetCurrentContext()) glDeleteBuffers(1, &buffer);
}
void Renderer::BeginFrame()
{
    glBindVertexArray(vertexArray_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, groundTexture_);
    vertices_.clear(); drawCalls_ = 0; quadCount_ = 0; terrainUploadBytes_ = 0;
    occluders_.clear();
    actorOccluders_.vertices.clear();
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE); glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}
void Renderer::BindVertices(GLuint buffer)
{
    glUseProgram(program_); glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, r)));
    glVertexAttribIPointer(2, 1, GL_INT, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, ground)));
}
void Renderer::FlushDynamic()
{
    if (!initialized_ || vertices_.empty()) return;
    BindVertices(buffer_); glUniform1i(retainedLocation_, 0);
    glBufferData(GL_ARRAY_BUFFER, vertices_.size() * sizeof(Vertex), vertices_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size())); ++drawCalls_;
    vertices_.clear();
}
void Renderer::EndFrame()
{
    FlushDynamic();
    DrawDeferredOccluders();
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

void Renderer::SetSurfaceTransform(SurfaceTransform transform)
{
    glUniform1i(retainedLocation_, 1);
    glUniform4f(viewLocation_, transform.scaleX, transform.scaleY, transform.offsetX, transform.offsetY);
    glUniform2f(depthLocation_, transform.depthScale, transform.depthOffset);
    glUniform2f(groundOriginLocation_, transform.materialOriginX, transform.materialOriginZ);
}

void Renderer::SetTerrainFade(const TerrainFade& fade)
{
    glUniform2f(fadeCenterLocation_, width_ * 0.5f, height_ * 0.5f + 12);
    glUniform4f(fadeLocation_, fade.depth, fade.innerRadius, fade.outerRadius, fade.opacity);
}

void Renderer::DrawRanges(const std::vector<GLint>& starts, const std::vector<GLsizei>& counts)
{
    glMultiDrawArrays(GL_TRIANGLES, starts.data(), counts.data(), static_cast<GLsizei>(starts.size()));
    ++drawCalls_;
    for (const auto count : counts) quadCount_ += count / 6;
}

void Renderer::DrawDeferredOccluders()
{
    if (occluders_.empty()) return;
    if (!actorOccluders_.vertices.empty())
    {
        actorOccluders_.uploadedVertices = 0;
        UploadSurface(actorOccluders_, false);
    }
    const auto draw = [&]
    {
        for (const auto& batch : occluders_)
        {
            BindVertices(batch.buffer ? batch.buffer : actorOccluders_.buffer);
            SetSurfaceTransform(batch.transform);
            DrawRanges(batch.starts, batch.counts);
        }
    };
    glUseProgram(program_);
    glUniform1i(fadePassLocation_, 3);
    // Resolve one frontmost layer across all terrain and building meshes.
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    draw();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthFunc(GL_EQUAL);
    glDepthMask(GL_FALSE);
    draw();
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glUniform1i(fadePassLocation_, 0);
    occluders_.clear();
}

void Renderer::DeferOccluders(RetainedSurface& surface, std::vector<GLint> starts,
    std::vector<GLsizei> counts, SurfaceTransform transform)
{
    if (!initialized_ || starts.empty() || starts.size() != counts.size()) return;
    UploadSurface(surface);
    occluders_.push_back({surface.buffer, std::move(starts), std::move(counts), transform});
}

void Renderer::DeferActorOccluder(const std::vector<SurfaceVertex>& vertices, SurfaceTransform transform)
{
    if (!initialized_ || vertices.empty()) return;
    const auto first = static_cast<GLint>(actorOccluders_.vertices.size());
    actorOccluders_.vertices.insert(actorOccluders_.vertices.end(), vertices.begin(), vertices.end());
    occluders_.push_back({0, {first}, {static_cast<GLsizei>(vertices.size())}, transform});
}

void Renderer::UploadSurface(RetainedSurface& surface, bool terrain)
{
    static_assert(sizeof(SurfaceVertex) == sizeof(Vertex), "Retained vertex layout must match the shader");
    if (!surface.buffer) glGenBuffers(1, &surface.buffer);
    BindVertices(surface.buffer);
    const auto size = surface.vertices.size();
    if (size > surface.capacity)
    {
        surface.capacity = (std::max)(size, (std::max)(std::size_t{4096}, surface.capacity * 2));
        glBufferData(GL_ARRAY_BUFFER, surface.capacity * sizeof(SurfaceVertex), nullptr, GL_STATIC_DRAW);
        surface.uploadedVertices = 0;
    }
    if (size > surface.uploadedVertices)
    {
        const auto count = size - surface.uploadedVertices;
        glBufferSubData(GL_ARRAY_BUFFER, surface.uploadedVertices * sizeof(SurfaceVertex),
            count * sizeof(SurfaceVertex), surface.vertices.data() + surface.uploadedVertices);
        if (terrain) terrainUploadBytes_ += count * sizeof(SurfaceVertex);
        surface.uploadedVertices = size;
    }
}

void Renderer::DrawRetainedSurface(RetainedSurface& surface, const std::vector<GLint>& starts,
    const std::vector<GLsizei>& counts, SurfaceTransform transform, bool transparent, const TerrainFade* fade)
{
    if (!initialized_ || starts.empty() || starts.size() != counts.size()) return;
    FlushDynamic();
    UploadSurface(surface);
    SetSurfaceTransform(transform);
    const auto draw = [&] { DrawRanges(starts, counts); };
    if (fade)
    {
        const float x = width_ * 0.5f, y = height_ * 0.5f + 12;
        SetTerrainFade(*fade);
        glUniform1i(fadePassLocation_, 1);
        draw();

        // Pick the nearest cut-out fragment before blending so overlapping
        // slopes do not stack up and become opaque again.
        const int radius = static_cast<int>(fade->outerRadius) + 1;
        glEnable(GL_SCISSOR_TEST);
        glScissor(static_cast<int>(x) - radius, static_cast<int>(y) - radius, 2 * radius + 1, 2 * radius + 1);
        glUniform1i(fadePassLocation_, 2);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        draw();
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthFunc(GL_EQUAL);
        glDepthMask(GL_FALSE);
        draw();
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_SCISSOR_TEST);
        glUniform1i(fadePassLocation_, 0);
        return;
    }
    glDepthMask(transparent ? GL_FALSE : GL_TRUE);
    draw();
    glDepthMask(GL_TRUE);
}
