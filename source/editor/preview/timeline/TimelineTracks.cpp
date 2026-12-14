#include "framework/main.h"
#include "editor/preview/timeline/TimelineTracks.h"
#include "editor/preview/timeline/TimelineData.h"
#include "editor/preview/PreviewPanel.h"
#include "graphics/renderer.h"
#include "graphics/effects/Explosion.h"
#include "imgui/imgui.h"

namespace
{
    bool toggle(const char* label, const char* hint, bool active)
    {
        if (active)
            ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(177, 101, 38, 255));
        const bool clicked = ImGui::SmallButton(label);
        if (active)
            ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", hint);
        ImGui::SameLine();
        return clicked;
    }

    // ポインタは描画中だけ参照する。ドラッグ開始時には時刻の値だけを記録する。
    void editKeys(PreviewTimeline& timeline, const std::vector<float*>& times, int hit, float cursor, float scale)
    {
        auto& keys = timeline.keys;
        const auto& io = ImGui::GetIO();
        if (ImGui::IsItemActivated())
        {
            timeline.playing = false;
            timeline.selection.clear();
            keys.anchor = -1;
            if (hit < 0)
                keys.selected.clear();
            else
            {
                keys.select(hit, io.KeyCtrl || io.KeyShift);
                timeline.seek(*times[hit]);
                if (!keys.selected.count(hit))
                    return;
                if (hit > 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    const int first = hit - (hit - 1) % 3;
                    keys.selected = {first, first + 1, first + 2};
                }
                timeline.dragX = io.MousePos.x;
                keys.anchor = hit;
                keys.origin.clear();
                for (float* time : times)
                    keys.origin.push_back(*time);
            }
        }
        if (!ImGui::IsItemActive() && !ImGui::IsItemDeactivated())
            return;
        if (keys.anchor < 0)
        {
            if (hit < 0)
                timeline.seek(cursor);
            return;
        }
        // 速い操作では、ボタンが離されたフレームで初めて座標が変わることがある。
        const float pixels = io.MousePos.x - timeline.dragX;
        if (fabsf(pixels) < 2 && *times[keys.anchor] == keys.origin[keys.anchor])
            return;
        const float start = keys.origin[keys.anchor];
        const float step = io.KeyAlt || !timeline.snapMode ? 0 :
                           timeline.snapMode == 1 ? PreviewTimeline::frameStep : 0.1f;
        const float target = Sequence::snap(timeline.clips, -1, start + pixels / scale, step, 6 / scale);
        const float delta = fabsf(pixels) < 2 ? 0 : keys.constrain(target - start, timeline.duration);
        for (int index : keys.selected)
            *times[index] = std::max(0.f, std::min(timeline.duration, keys.origin[index] + delta));
        timeline.seek(*times[keys.anchor]);
    }

    void drawRow(PreviewTimeline& timeline, const std::vector<float*>& times, int first)
    {
        const int track = first ? PreviewTimeline::Expression : PreviewTimeline::Effect;
        const float width = fmaxf(1, ImGui::GetContentRegionAvail().x);
        ImGui::InvisibleButton("Keys", {width, 19});
        const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        auto x = [&](float time) { return a.x + width * timeline.view.fractionAt(time); };
        const float y = (a.y + b.y) * 0.5f;
        const float mouse = ImGui::GetIO().MousePos.x;
        const float cursor = timeline.view.timeAt((mouse - a.x) / width);
        const int count = first ? 3 : 1;
        int hit = -1;
        float distance = 7;
        for (int i = first; i < first + count; ++i)
        {
            const float dx = fabsf(mouse - x(*times[i]));
            if (dx < distance)
            {
                hit = i;
                distance = dx;
            }
        }
        if (!timeline.locked[track])
            editKeys(timeline, times, hit, cursor, width / timeline.view.span);

        auto* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(a, b, true);
        draw->AddRectFilled(a, b, IM_COL32(38, 46, 61, 255));
        const float end = first ? *times[first + 2] : *times[0] + Explosion::frameCount * Explosion::frameDuration;
        const auto color = first ? IM_COL32(166, 110, 184, 255) : IM_COL32(218, 151, 72, 255);
        draw->AddRectFilled({x(*times[first]), a.y + 2}, {x(end), b.y - 2},
                            timeline.trackEnabled(track) ? color : IM_COL32(85, 90, 101, 255));
        draw->AddLine({x(timeline.time), a.y}, {x(timeline.time), b.y}, IM_COL32_WHITE);
        for (int i = first; i < first + count; ++i)
        {
            const float px = x(*times[i]);
            const bool selected = timeline.keys.selected.count(i) != 0;
            const auto fill = selected ? IM_COL32(255, 199, 57, 255) : IM_COL32_WHITE;
            draw->AddQuadFilled({px, y - 7}, {px + 6, y}, {px, y + 7}, {px - 6, y}, fill);
            draw->AddQuad({px, y - 7}, {px + 6, y}, {px, y + 7}, {px - 6, y}, IM_COL32_BLACK);
        }
        draw->PopClipRect();
        if (ImGui::IsItemHovered() && hit >= 0)
        {
            const char* labels[] = {u8"開始", u8"ピーク", u8"終了"};
            ImGui::SetTooltip(u8"%s  %.3f 秒  Ctrl / Shift で複数選択  表情はダブルクリックで3点選択", labels[hit - first], *times[hit]);
        }
    }
}

namespace TimelineTracks
{
    void header(PreviewTimeline& timeline, int track)
    {
        const char* labels[] = {u8"動作", u8"表情", u8"演出", u8"音声"};
        bool* enabled[] = {&timeline.motionEnabled, &timeline.faceEnabled, &timeline.effectEnabled, nullptr};
        if (toggle("L", u8"編集をロック", timeline.locked[track]))
        {
            timeline.locked[track] = !timeline.locked[track];
            timeline.keys = {};
        }
        if (toggle("M", u8"プレビューのみミュート", timeline.muted[track]))
            timeline.muted[track] = !timeline.muted[track];
        if (toggle("S", u8"ソロ再生", timeline.soloTrack == track))
            timeline.soloTrack = timeline.soloTrack == track ? -1 : track;
        ImGui::BeginDisabled(timeline.locked[track]);
        if (enabled[track])
            ImGui::Checkbox(labels[track], enabled[track]);
        else
            ImGui::TextUnformatted(labels[track]);
        ImGui::EndDisabled();
        ImGui::SameLine(labelWidth);
    }

    void drawKeys(PreviewTimeline& timeline, PreviewControls& controls)
    {
        std::vector<float*> times{&timeline.effectStart, &timeline.faceStart, &timeline.facePeak, &timeline.faceEnd};
        for (auto& morph : controls.extraMorphs)
            times.insert(times.end(), {&morph.start, &morph.peak, &morph.end});
        if (timeline.keys.origin.size() != times.size())
            timeline.keys = {};

        for (int first = 1; first < static_cast<int>(times.size()); first += 3)
        {
            ImGui::PushID(first);
            if (first == 1)
                header(timeline, PreviewTimeline::Expression);
            else
            {
                ImGui::TextUnformatted(controls.extraMorphs[(first - 4) / 3].name.c_str());
                ImGui::SameLine(labelWidth);
            }
            drawRow(timeline, times, first);
            ImGui::PopID();
        }
        ImGui::PushID("Effect");
        header(timeline, PreviewTimeline::Effect);
        drawRow(timeline, times, 0);
        ImGui::PopID();
    }
}
