#pragma once
#include "ai/events/PerformanceLayers.h"
#include "imgui/imgui.h"
#include <cmath>

namespace Dialogue
{
    // Handles edit the authored values. The second line shows the resulting weight.
    inline bool drawLayerCurve(LayerTrack& track, bool enabled, float& seconds, int durationMs)
    {
        const int end = std::max(1, durationMs);
        const auto origin = ImGui::GetCursorScreenPos();
        const float width = std::max(32.0f, ImGui::GetContentRegionAvail().x);
        constexpr float height = 104, pad = 8;
        const float span = width - 2 * pad;
        const auto point = [&](int ms, float percent) {
            return ImVec2(origin.x + pad + span * ms / end,
                origin.y + height - pad - (height - 2 * pad) * percent / 100);
        };
        ImGui::InvisibleButton("##layerCurve", {width, height});
        const bool hover = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        const auto mouse = ImGui::GetMousePos();
        const auto cursor = std::clamp((mouse.x - origin.x - pad) / span, 0.0f, 1.0f);
        const int time = static_cast<int>(std::lround(cursor * end));
        const int value = static_cast<int>(std::lround(100 * std::clamp(
            (origin.y + height - pad - mouse.y) / (height - 2 * pad), 0.0f, 1.0f)));
        int hit = -1;
        float best = 81;
        for (int i = 0; i < static_cast<int>(track.keys.size()); ++i)
        {
            const auto& key = track.keys[i];
            if (key.ms > end) continue;
            const auto p = point(key.ms, float(key.percent));
            const float d = (mouse.x - p.x)*(mouse.x - p.x) + (mouse.y - p.y)*(mouse.y - p.y);
            if (d < best) { hit = i; best = d; }
        }

        // Keep the handle captured even when the cursor moves outside the plot.
        auto* storage = ImGui::GetStateStorage();
        const auto dragId = ImGui::GetID("##layerDrag");
        bool changed = false;
        if (ImGui::IsItemActivated())
        {
            if (hit < 0 && ImGui::IsMouseDoubleClicked(0))
                changed = track.insertKey(time, value);
            storage->SetInt(dragId, hit);
        }
        const int drag = active ? storage->GetInt(dragId, -1) : -1;
        if (drag >= 0 && drag < static_cast<int>(track.keys.size()))
        {
            if (ImGui::IsMouseDragging(0))
                changed = track.moveKey(drag, time, value);
            seconds = track.keys[drag].ms * 0.001f;
        }
        else if (active) seconds = time * 0.001f;

        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(origin, {origin.x + width, origin.y + height}, IM_COL32(20,25,34,255), 4);
        for (int i = 0; i <= 4; ++i)
        {
            const auto grid = IM_COL32(110,135,160,55);
            draw->AddLine(point(end*i/4, 0), point(end*i/4, 100), grid);
            draw->AddLine(point(0, i*25.f), point(end, i*25.f), grid);
        }
        constexpr auto teal = IM_COL32(76,220,194,255);
        constexpr auto gold = IM_COL32(255,193,100,255);
        const auto effective = [&](int ms) { return enabled ? track.weight(ms, end) * 100 : 0.f; };
        auto raw = point(0, track.keyPercent(0));
        auto output = point(0, effective(0));
        const int steps = std::min(512, static_cast<int>(span));
        for (int i = 1; i <= steps; ++i)
        {
            const int ms = static_cast<int>(std::lround(double(i) * end / steps));
            const auto next = point(ms, track.keyPercent(ms));
            const auto result = point(ms, effective(ms));
            draw->AddLine(raw, next, IM_COL32(162,175,202,210), 1.5f);
            draw->AddLine(output, result, teal, 2);
            raw = next;
            output = result;
        }
        const int playhead = std::clamp(static_cast<int>(std::lround(seconds * 1000)), 0, end);
        draw->AddLine(point(playhead, 0), point(playhead, 100), gold);
        draw->AddCircleFilled(point(playhead, effective(playhead)), 3, teal);
        for (int i = 0; i < static_cast<int>(track.keys.size()); ++i)
        {
            const auto& key = track.keys[i];
            if (key.ms > end) continue;
            const auto p = point(key.ms, float(key.percent));
            const bool highlight = drag == i || (hover && hit == i);
            draw->AddCircleFilled(p, highlight ? 6.f : 4.f, highlight ? gold : IM_COL32_WHITE);
        }
        if (hover || active)
        {
            const int index = active ? drag : hit;
            const bool onKey = index >= 0 && index < static_cast<int>(track.keys.size());
            const int ms = onKey ? track.keys[index].ms : time;
            ImGui::SetTooltip(u8"%.3f 秒   キー %.0f%%   出力 %.0f%%\n%s", ms * 0.001f,
                track.keyPercent(ms), effective(ms), onKey ? u8"ドラッグで時刻・強さを調整" :
                u8"ドラッグで移動 / ダブルクリックでキー追加\n灰色はキーの値、緑はフェードやミュート適用後の値");
        }
        return changed;
    }
}
