#pragma once

#include <cstdint>
#include <string>
#include <cstdlib>
#include <fstream>
#include <iostream>

#include "Dependencies\glew.h"
#include "World/ViewProjection.h"

class Renderer
{
public:
	Renderer(int windowSizeX, int windowSizeY);
	~Renderer();

	bool IsInitialized();
	void BeginFrame();
	std::uint64_t FrameDrawCallCount() const;
	std::uint64_t FrameRectDrawCallCount() const;
	std::uint64_t FrameQuadDrawCallCount() const;
	void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);
	void DrawSolidQuad(const world::ScreenPoint (&corners)[4],
		float r, float g, float b, float a, const float* depths = nullptr, const float* lights = nullptr);

private:
	void Initialize(int windowSizeX, int windowSizeY);
	bool ReadFile(char* filename, std::string *target);
	void AddShader(GLuint ShaderProgram, const char* pShaderText, GLenum ShaderType);
	GLuint CompileShaders(char* filenameVS, char* filenameFS);
	void CreateVertexBufferObjects();
	void GetGLPosition(float x, float y, float *newX, float *newY);

	bool m_Initialized = false;
	
	unsigned int m_WindowSizeX = 0;
	unsigned int m_WindowSizeY = 0;

	GLuint m_VBORect = 0;
	GLuint m_VBOQuad = 0;
	GLuint m_SolidRectShader = 0;
	std::uint64_t m_FrameRectDrawCalls = 0;
	std::uint64_t m_FrameQuadDrawCalls = 0;
};

