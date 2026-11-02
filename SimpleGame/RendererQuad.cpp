#include "stdafx.h"

#include "Renderer.h"

void Renderer::DrawSolidQuad(const world::ScreenPoint (&corners)[4],
    float r, float g, float b, float a)
{
    const unsigned int indices[] = { 0, 1, 2, 0, 2, 3 };
    float vertices[18] = {};
    for (int vertex = 0; vertex < 6; ++vertex)
    {
        const world::ScreenPoint point = corners[indices[vertex]];
        vertices[vertex * 3] = point.x * 2.0f / m_WindowSizeX;
        vertices[vertex * 3 + 1] = point.y * 2.0f / m_WindowSizeY;
    }

    if (m_VBOQuad == 0)
        glGenBuffers(1, &m_VBOQuad);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBOQuad);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STREAM_DRAW);

    glUseProgram(m_SolidRectShader);
    glUniform1i(glGetUniformLocation(m_SolidRectShader, "u_VertexColor"), 0);
    glUniform4f(glGetUniformLocation(m_SolidRectShader, "u_Trans"),
        0.0f, 0.0f, 0.0f, 1.0f);
    glUniform4f(glGetUniformLocation(m_SolidRectShader, "u_Color"), r, g, b, a);

    const GLint position = glGetAttribLocation(m_SolidRectShader, "a_Position");
    glEnableVertexAttribArray(position);
    glVertexAttribPointer(position, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    ++m_DrawCalls;
    glDisableVertexAttribArray(position);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Renderer::DrawColoredTriangles(const std::vector<ColoredVertex>& vertices)
{
    if (vertices.empty()) return;
    if (m_VBOQuad == 0) glGenBuffers(1, &m_VBOQuad);
    glUseProgram(m_SolidRectShader);
    glUniform4f(glGetUniformLocation(m_SolidRectShader, "u_Trans"), 0, 0, 0, 1);
    glUniform1i(glGetUniformLocation(m_SolidRectShader, "u_VertexColor"), 1);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBOQuad);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(ColoredVertex), vertices.data(), GL_STREAM_DRAW);
    const GLint position = glGetAttribLocation(m_SolidRectShader, "a_Position");
    const GLint color = glGetAttribLocation(m_SolidRectShader, "a_Color");
    glEnableVertexAttribArray(position); glEnableVertexAttribArray(color);
    glVertexAttribPointer(position, 3, GL_FLOAT, GL_FALSE, sizeof(ColoredVertex), nullptr);
    glVertexAttribPointer(color, 3, GL_FLOAT, GL_FALSE, sizeof(ColoredVertex), reinterpret_cast<void*>(3 * sizeof(float)));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    ++m_DrawCalls;
    glDisableVertexAttribArray(position); glDisableVertexAttribArray(color);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glUniform1i(glGetUniformLocation(m_SolidRectShader, "u_VertexColor"), 0);
}
