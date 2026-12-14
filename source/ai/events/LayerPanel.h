#pragma once
#include "ai/events/LayerCurve.h"
#include "imgui/imgui.h"
#include <cmath>

namespace Dialogue
{
    inline bool drawLayers(PerformanceLayers& layers, int& selected, const std::vector<std::string>& motions,
        float& seconds, float duration)
    {
        if (!ImGui::TreeNode(u8"アニメーションレイヤー")) return false;
        const int end = static_cast<int>(std::lround(duration * 1000));
        const char* labels[] = { u8"上半身", u8"仕草", u8"視線", u8"表情", u8"口形" };
        bool changed = false;
        if (ImGui::BeginTable("layers", 4, ImGuiTableFlags_RowBg))
        {
            ImGui::TableSetupColumn(u8"対象", ImGuiTableColumnFlags_WidthFixed, 70);
            ImGui::TableSetupColumn("M", ImGuiTableColumnFlags_WidthFixed, 24);
            ImGui::TableSetupColumn("S", ImGuiTableColumnFlags_WidthFixed, 24);
            ImGui::TableSetupColumn(u8"ウェイト");
            ImGui::TableHeadersRow();
            for (int i = 0; i < layerCount; ++i)
            {
                ImGui::PushID(i);
                auto& t = layers.tracks[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (ImGui::Selectable(labels[i], selected == i)) selected = i;
                ImGui::TableNextColumn();
                changed |= ImGui::Checkbox("##mute", &t.mute);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip(u8"ミュート。ソロより優先します");
                ImGui::TableNextColumn();
                changed |= ImGui::Checkbox("##solo", &t.solo);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip(u8"ソロ。ベース姿勢は残ります。台詞に保存されます");
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-1);
                changed |= ImGui::SliderInt("##weight", &t.percent, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
                if (ImGui::IsItemActive()) selected = i;
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        auto& track = layers.tracks[selected];
        ImGui::PushID(selected);
        const bool enabled = layers.active(static_cast<Layer>(selected));
        ImGui::SeparatorText(labels[selected]);
        ImGui::PushItemWidth(-110);
        if (selected == static_cast<int>(Layer::upper))
        {
            if (ImGui::BeginCombo(u8"モーション", layers.motion.empty() ? u8"なし" : layers.motion.c_str()))
            {
                if (ImGui::Selectable(u8"なし", layers.motion.empty())) { layers.motion.clear(); changed = true; }
                for (const auto& name : motions)
                    if (ImGui::Selectable(name.c_str(), name == layers.motion)) { layers.motion = name; changed = true; }
                ImGui::EndCombo();
            }
            int mask = static_cast<int>(layers.mask);
            if (ImGui::Combo(u8"マスク", &mask, u8"胴体と両腕\0両腕\0左腕\0右腕\0胴体\0"))
            {
                layers.mask = static_cast<Mask>(mask);
                changed = true;
            }
            changed |= ImGui::Checkbox(u8"加算ブレンド", &layers.additive);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(u8"ON は先頭姿勢からの回転差を加算。OFF は選択部位の回転を上書き");
        }
        constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
        changed |= ImGui::DragInt(u8"フェードイン", &track.fadeIn, 5, 0, 180000, "%d ms", clamp);
        changed |= ImGui::DragInt(u8"フェードアウト", &track.fadeOut, 5, 0, 180000, "%d ms", clamp);
        int curve = static_cast<int>(track.curve);
        if (ImGui::Combo(u8"補間", &curve, u8"線形\0滑らか\0イーズイン\0イーズアウト\0"))
        {
            track.curve = static_cast<BlendCurve::Mode>(curve);
            changed = true;
        }
        ImGui::PopItemWidth();

        changed |= drawLayerCurve(track, enabled, seconds, end);
        const int ms = static_cast<int>(std::lround(seconds * 1000));
        auto& keys = track.keys;
        const auto pos = std::lower_bound(keys.begin(), keys.end(), ms,
            [](const WeightKey& k, int time) { return k.ms < time; });
        ImGui::BeginDisabled(keys.size() >= 8 || (pos != keys.end() && pos->ms == ms) || seconds > 180);
        if (ImGui::SmallButton(u8"現在位置にキー追加"))
        {
            changed |= track.insertKey(ms, static_cast<int>(std::lround(track.keyPercent(ms))));
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%.3fs   %d/8", seconds, static_cast<int>(keys.size()));
        if (!enabled)
        {
            if (track.mute) ImGui::TextDisabled(u8"ミュート中");
            else if (selected == 0 && layers.motion.empty()) ImGui::TextDisabled(u8"モーション未選択");
            else ImGui::TextDisabled(u8"他のレイヤーがソロ中");
        }
        int remove = -1;
        for (int i = 0; i < static_cast<int>(keys.size()); ++i)
        {
            ImGui::PushID(i);
            auto& key = keys[i];
            const int low = i ? keys[i-1].ms + 1 : 0;
            const int high = i + 1 < static_cast<int>(keys.size()) ? keys[i+1].ms - 1 : 180000;
            ImGui::BeginDisabled(key.ms > end);
            if (ImGui::SmallButton(">")) seconds = key.ms * 0.001f;
            ImGui::SetItemTooltip(u8"このキーに移動");
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::SetNextItemWidth(84);
            ImGui::BeginDisabled(low == high);
            changed |= ImGui::DragInt("##ms", &key.ms, 2, low, high, "%d ms", clamp);
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-40);
            changed |= ImGui::SliderInt("##key", &key.percent, 0, 100, "%d%%", clamp);
            ImGui::SameLine();
            if (ImGui::SmallButton("X")) remove = i;
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(u8"キーを削除");
            ImGui::PopID();
        }
        if (remove >= 0) { keys.erase(keys.begin() + remove); changed = true; }
        if (!keys.empty() && keys.back().ms > end) ImGui::TextDisabled(u8"表示範囲外にキーがあります");
        ImGui::PopID();
        ImGui::TreePop();
        return changed;
    }
}
