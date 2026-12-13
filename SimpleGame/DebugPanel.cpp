#include "DebugPanel.h"

#include <Windows.h>
#include "Dependencies/glew.h"

#include <algorithm>
#include <stdexcept>

namespace
{
constexpr int margin = 12;
constexpr char vertexSource[] = R"(#version 330 core
uniform vec4 bounds;
out vec2 uv;
void main()
{
    uv = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    gl_Position = vec4(mix(bounds.xy, bounds.zw, uv), 0.0, 1.0);
}
)";
constexpr char fragmentSource[] = R"(#version 330 core
uniform sampler2D panel;
in vec2 uv;
out vec4 color;
void main()
{
    color = vec4(texture(panel, uv).rgb, 0.96);
}
)";

GLuint Compile(GLenum type, const char* source)
{
    const auto shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ready = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ready);
    if (ready) return shader;
    glDeleteShader(shader);
    throw std::runtime_error("debug panel shader compilation failed");
}

HFONT PanelFont(int height, int weight)
{
    return CreateFontW(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE, HANGEUL_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
}
}

struct DebugPanel::Impl
{
    HDC dc = CreateCompatibleDC(nullptr);
    HFONT heading = PanelFont(18, FW_SEMIBOLD);
    HFONT body = PanelFont(15, FW_NORMAL);
    GLuint program = 0, texture = 0, vao = 0;
    GLint bounds = -1;
    int width = 0, height = 0;
    DebugPanelData previous;

    ~Impl()
    {
        if (wglGetCurrentContext())
        {
            glDeleteTextures(1, &texture);
            glDeleteVertexArrays(1, &vao);
            if (program) glDeleteProgram(program);
        }
        if (heading) DeleteObject(heading);
        if (body) DeleteObject(body);
        if (dc) DeleteDC(dc);
    }

    void Initialize()
    {
        if (!dc || !heading || !body) throw std::runtime_error("debug panel font initialization failed");
        const auto vs = Compile(GL_VERTEX_SHADER, vertexSource);
        GLuint fs = 0;
        try { fs = Compile(GL_FRAGMENT_SHADER, fragmentSource); }
        catch (...) { glDeleteShader(vs); throw; }
        program = glCreateProgram();
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glLinkProgram(program);
        glDeleteShader(vs);
        glDeleteShader(fs);
        GLint ready = GL_FALSE;
        glGetProgramiv(program, GL_LINK_STATUS, &ready);
        if (!ready) throw std::runtime_error("debug panel shader link failed");
        bounds = glGetUniformLocation(program, "bounds");
        glGenVertexArrays(1, &vao);
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    bool Refresh(const DebugPanelData& data, int panelWidth, int panelHeight)
    {
        if (width == panelWidth && height == panelHeight && previous.heading == data.heading
            && previous.rows == data.rows && previous.controls == data.controls && previous.feedback == data.feedback
            && previous.selectedRow == data.selectedRow)
            return true;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = panelWidth;
        info.bmiHeader.biHeight = -panelHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* pixels = nullptr;
        const auto bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!bitmap) return false;
        const auto oldBitmap = SelectObject(dc, bitmap);
        const auto oldFont = SelectObject(dc, heading);
        const auto fill = [&](RECT rect, COLORREF color)
        {
            SetDCBrushColor(dc, color);
            FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        };
        const auto line = [&](const std::wstring& text, int y, int lineHeight, COLORREF color)
        {
            RECT area{13, y, panelWidth - 12, y + lineHeight};
            SetTextColor(dc, color);
            DrawTextW(dc, text.c_str(), -1, &area, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        };
        fill({0, 0, panelWidth, panelHeight}, RGB(21, 29, 35));
        fill({0, 0, panelWidth, 34}, RGB(31, 43, 50));
        fill({0, 0, 3, 34}, RGB(108, 205, 182));
        SetBkMode(dc, TRANSPARENT);
        line(data.heading, 0, 34, RGB(219, 245, 239));
        SelectObject(dc, body);
        int y = 40;
        const auto visibleRows = static_cast<std::size_t>((std::max)(1, (panelHeight - 67) / 22));
        const auto first = data.selectedRow && *data.selectedRow >= visibleRows ? *data.selectedRow + 1 - visibleRows : 0;
        for (auto i = first; i < data.rows.size(); ++i)
        {
            if (y + 22 > panelHeight - 27) break;
            if (data.selectedRow == i) fill({8, y, panelWidth - 8, y + 22}, RGB(48, 76, 76));
            line(data.rows[i], y, 22, RGB(230, 237, 241));
            y += 22;
        }
        if (!data.feedback.empty() && y + 28 <= panelHeight - 27)
        {
            fill({12, y + 3, panelWidth - 12, y + 4}, RGB(63, 83, 86));
            y += 8;
            for (const auto& row : data.feedback)
            {
                if (y + 22 > panelHeight - 27) break;
                line(row, y, 22, RGB(239, 207, 149));
                y += 22;
            }
        }
        line(data.controls, panelHeight - 27, 25, RGB(164, 188, 204));
        GdiFlush();
        glBindTexture(GL_TEXTURE_2D, texture);
        if (width == panelWidth && height == panelHeight)
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, panelWidth, panelHeight, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
        else
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, panelWidth, panelHeight, 0, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
        SelectObject(dc, oldFont);
        SelectObject(dc, oldBitmap);
        DeleteObject(bitmap);
        width = panelWidth;
        height = panelHeight;
        previous = data;
        return true;
    }
};

DebugPanel::DebugPanel() : impl_(std::make_unique<Impl>()) { impl_->Initialize(); }
DebugPanel::~DebugPanel() = default;

bool DebugPanel::Contains(int x, int y) const
{
    return x >= margin && x < margin + impl_->width && y >= margin && y < margin + impl_->height;
}

void DebugPanel::Draw(const DebugPanelData& data, int screenWidth, int screenHeight)
{
    if (data.heading.empty() || screenWidth < 180 || screenHeight < 125) return;
    const int width = (std::min)(420, screenWidth - margin * 2);
    const int contentHeight = 68 + 22 * static_cast<int>(data.rows.size() + data.feedback.size())
        + (data.feedback.empty() ? 0 : 8);
    const int height = (std::min)(contentHeight, screenHeight - margin * 2);
    if (!impl_->Refresh(data, width, height)) return;
    const float left = -1 + 2.0f * margin / screenWidth;
    const float top = 1 - 2.0f * margin / screenHeight;
    glDisable(GL_DEPTH_TEST);
    glUseProgram(impl_->program);
    glBindTexture(GL_TEXTURE_2D, impl_->texture);
    glBindVertexArray(impl_->vao);
    glUniform4f(impl_->bounds, left, top, left + 2.0f * width / screenWidth, top - 2.0f * height / screenHeight);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glEnable(GL_DEPTH_TEST);
}
