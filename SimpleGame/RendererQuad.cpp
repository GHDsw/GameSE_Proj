#include "stdafx.h"

#include "Renderer.h"

void Renderer::DrawSolidQuad(const world::ScreenPoint (&corners)[4],
    float r, float g, float b, float a, const float* depths, const float* lights)
{
    const unsigned int indices[] = { 0, 1, 2, 0, 2, 3 };
    float vertices[24] = {};
    for (int vertex = 0; vertex < 6; ++vertex)
    {
        const world::ScreenPoint point = corners[indices[vertex]];
        vertices[vertex * 4] = point.x * 2.0f / m_WindowSizeX;
        vertices[vertex * 4 + 1] = point.y * 2.0f / m_WindowSizeY;
        vertices[vertex * 4 + 2] = depths ? depths[indices[vertex]] : 0.0f;
        vertices[vertex * 4 + 3] = lights ? lights[indices[vertex]] : 1.0f;
    }

    if (m_VBOQuad == 0)
        glGenBuffers(1, &m_VBOQuad);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBOQuad);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STREAM_DRAW);

    glUseProgram(m_SolidRectShader);
    glUniform1i(glGetUniformLocation(m_SolidRectShader, "u_VertexLighting"), lights ? 1 : 0);
    glUniform4f(glGetUniformLocation(m_SolidRectShader, "u_Trans"),
        0.0f, 0.0f, 0.0f, 1.0f);
    glUniform4f(glGetUniformLocation(m_SolidRectShader, "u_Color"), r, g, b, a);

    const GLint position = glGetAttribLocation(m_SolidRectShader, "a_Position");
    glEnableVertexAttribArray(position);
    glVertexAttribPointer(position, 3, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    const GLint light = glGetAttribLocation(m_SolidRectShader, "a_Light");
    glEnableVertexAttribArray(light);
    glVertexAttribPointer(light, 1, GL_FLOAT, GL_FALSE, 4 * sizeof(float), reinterpret_cast<void*>(3 * sizeof(float)));
    glDrawArrays(GL_TRIANGLES, 0, 6);
    ++m_FrameQuadDrawCalls;
    glDisableVertexAttribArray(position);
    glDisableVertexAttribArray(light);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
