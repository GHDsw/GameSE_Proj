#pragma once

#include <string>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <vector>

#include "Dependencies\glew.h"
#include "World/ViewProjection.h"

struct ColoredVertex
{
    float x, y, z;
    float r, g, b;
};

class Renderer
{
public:
	Renderer(int windowSizeX, int windowSizeY);
	~Renderer();

	bool IsInitialized();
	void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);
	void DrawSolidQuad(const world::ScreenPoint (&corners)[4],
		float r, float g, float b, float a);
    void DrawColoredTriangles(const std::vector<ColoredVertex>& vertices);
    GLuint UploadTerrainMesh(const std::vector<ColoredVertex>& vertices);
    void DrawTerrainMesh(GLuint buffer, const std::vector<GLint>& starts, const std::vector<GLsizei>& counts,
        float translateX, float translateY, float scale, float depthScale, float depthOffset);
    void BeginFrame() { m_DrawCalls = 0; }
    unsigned int DrawCalls() const { return m_DrawCalls; }

private:
	void Initialize(int windowSizeX, int windowSizeY);
	bool ReadFile(char* filename, std::string *target);
	void AddShader(GLuint ShaderProgram, const char* pShaderText, GLenum ShaderType);
	GLuint CompileShaders(char* filenameVS, char* filenameFS);
	void CreateVertexBufferObjects();
	void GetGLPosition(float x, float y, float *newX, float *newY);

	bool m_Initialized = false;
    unsigned int m_DrawCalls = 0;
	
	unsigned int m_WindowSizeX = 0;
	unsigned int m_WindowSizeY = 0;

	GLuint m_VBORect = 0;
	GLuint m_VBOQuad = 0;
	GLuint m_SolidRectShader = 0;
};

