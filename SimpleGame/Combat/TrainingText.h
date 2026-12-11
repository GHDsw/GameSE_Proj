#pragma once

#include <memory>
#include <string_view>

namespace wuxia::combat
{
class TrainingText
{
public:
    TrainingText();
    ~TrainingText();
    float Width(std::wstring_view label, bool heading);
    void Draw(float x, float baseline, std::wstring_view label, bool heading,
        int screenWidth, int screenHeight, float red, float green, float blue);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
