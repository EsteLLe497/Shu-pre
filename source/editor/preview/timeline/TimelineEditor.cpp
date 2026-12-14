#include "framework/main.h"
#include "editor/preview/timeline/TimelineEditor.h"
#include "editor/preview/PreviewPanel.h"
#include "imgui/imgui.h"

namespace
{
    void clipNotice(PreviewControls& controls, const char* text)
    {
        controls.notice = text;
        controls.noticeUntil = ImGui::GetTime() + 3;
    }

    void focusClips(PreviewTimeline& timeline, PreviewControls& controls)
    {
        timeline.playing = false;
        timeline.keys = {};
        controls.performance.lipActive = controls.performance.openLipTab = false;
        controls.openMotionTab = true;
        controls.activeTab = InspectorTab::Motion;
    }
    // 複数の編集を一括で検証する。失敗した場合は元の配置を残す。
    bool applyClips(PreviewTimeline& timeline, PreviewControls& controls, Sequence::List next)
    {
        for (size_t i = 0; i < next.size(); ++i)
        {
            if (timeline.clipLocked(next[i].voice) &&
                (i >= timeline.clips.size() || !(next[i] == timeline.clips[i])))
            {
                clipNotice(controls, u8"ロック中の段を含むため編集できません。");
                return false;
            }
        }
        if (!Sequence::valid(next))
        {
            clipNotice(controls, u8"配置できません。重なり・120秒・256本の上限を確認してください。");
            return false;
        }
        for (const auto& clip : next)
        {
            if (!clip.voice)
                continue;
            for (const auto& other : next)
            {
                if (other.voice && other.name == clip.name && other.start < clip.start && other.end() > clip.start &&
                    !controls.performance.prepareVoice(clip.name, 1))
                {
                    clipNotice(controls, u8"重ねる音声を準備できません。");
                    return false;
                }
            }
        }
        timeline.clips = std::move(next);
        timeline.duration = fmaxf(timeline.duration, fminf(Sequence::limit, Sequence::end(timeline.clips)));
        focusClips(timeline, controls);
        return true;
    }

    void removeSelected(PreviewTimeline& timeline)
    {
        const bool hadMotion = Sequence::sample(timeline.clips, false, 0).first >= 0;
        timeline.selection.erase(timeline.clips);
        if (hadMotion && Sequence::sample(timeline.clips, false, 0).first < 0)
            timeline.motionEnabled = false;
        timeline.playing = false;
    }

    void insertClips(PreviewTimeline& timeline, PreviewControls& controls, TimelineEditor::ClipCommand command)
    {
        const bool paste = command == TimelineEditor::ClipCommand::Paste;
        if (paste && timeline.clipboard.empty())
        {
            clipNotice(controls, u8"先に動作または音声クリップをコピーしてください。");
            return;
        }

        auto next = timeline.clips;
        auto added = paste ? ClipSelection::paste(next, timeline.clipboard, timeline.time)
                           : timeline.selection.duplicate(next);
        const bool hadMotion = Sequence::sample(timeline.clips, false, 0).first >= 0;
        if (!applyClips(timeline, controls, std::move(next)))
            return;

        // 最後の動作を切り取った後、貼り付けで動作段を再び有効にする。
        if (!hadMotion && Sequence::sample(timeline.clips, false, 0).first >= 0)
            timeline.motionEnabled = true;
        timeline.selection = std::move(added);
        const float begin = timeline.selection.start(timeline.clips);
        const float end = timeline.selection.end(timeline.clips);
        if (!timeline.view.fit && (begin < timeline.view.first || end > timeline.view.timeAt(1)))
            timeline.view.frame(timeline.duration, begin, end);
        timeline.seek(begin);
    }
}

namespace TimelineEditor
{
    // 尺を縮めても、配置済みクリップと表情キーが範囲外に残らないようにする。
    void resizeTimeline(PreviewTimeline& timeline, PreviewControls& controls)
    {
        for (const auto& marker : timeline.markers)
            timeline.duration = fmaxf(timeline.duration, marker.time);
        timeline.duration = fmaxf(timeline.duration, Sequence::end(timeline.clips));
        timeline.seek(timeline.time);
        timeline.motionStart = fminf(timeline.motionStart, timeline.duration);
        timeline.effectStart = std::min(timeline.effectStart, timeline.duration);
        timeline.faceEnd = std::min(timeline.faceEnd, timeline.duration);
        timeline.facePeak = std::min(timeline.facePeak, timeline.faceEnd);
        timeline.faceStart = std::min(timeline.faceStart, timeline.facePeak);
        for (auto& morph : controls.extraMorphs)
        {
            morph.end = std::min(morph.end, timeline.duration);
            morph.peak = std::min(morph.peak, morph.end);
            morph.start = std::min(morph.start, morph.peak);
        }
    }

    bool commitClip(PreviewTimeline& timeline, PreviewControls& controls, int index, Sequence::Clip clip)
    {
        // 重なりと音声の準備を確認してから確定する。失敗時は編集前の配置を保つ。
        auto next = timeline.clips;
        if (index < 0)
        {
            index = static_cast<int>(next.size());
            next.push_back(clip);
        }
        else
            next[index] = clip;
        if (!applyClips(timeline, controls, std::move(next)))
            return false;
        if (!clip.voice)
            timeline.motionEnabled = true;
        timeline.selection.select(index);
        timeline.seek(clip.start);
        return true;
    }

    void executeClipCommand(PreviewTimeline& timeline, PreviewControls& controls, ClipCommand command)
    {
        auto& selection = timeline.selection;
        if (selection.empty() && command != ClipCommand::Paste && command != ClipCommand::Split)
            return;

        switch (command)
        {
        case ClipCommand::Split:
        {
            auto next = timeline.clips;
            auto rightParts = selection.split(next, timeline.time);
            if (rightParts.empty())
                clipNotice(controls, u8"分割するクリップの内側に再生ヘッドを置いてください。");
            else if (!Sequence::valid(next))
                clipNotice(controls, u8"分割できません。両側に0.01秒以上残し、フェード区間と256本の上限を確認してください。");
            else if (applyClips(timeline, controls, std::move(next)))
                selection = std::move(rightParts);
            break;
        }
        case ClipCommand::Copy:
            timeline.clipboard = selection.copy(timeline.clips);
            clipNotice(controls, u8"クリップをコピーしました。再生位置に Ctrl+V で貼り付けます。");
            break;

        case ClipCommand::Cut:
        case ClipCommand::Delete:
            for (int index : selection.items())
                if (timeline.clipLocked(timeline.clips[index].voice))
                {
                    clipNotice(controls, u8"ロック中の段を含むため削除できません。");
                    return;
                }
            if (command == ClipCommand::Cut)
            {
                timeline.clipboard = selection.copy(timeline.clips);
                timeline.seek(selection.start(timeline.clips));
                clipNotice(controls, u8"クリップを切り取りました。");
            }
            removeSelected(timeline);
            break;

        case ClipCommand::Paste:
        case ClipCommand::Duplicate:
            insertClips(timeline, controls, command);
            break;
        }
    }

    void editLane(PreviewTimeline& timeline, PreviewControls& controls, int hit, int edge, float cursor, float scale,
                  float step)
    {
        const auto& io = ImGui::GetIO();
        auto& selection = timeline.selection;
        if (ImGui::IsItemActivated())
        {
            timeline.dragScale = 0;
            if (hit >= 0 && (io.KeyCtrl || io.KeyShift))
            {
                selection.toggle(hit);
                focusClips(timeline, controls);
                return;
            }
            const bool group = !edge && selection.contains(hit);
            selection.select(hit, group);
            focusClips(timeline, controls);
            timeline.dragX = io.MousePos.x;
            timeline.dragScale = scale;
            timeline.edge = edge;
            timeline.dragOrigin = timeline.clips;
            timeline.seek(cursor);
        }

        if ((!ImGui::IsItemActive() && !ImGui::IsItemDeactivated()) || timeline.dragScale <= 0)
            return;

        const int primary = selection.primary();
        const float pixels = io.MousePos.x - timeline.dragX;
        if (primary < 0)
            timeline.seek(cursor);
        else if (fabsf(pixels) > 1 || timeline.clips != timeline.dragOrigin)
        {
            const auto& original = timeline.dragOrigin[primary];
            const float point = timeline.edge > 0 ? original.end() : original.start;
            const float target = point + pixels / timeline.dragScale;
            const float tolerance = 6 / timeline.dragScale;
            if (selection.items().size() > 1)
            {
                // 同時に動くクリップ同士は吸着させない。
                Sequence::List fixed;
                for (int i = 0; i < static_cast<int>(timeline.dragOrigin.size()); ++i)
                    if (!selection.contains(i))
                        fixed.push_back(timeline.dragOrigin[i]);

                const float snapped = Sequence::snap(fixed, -1, target, step, tolerance, original.length);
                auto next = selection.move(timeline.dragOrigin, snapped - point);
                if (applyClips(timeline, controls, std::move(next)))
                    timeline.seek(timeline.clips[primary].start);
            }
            else
            {
                const float value = Sequence::snap(timeline.clips, primary, target, step, tolerance,
                                                   timeline.edge ? 0 : original.length);
                const auto clip = Sequence::edit(original, timeline.edge, value);
                if (commitClip(timeline, controls, primary, clip) && timeline.edge > 0)
                    timeline.seek(clip.end());
            }
        }
        if (ImGui::IsItemDeactivated())
        {
            timeline.dragOrigin.clear();
            timeline.dragScale = 0;
        }
    }

    void dropAsset(PreviewTimeline& timeline, PreviewControls& controls, bool voice, float at,
                   const std::function<bool(const std::string&)>& selectMotion,
                   const std::function<double()>& clipDuration)
    {
        if (timeline.clipLocked(voice))
        {
            clipNotice(controls, u8"ロック中の段には配置できません。");
            return;
        }
        auto& perf = controls.performance;
        const auto& asset = perf.dragValue();
        const auto previous = controls.clipName;
        const bool bind = controls.bindPose;
        const float length = voice                 ? perf.prepareVoice(asset)
                             : selectMotion(asset) ? static_cast<float>(clipDuration())
                                                   : 0;
        if (length <= 0)
            clipNotice(controls, u8"素材を読み込めません。");
        else if (!commitClip(
                     timeline, controls, -1,
                     {voice ? asset : controls.clipName, voice, at, 0, fminf(length, Sequence::limit - at), length}) &&
                 !voice)
        {
            controls.clipName = previous;
            controls.bindPose = bind;
        }
    }

    void handleShortcuts(PreviewTimeline& timeline, PreviewControls& controls)
    {
        if (!controls.performance.lipActive && controls.workspace.visible(PreviewWorkspace::Timeline) &&
            !ImGui::IsAnyItemActive() && !ImGui::GetIO().WantTextInput &&
            !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup))
        {
            if (ImGui::IsKeyChordPressed(ImGuiKey_M))
                timeline.openMarkers = true;
            else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A))
            {
                timeline.selection.range(timeline.clips, 0, timeline.duration);
                focusClips(timeline, controls);
            }
            else if (ImGui::IsKeyChordPressed(ImGuiKey_Escape))
            {
                timeline.selection.clear();
                timeline.keys = {};
            }
            else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C))
                executeClipCommand(timeline, controls, ClipCommand::Copy);
            else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_X))
                executeClipCommand(timeline, controls, ClipCommand::Cut);
            else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V))
                executeClipCommand(timeline, controls, ClipCommand::Paste);
            else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_B))
                executeClipCommand(timeline, controls, ClipCommand::Split);
            else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D))
                executeClipCommand(timeline, controls, ClipCommand::Duplicate);
            else if (ImGui::IsKeyChordPressed(ImGuiKey_Delete))
                executeClipCommand(timeline, controls, ClipCommand::Delete);
        }
    }
}
