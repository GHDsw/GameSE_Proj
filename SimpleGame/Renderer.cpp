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

Renderer::Renderer(int width, int height)
{
    Resize(width, height);
    program_ = CreateProgram();
    if (!program_) return;
    glGenBuffers(1, &buffer_);
    vertices_.reserve(24000);
    initialized_ = buffer_ != 0;
}

Renderer::~Renderer()
{
    if (!wglGetCurrentContext()) return;
    if (buffer_) glDeleteBuffers(1, &buffer_);
    if (program_) glDeleteProgram(program_);
}

void Renderer::Resize(int width, int height)
{
    width_ = (std::max)(1, width); height_ = (std::max)(1, height);
    glViewport(0, 0, width_, height_);
}
void Renderer::BeginFrame() { vertices_.clear(); drawCalls_ = 0; }

void Renderer::EndFrame()
{
    if (!initialized_ || vertices_.empty()) return;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    glBufferData(GL_ARRAY_BUFFER, vertices_.size() * sizeof(Vertex), vertices_.data(), GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, r)));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices_.size()));
    ++drawCalls_;
    glDisableVertexAttribArray(0); glDisableVertexAttribArray(1);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
