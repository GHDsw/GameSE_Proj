#include "TrainingText.h"

#include <Windows.h>
#include "../Dependencies/glew.h"

#include <array>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace wuxia::combat
{
namespace
{
struct Label
{
    GLuint texture = 0;
    int width = 0, height = 0, descent = 0;
};
}

struct TrainingText::Impl
{
    HDC dc = CreateCompatibleDC(nullptr);
    std::array<HFONT, 2> fonts{};
    std::array<std::map<std::wstring, Label, std::less<>>, 2> cache;
    static constexpr std::size_t CacheLimit = 256;

    ~Impl()
    {
        for (auto& labels : cache) Clear(labels);
        for (const auto font : fonts) if (font) DeleteObject(font);
        if (dc) DeleteDC(dc);
    }

    static void Clear(std::map<std::wstring, Label, std::less<>>& labels)
    {
        if (wglGetCurrentContext())
            for (const auto& entry : labels) glDeleteTextures(1, &entry.second.texture);
        labels.clear();
    }

    const Label& Get(std::wstring_view text, bool heading)
    {
        const std::size_t index = heading ? 1 : 0;
        auto& labels = cache[index];
        const auto existing = labels.find(text);
        if (existing != labels.end()) return existing->second;
        if (labels.size() >= CacheLimit) Clear(labels);
        return labels.emplace(std::wstring(text), Rasterize(text, fonts[index])).first->second;
    }

    Label Rasterize(std::wstring_view text, HFONT font)
    {
        const auto oldFont = SelectObject(dc, font);
        SIZE size{};
        TEXTMETRICW metrics{};
        const int count = static_cast<int>(text.size());
        GetTextExtentPoint32W(dc, text.data(), count, &size);
        GetTextMetricsW(dc, &metrics);
        if (size.cx <= 0 || size.cy <= 0) { SelectObject(dc, oldFont); return {}; }

        std::vector<unsigned char> alpha(static_cast<std::size_t>(size.cx) * size.cy);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = size.cx;
        info.bmiHeader.biHeight = -size.cy;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        const auto bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap) { SelectObject(dc, oldFont); return {}; }
        const auto oldBitmap = SelectObject(dc, bitmap);
        const RECT frame{0, 0, size.cx, size.cy};
        ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &frame, text.data(), count, nullptr);
        GdiFlush();
        const auto* bgra = static_cast<const unsigned char*>(bits);
        for (std::size_t i = 0; i < alpha.size(); ++i) alpha[i] = bgra[i * 4 + 1];
        SelectObject(dc, oldBitmap);
        DeleteObject(bitmap);
        SelectObject(dc, oldFont);

        Label label{0, size.cx, size.cy, metrics.tmDescent};
        glGenTextures(1, &label.texture);
        glBindTexture(GL_TEXTURE_2D, label.texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA8, label.width, label.height, 0, GL_ALPHA, GL_UNSIGNED_BYTE, alpha.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        return label;
    }
};

TrainingText::TrainingText() : impl_(std::make_unique<Impl>())
{
    if (!impl_->dc) throw std::runtime_error("텍스트 초기화 실패");
    SetTextColor(impl_->dc, RGB(255, 255, 255));
    SetBkColor(impl_->dc, RGB(0, 0, 0));
    SetTextAlign(impl_->dc, TA_LEFT | TA_TOP);
    const std::array<int, 2> sizes{13, 21};
    for (std::size_t i = 0; i < sizes.size(); ++i)
    {
        impl_->fonts[i] = CreateFontW(-sizes[i], 0, 0, 0, i == 0 ? FW_NORMAL : FW_SEMIBOLD,
            FALSE, FALSE, FALSE, HANGEUL_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, L"맑은 고딕");
        if (!impl_->fonts[i]) throw std::runtime_error("글꼴 초기화 실패");
    }
}

TrainingText::~TrainingText() = default;

float TrainingText::Width(std::wstring_view label, bool heading)
{
    return static_cast<float>(impl_->Get(label, heading).width);
}

void TrainingText::Draw(float x, float baseline, std::wstring_view text, bool heading,
    int screenWidth, int screenHeight, float red, float green, float blue)
{
    const auto& label = impl_->Get(text, heading);
    if (!label.texture) return;
    const float left = 2.0f * x / screenWidth;
    const float right = 2.0f * (x + label.width) / screenWidth;
    const float bottom = 2.0f * (baseline - label.descent) / screenHeight;
    const float top = 2.0f * (baseline - label.descent + label.height) / screenHeight;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, label.texture);
    glColor3f(red, green, blue);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0); glVertex2f(left, top);
    glTexCoord2f(0, 1); glVertex2f(left, bottom);
    glTexCoord2f(1, 1); glVertex2f(right, bottom);
    glTexCoord2f(1, 0); glVertex2f(right, top);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}
}
