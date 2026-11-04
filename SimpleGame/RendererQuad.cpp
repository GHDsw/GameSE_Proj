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
    glUniform2f(glGetUniformLocation(m_SolidRectShader, "u_DepthTransform"), 1, 0);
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
    glUniform2f(glGetUniformLocation(m_SolidRectShader, "u_DepthTransform"), 1, 0);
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

GLuint Renderer::UploadTerrainMesh(const std::vector<ColoredVertex>& vertices)
{
    GLuint buffer = 0;
    glGenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(ColoredVertex), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return buffer;
}

void Renderer::DrawTerrainMesh(GLuint buffer, const std::vector<GLint>& starts, const std::vector<GLsizei>& counts,
    float translateX, float translateY, float scale, float depthScale, float depthOffset)
{
    if (!buffer || starts.empty()) return;
    glUseProgram(m_SolidRectShader);
    glUniform4f(glGetUniformLocation(m_SolidRectShader, "u_Trans"), translateX, translateY, 0, scale);
    glUniform2f(glGetUniformLocation(m_SolidRectShader, "u_DepthTransform"), depthScale, depthOffset);
    glUniform1i(glGetUniformLocation(m_SolidRectShader, "u_VertexColor"), 1);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    const GLint position = glGetAttribLocation(m_SolidRectShader, "a_Position");
    const GLint color = glGetAttribLocation(m_SolidRectShader, "a_Color");
    glEnableVertexAttribArray(position); glEnableVertexAttribArray(color);
    glVertexAttribPointer(position, 3, GL_FLOAT, GL_FALSE, sizeof(ColoredVertex), nullptr);
    glVertexAttribPointer(color, 3, GL_FLOAT, GL_FALSE, sizeof(ColoredVertex), reinterpret_cast<void*>(3 * sizeof(float)));
    glMultiDrawArrays(GL_TRIANGLES, starts.data(), counts.data(), static_cast<GLsizei>(starts.size()));
    // Count each submitted range, rather than calling a multi-draw one draw.
    m_DrawCalls += static_cast<unsigned int>(starts.size());
    glDisableVertexAttribArray(position); glDisableVertexAttribArray(color);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glUniform1i(glGetUniformLocation(m_SolidRectShader, "u_VertexColor"), 0);
}
