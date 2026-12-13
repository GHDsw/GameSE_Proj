#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

struct DebugPanelData
{
    std::wstring heading;
    std::vector<std::wstring> rows;
    std::vector<std::wstring> feedback;
    std::wstring controls;
    std::optional<std::size_t> selectedRow;
};

class DebugPanel
{
public:
    DebugPanel();
    ~DebugPanel();
    void Draw(const DebugPanelData& data, int screenWidth, int screenHeight);
    bool Contains(int x, int y) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
