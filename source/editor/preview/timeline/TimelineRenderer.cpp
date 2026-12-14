#include "framework/main.h"
#include "editor/preview/timeline/TimelineRenderer.h"
#include "editor/preview/PreviewPanel.h"
#include "graphics/renderer.h"
#include "editor/preview/timeline/TimelineTracks.h"
#include "graphics/animation/ActionFile.h"
#include "editor/preview/timeline/TimelineActions.h"
#include "editor/preview/timeline/TimelineEditor.h"
#include "editor/preview/timeline/TimelineNavigation.h"
#include "editor/preview/timeline/Waveform.h"
#include "imgui/imgui.h"

namespace
{
    constexpr ImGuiSliderFlags sliderFlags = ImGuiSliderFlags_AlwaysClamp;

    // 前のクリップの終点と次の始点に挟まれた区間がクロスフェードになる。
    void drawCrossfades(const PreviewTimeline& timeline, bool voice, ImDrawList* draw, ImVec2 a, ImVec2 b, float scale)
    {
        auto x = [&](float time) { return a.x + (time - timeline.view.first) * scale; };
        for (const auto& one : timeline.clips)
        {
            if (one.voice != voice)
                continue;
            for (const auto& two : timeline.clips)
            {
                if (two.voice != voice || two.start <= one.start || two.start >= one.end())
                    continue;
                const float l = x(two.start), r = x(one.end());
                if (r < a.x || l > b.x)
                    continue;
                draw->AddRectFilled({l, a.y}, {r, b.y}, IM_COL32(39, 48, 79, 180));
                const int steps = two.fadeIn.mode == BlendCurve::Mode::Linear ? 1 : 32;
                ImVec2 outgoing{l, a.y}, incoming{l, b.y};
                for (int i = 1; i <= steps; ++i)
                {
                    const float t = static_cast<float>(i) / steps;
                    const float px = l + (r - l) * t;
                    const float height = (b.y - a.y) * two.fadeIn.sample(t);
                    draw->AddLine(outgoing, {px, a.y + height}, IM_COL32(255, 200, 100, 255), 2);
                    draw->AddLine(incoming, {px, b.y - height}, IM_COL32(103, 245, 221, 255), 2);
                    outgoing = {px, a.y + height};
                    incoming = {px, b.y - height};
                }
                if (r - l > 55)
                {
                    char seconds[32];
                    sprintf_s(seconds, "%.2f s", one.end() - two.start);
                    draw->AddText({(l + r) * 0.5f - 18, a.y + 5}, IM_COL32_WHITE, seconds);
                }
            }
        }
    }

    void drawWaveform(ImDrawList& draw, const TitleLipSync& track, const Sequence::Clip& clip,
                      ImVec2 a, ImVec2 b, float left, float right, float scale)
    {
        // 表示中の画素だけを素材内の秒数へ戻す。トリムと分割は同じオフセットを使う。
        const float first = fmaxf(a.x, left);
        const float last = fminf(b.x, right);
        const float center = b.y - 9;
        const auto color = IM_COL32(152, 246, 225, 220);
        draw.AddLine({first, center}, {last, center}, IM_COL32(152, 246, 225, 100));
        for (float x = first; x < last; x += 1)
        {
            const float begin = clip.offset + (x - left) / scale;
            const float end = clip.offset + (fminf(x + 1, last) - left) / scale;
            const float level = Waveform::peak(track.envelope(), TitleLipSync::framesPerSecond, begin, end);
            if (level > 0)
                draw.AddLine({x, center - level * 7}, {x, center + level * 7}, color);
        }
    }

    void drawClipMenu(PreviewTimeline& timeline, PreviewControls& controls, int hit, float cursor)
    {
        using TimelineEditor::ClipCommand;
        auto& selection = timeline.selection;
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            timeline.playing = false;
            timeline.seek(cursor);
            if (!selection.contains(hit))
                selection.select(hit);
            ImGui::OpenPopup("ClipMenu");
        }
        if (!ImGui::BeginPopup("ClipMenu"))
            return;

        ImGui::TextDisabled(u8"%.3f 秒   選択 %d 本", timeline.time, static_cast<int>(selection.items().size()));
        ImGui::Separator();
        const bool selected = !selection.empty();
        if (ImGui::MenuItem(u8"コピー", "Ctrl+C", false, selected))
            TimelineEditor::executeClipCommand(timeline, controls, ClipCommand::Copy);
        if (ImGui::MenuItem(u8"切り取り", "Ctrl+X", false, selected))
            TimelineEditor::executeClipCommand(timeline, controls, ClipCommand::Cut);
        if (ImGui::MenuItem(u8"ここに貼り付け", "Ctrl+V", false, !timeline.clipboard.empty()))
            TimelineEditor::executeClipCommand(timeline, controls, ClipCommand::Paste);
        ImGui::Separator();
        if (ImGui::MenuItem(u8"ここで分割", "Ctrl+B", false, selected))
            TimelineEditor::executeClipCommand(timeline, controls, ClipCommand::Split);
        if (ImGui::MenuItem(u8"末尾に複製", "Ctrl+D", false, selected))
            TimelineEditor::executeClipCommand(timeline, controls, ClipCommand::Duplicate);
        if (ImGui::MenuItem(u8"削除", "Delete", false, selected))
            TimelineEditor::executeClipCommand(timeline, controls, ClipCommand::Delete);
        ImGui::Separator();
        if (ImGui::MenuItem(u8"すべて選択", "Ctrl+A", false, !timeline.clips.empty()))
            selection.range(timeline.clips, 0, timeline.duration);
        if (ImGui::MenuItem(u8"選択に合わせる", nullptr, false, !selection.empty()))
            timeline.view.frame(timeline.duration, selection.start(timeline.clips), selection.end(timeline.clips));
        ImGui::EndPopup();
    }

    void clipLane(bool voice, PreviewTimeline& timeline, PreviewControls& controls,
                  const std::function<bool(const std::string&)>& selectMotion,
                  const std::function<double()>& clipDuration)
    {
        auto& perf = controls.performance;
        ImGui::PushID(voice ? "voices" : "motions");
        TimelineTracks::header(timeline, voice ? PreviewTimeline::Voice : PreviewTimeline::Motion);
        const float width = fmaxf(1, ImGui::GetContentRegionAvail().x);
        ImGui::InvisibleButton("lane", {width, voice ? 34.f : 26.f});
        const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const auto& io = ImGui::GetIO();
        auto* draw = ImGui::GetWindowDrawList();
        const float scale = width / timeline.view.span;
        const float cursor = timeline.view.first + (io.MousePos.x - a.x) / scale;
        const float step = io.KeyAlt || !timeline.snapMode ? 0
                           : timeline.snapMode == 1        ? PreviewTimeline::frameStep
                                                           : 0.1f;
        auto x = [&](float time) { return a.x + (time - timeline.view.first) * scale; };
        draw->PushClipRect(a, b, true);
        draw->AddRectFilled(a, b, IM_COL32(37, 47, 62, 255));
        for (int i = 1; i < 20; ++i)
            draw->AddLine({a.x + width * i / 20, a.y}, {a.x + width * i / 20, b.y}, IM_COL32(69, 83, 100, 170));
        int hit = -1, edge = 0;
        int menuHit = -1;
        float nearest = 7;
        bool empty = true;
        for (int i = 0; i < static_cast<int>(timeline.clips.size()); ++i)
        {
            const auto& clip = timeline.clips[i];
            if (clip.voice != voice)
                continue;
            empty = false;
            const float left = x(clip.start), right = x(clip.end());
            if (right < a.x || left > b.x)
                continue;
            const ImVec2 start{left, a.y + 1}, end{right, b.y - 1};
            draw->AddRectFilled(start, end, voice ? IM_COL32(26, 130, 125, 255) : IM_COL32(49, 101, 166, 255), 3);
            draw->PushClipRect(start, end, true);
            if (voice)
            {
                if (const auto* track = perf.voiceTrack(clip.name))
                    drawWaveform(*draw, *track, clip, a, b, left, right, scale);
            }
            draw->AddText({fmaxf(a.x, left) + 6, a.y + (voice ? 2 : 5)}, IM_COL32_WHITE,
                          voice ? perf.audioLabel(clip.name) : clip.name.c_str());
            draw->PopClipRect();
            if (cursor >= clip.start && cursor < clip.end())
            {
                // 端のつかみ幅は左ドラッグだけに使い、空白の右クリックを妨げない。
                menuHit = i;
                if (edge == 0)
                    hit = i;
            }
            for (int side : {-1, 1})
            {
                const float dist = fabsf(io.MousePos.x - (side < 0 ? left : right));
                if (dist < nearest && dist < fmaxf(2, fminf(7, (right - left) * 0.28f)))
                {
                    nearest = dist;
                    hit = i;
                    edge = side;
                }
            }
        }
        if (empty && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("%s", voice ? u8"音声をドロップ" : u8"モーションをドロップ");
        drawCrossfades(timeline, voice, draw, a, b, scale);
        for (int index : timeline.selection.items())
        {
            const auto& item = timeline.clips[index];
            if (item.voice != voice)
                continue;
            draw->AddRect({x(item.start), a.y}, {x(item.end()), b.y}, IM_COL32(255, 216, 105, 255));
            for (float at : {x(item.start) + 2, x(item.end()) - 2})
                draw->AddLine({at, a.y + 3}, {at, b.y - 3}, IM_COL32(255, 216, 105, 255), 3);
        }
        draw->AddLine({x(timeline.time), a.y}, {x(timeline.time), b.y}, IM_COL32_WHITE, 2);
        draw->PopClipRect();
        if (ImGui::IsItemHovered() && hit >= 0)
        {
            ImGui::SetMouseCursor(edge ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeAll);
            const auto& clip = timeline.clips[hit];
            ImGui::SetTooltip(u8"%s   %.3f - %.3f s\n中央で移動 / 両端でトリム / Altで自由移動 / 右クリックで編集",
                              voice ? perf.audioLabel(clip.name) : clip.name.c_str(), clip.start, clip.end());
        }
        TimelineEditor::editLane(timeline, controls, hit, edge, cursor, scale, step);
        if (!perf.draggingAsset())
            drawClipMenu(timeline, controls, menuHit, cursor);
        if (perf.draggingAsset() && voice == perf.draggingVoice())
        {
            draw->AddRect(a, b, IM_COL32(104, 230, 218, 255));
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows |
                                       ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                ImGui::IsMouseHoveringRect(a, b))
            {
                const float at = fmaxf(0, Sequence::snap(timeline.clips, -1, cursor, step, 6 / scale));
                draw->AddLine({x(at), a.y}, {x(at), b.y}, IM_COL32(255, 220, 85, 255), 3);
                ImGui::SetTooltip(u8"配置  %.3f 秒", at);
                if (ImGui::IsMouseReleased(0))
                    TimelineEditor::dropAsset(timeline, controls, voice, at, selectMotion, clipDuration);
            }
        }
        ImGui::PopID();
    }

    void drawTransport(PreviewTimeline& timeline, PreviewControls& controls)
    {
        const float playbackButtonWidth =
            std::max(65.0f, ImGui::CalcTextSize(u8"一時停止").x + ImGui::GetStyle().FramePadding.x * 2.0f);
        if (ImGui::Button(timeline.playing ? u8"一時停止" : u8"再生", {playbackButtonWidth, 0}))
        {
            if (!timeline.playing && timeline.time >= timeline.playbackEnd())
                timeline.seek(0.0f);
            timeline.playing = !timeline.playing;
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"停止"))
        {
            timeline.playing = false;
            timeline.seek(0.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"-1 コマ"))
        {
            timeline.playing = false;
            timeline.seek(timeline.time - PreviewTimeline::frameStep);
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"+1 コマ"))
        {
            timeline.playing = false;
            timeline.seek(timeline.time + PreviewTimeline::frameStep);
        }
        ImGui::SameLine();
        ImGui::Checkbox(u8"ループ", &timeline.loop);
        ImGui::SameLine();
        ImGui::Text("%.3f / %.3f s", timeline.time, timeline.playbackEnd());

        ImGui::SameLine();
        ImGui::SetNextItemWidth(100);
        const char* snapModes[] = {u8"自由", u8"1コマ", u8"0.1秒"};
        ImGui::Combo(u8"スナップ", &timeline.snapMode, snapModes, 3);
        ImGui::SameLine();
        if (ImGui::Button(u8"分割"))
            TimelineEditor::executeClipCommand(timeline, controls, TimelineEditor::ClipCommand::Split);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(u8"Ctrl+B  再生位置で分割。未選択なら動作と音声の両方が対象です。");
        ImGui::SameLine();
        ImGui::BeginDisabled(timeline.selection.empty());
        if (ImGui::Button(u8"複製"))
            TimelineEditor::executeClipCommand(timeline, controls, TimelineEditor::ClipCommand::Duplicate);
        ImGui::SameLine();
        if (ImGui::Button(u8"削除"))
            TimelineEditor::executeClipCommand(timeline, controls, TimelineEditor::ClipCommand::Delete);
        ImGui::EndDisabled();
        if (ImGui::GetContentRegionAvail().x > 1100)
            ImGui::SameLine();
        TimelineNavigation::drawToolbar(timeline);
    }

    void drawActionControls(PreviewTimeline& timeline, PreviewControls& controls,
                            const std::vector<std::string>& morphs,
                            const std::function<bool(const std::string&)>& selectMotion,
                            const std::function<double()>& clipDuration)
    {
        ImGui::SetNextItemWidth(110.0f);
        ImGui::BeginDisabled(timeline.timingLocked());
        if (ImGui::DragFloat(u8"長さ", &timeline.duration, 0.05f, 0.5f, Sequence::limit, "%.2f s", sliderFlags))
        {
            TimelineEditor::resizeTimeline(timeline, controls);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f);
        ImGui::SliderFloat(u8"速度", &timeline.speed, 0.1f, 2.0f, "%.2fx", sliderFlags);

        if (ImGui::GetContentRegionAvail().x > 850)
            ImGui::SameLine();
        // 保存と再読込で同じファイル名欄を使う。
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::InputText(u8"アクション名", controls.actionName, sizeof(controls.actionName)))
        {
            controls.actionStatus.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"保存"))
        {
            TimelineActions::saveAction(timeline, controls, morphs);
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"読込"))
        {
            controls.savedActionNames = ActionFile::listNames();
            ImGui::OpenPopup("Saved actions");
        }

        ImGui::SetNextWindowSizeConstraints(ImVec2(220.0f, 0.0f), ImVec2(520.0f, 280.0f));
        if (ImGui::BeginPopup("Saved actions"))
        {
            if (controls.savedActionNames.empty())
                ImGui::TextDisabled(u8"保存済みアクションがありません。");

            for (const auto& name : controls.savedActionNames)
            {
                ActionSequence candidate;
                if (!ActionFile::loadNamed(name, candidate))
                    continue;
                if (!ImGui::Selectable(name.c_str(), _stricmp(name.c_str(), controls.actionName) == 0))
                    continue;

                const auto actionPath = ActionFile::pathForName(name);
                ActionSequence action;
                if (!ActionFile::loadNamed(name, action))
                    controls.actionStatus = "No valid action at " + actionPath;
                else if (const char* error = TimelineActions::applyAction(action, timeline, controls, morphs,
                                                                          selectMotion, clipDuration))
                    controls.actionStatus = error;
                else
                {
                    strcpy_s(controls.actionName, name.c_str());
                    timeline.view = {};
                    controls.actionLoaded = true;
                    controls.actionStatus = "Loaded " + actionPath;
                }
            }
            ImGui::EndPopup();
        }
        if (!controls.actionStatus.empty())
        {
            ImGui::SameLine();
            ImGui::TextUnformatted(controls.actionStatus.c_str());
        }
    }
}

namespace TimelineRenderer
{
    void draw(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs,
              const std::function<bool(const std::string&)>& selectMotion, const std::function<double()>& clipDuration)
    {
        if (controls.workspace.begin(PreviewWorkspace::Timeline, controls))
        {
            const bool placing = controls.performance.draggingAsset();
            if (controls.performance.lipActive && !placing)
            {
                controls.performance.drawVoiceTimeline();
                ImGui::End();
                return;
            }
            drawTransport(timeline, controls);
            const float rows = ImGui::GetContentRegionAvail().x > 850 ? 1.f : 2.f;
            const float controlsHeight = rows * ImGui::GetFrameHeightWithSpacing();
            const float trackHeight = fmaxf(40.0f, ImGui::GetContentRegionAvail().y - controlsHeight);
            if (ImGui::BeginChild("Tracks", ImVec2(0.0f, trackHeight)))
            {
                TimelineNavigation::drawRuler(timeline, TimelineTracks::labelWidth);
                clipLane(false, timeline, controls, selectMotion, clipDuration);
                clipLane(true, timeline, controls, selectMotion, clipDuration);
                TimelineTracks::drawKeys(timeline, controls);
            }
            ImGui::EndChild();

            drawActionControls(timeline, controls, morphs, selectMotion, clipDuration);
        }
        ImGui::End();
    }
}
