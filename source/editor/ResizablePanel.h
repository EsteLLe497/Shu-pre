#pragma once

#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>

class ResizablePanel
{
public:
    explicit ResizablePanel(ImVec2 initialSize)
        : initialSize(initialSize), lastSize(initialSize)
    {
    }

    bool begin(const char* name, bool* open = nullptr, ImGuiWindowFlags flags = 0)
    {
        const float widthScale = std::max(1.0f, lastSize.x / initialSize.x);
        const float heightScale = std::max(1.0f, lastSize.y / initialSize.y);
        const float scale = std::min(1.75f, std::sqrt(widthScale * heightScale));
        const float baseSize = ImGui::GetStyle().FontSizeBase;

        // Begin draws the title bar before reporting the new size for the next frame.
        ImGui::PushFont(nullptr, baseSize + std::round(baseSize * (scale - 1.0f)));
        ImGui::SetNextWindowSize(initialSize, ImGuiCond_FirstUseEver);
        const bool visible = ImGui::Begin(name, open, flags | ImGuiWindowFlags_HorizontalScrollbar);
        if (!ImGui::IsWindowCollapsed()) lastSize = ImGui::GetWindowSize();
        return visible;
    }

    void end()
    {
        ImGui::End();
        ImGui::PopFont();
    }

private:
    ImVec2 initialSize;
    ImVec2 lastSize;
};
