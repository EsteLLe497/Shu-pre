#include "framework/main.h"
#include "editor/preview/timeline/TimelineMarkers.h"
#include "editor/preview/timeline/TimelineData.h"
#include "imgui/imgui.h"

namespace TimelineMarkers
{
    void drawMenu(PreviewTimeline& timeline)
    {
        auto& markers = timeline.markers;
        const bool shortcut = timeline.openMarkers;
        timeline.openMarkers = false;
        if (ImGui::Button(u8"マーカー") || shortcut)
            ImGui::OpenPopup("Markers");
        if (!ImGui::BeginPopup("Markers"))
            return;

        ImGui::BeginDisabled(markers.size() >= 128);
        const bool add = ImGui::Button(u8"現在位置に追加") || shortcut;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled(u8"M   %d / 128   コメントは255バイトまで", static_cast<int>(markers.size()));
        const bool added = add && markers.size() < 128;
        if (added)
        {
            timeline.playing = false;
            markers.push_back({timeline.time, {}});
        }

        // 入力中の行のIDを保つため、時刻を変更しても並び順は変えない。
        const float height = ImGui::GetFrameHeightWithSpacing() * std::min(8, static_cast<int>(markers.size()) + 1);
        int remove = -1;
        if (ImGui::BeginChild("MarkersList", {480, height}))
        {
            for (int i = 0; i < static_cast<int>(markers.size()); ++i)
            {
                auto& marker = markers[i];
                ImGui::PushID(i);
                if (ImGui::SmallButton(u8"移動"))
                {
                    timeline.playing = false;
                    timeline.seek(marker.time);
                    auto& view = timeline.view;
                    if (!view.fit && (marker.time < view.first || marker.time > view.timeAt(1)))
                    {
                        view.first = marker.time - view.span * 0.5f;
                        view.constrain(timeline.duration);
                    }
                }
                ImGui::SameLine();
                ImGui::SetNextItemWidth(90);
                ImGui::DragFloat("##time", &marker.time, 0.01f, 0, timeline.duration, "%.3f s", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SameLine();
                char text[256]{};
                strcpy_s(text, marker.comment.c_str());
                ImGui::SetNextItemWidth(255);
                if (added && i + 1 == static_cast<int>(markers.size()))
                {
                    ImGui::SetScrollHereY(1);
                    ImGui::SetKeyboardFocusHere();
                }
                if (ImGui::InputTextWithHint("##comment", u8"コメント", text, sizeof(text)))
                    marker.comment = text;
                ImGui::SameLine();
                if (ImGui::SmallButton(u8"削除"))
                    remove = i;
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        if (remove >= 0)
            markers.erase(markers.begin() + remove);
        ImGui::EndPopup();
    }

    void drawFlags(PreviewTimeline& timeline)
    {
        const auto a = ImGui::GetItemRectMin();
        const auto b = ImGui::GetItemRectMax();
        auto* draw = ImGui::GetWindowDrawList();
        const ActionMarker* nearest = nullptr;
        float distance = 7;
        for (const auto& marker : timeline.markers)
        {
            const float x = a.x + timeline.view.fractionAt(marker.time) * (b.x - a.x);
            if (x < a.x || x > b.x)
                continue;
            draw->AddTriangleFilled({x - 5, b.y}, {x + 5, b.y}, {x, b.y - 9}, IM_COL32(255, 174, 57, 255));
            const float dx = fabsf(ImGui::GetIO().MousePos.x - x);
            if (dx < distance)
            {
                nearest = &marker;
                distance = dx;
            }
        }
        if (nearest && ImGui::IsItemHovered())
        {
            ImGui::SetTooltip(u8"%.3f 秒  %s", nearest->time, nearest->comment.c_str());
            if (ImGui::IsItemDeactivated() && !timeline.view.rangeDragged)
                timeline.seek(nearest->time);
        }
    }
}
