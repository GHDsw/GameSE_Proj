#pragma once

#include <memory>
#include <string>
#include <vector>

struct DebugPanelData
{
    std::wstring heading;
    std::vector<std::wstring> rows;
    std::vector<std::wstring> feedback;
    std::wstring controls;
};

class DebugPanel
{
public:
    DebugPanel();
    ~DebugPanel();
    void Draw(const DebugPanelData& data, int screenWidth, int screenHeight);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
