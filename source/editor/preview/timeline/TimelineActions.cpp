#include "framework/main.h"
#include "editor/preview/timeline/TimelineActions.h"
#include "editor/preview/PreviewPanel.h"
#include "graphics/animation/ActionFile.h"
#include "imgui/imgui.h"
#include <tuple>

namespace
{
    auto actionFields(const ActionSequence& a)
    {
        return std::tie(a.duration, a.speed, a.motionEnabled, a.clip, a.motionStart, a.clips, a.markers, a.faceEnabled,
                        a.targetMorph, a.baseMorph, a.extraMorphs, a.faceStart, a.facePeak, a.faceEnd, a.faceStrength,
                        a.faceCurve, a.effectEnabled, a.effectStart, a.effectX, a.effectHeight);
    }
}

namespace TimelineActions
{
    // ソロ状態と再生ヘッドの位置はプレビュー専用。保存対象に含めない。
    ActionSequence captureAction(const PreviewTimeline& timeline, const PreviewControls& controls,
                                 const std::vector<std::string>& morphs)
    {
        ActionSequence action;
        action.duration = timeline.duration;
        action.speed = timeline.speed;
        action.motionEnabled = timeline.motionEnabled;
        action.clip = controls.clipName;
        action.motionStart = timeline.motionStart;
        action.clips = timeline.clips;
        action.markers = timeline.markers;
        action.faceEnabled = timeline.faceEnabled && !morphs.empty();
        if (!morphs.empty())
        {
            action.targetMorph = morphs[controls.morphIndex];
            action.extraMorphs = controls.extraMorphs;
            if (controls.baseMorphIndex >= 0)
                action.baseMorph = morphs[controls.baseMorphIndex];
        }

        action.faceStart = timeline.faceStart;
        action.facePeak = timeline.facePeak;
        action.faceEnd = timeline.faceEnd;
        action.faceStrength = timeline.faceStrength;
        action.faceCurve = timeline.faceCurve;
        action.effectEnabled = timeline.effectEnabled;
        action.effectStart = timeline.effectStart;
        action.effectX = controls.effectX;
        action.effectHeight = controls.effectHeight;
        return action;
    }

    void saveAction(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs)
    {
        const auto actionPath = ActionFile::pathForName(controls.actionName);
        if (actionPath.empty())
            controls.actionStatus = "Enter a name using letters, numbers, spaces, _ or -.";
        else if (!ActionFile::saveNamed(controls.actionName, captureAction(timeline, controls, morphs)))
            controls.actionStatus = "Could not export " + actionPath;
        else
            controls.actionStatus = "Saved " + actionPath;
        if (controls.actionStatus.find("Saved ") == 0)
            controls.actions.markSaved();
    }

    const char* applyAction(const ActionSequence& action, PreviewTimeline& timeline, PreviewControls& controls,
                            const std::vector<std::string>& morphs,
                            const std::function<bool(const std::string&)>& selectMotion,
                            const std::function<double()>& clipDuration)
    {

        const auto base = std::find(morphs.begin(), morphs.end(), action.baseMorph);
        const auto target = std::find(morphs.begin(), morphs.end(), action.targetMorph);
        if (action.faceEnabled && !hasExpressionMorphs(action, morphs))
            return "This model is missing a shape key used by the action.";

        const auto previousClip = controls.clipName;
        const bool previousBind = controls.bindPose;
        auto clips = action.clips;
        if (!action.audioClip.empty())
        {
            const float length = controls.performance.prepareVoice(action.audioClip);
            if (length <= 0)
                return u8"音声を読み込めません。";
            clips.push_back({action.audioClip, true, action.audioStart, 0,
                             fminf(length, Sequence::limit - action.audioStart), length});
        }
        if (!Sequence::valid(clips))
            return u8"クリップの配置が不正です。";
        auto fail = [&]() {
            controls.clipName = previousClip;
            controls.bindPose = previousBind;
            return u8"配置された素材を読み込めません。";
        };
        for (auto& clip : clips)
        {
            if (clip.voice)
            {
                clip.source = controls.performance.prepareVoice(clip.name);
                for (const auto& other : clips)
                    if (other.voice && other.name == clip.name && other.start < clip.start &&
                        other.end() > clip.start && !controls.performance.prepareVoice(clip.name, 1))
                        return fail();
            }
            else
            {
                if (!selectMotion(clip.name))
                    return fail();
                clip.name = controls.clipName;
                if (clipDuration)
                    clip.source = static_cast<float>(clipDuration());
            }
            if (clip.source + 0.0001f < clip.offset + clip.length)
                return fail();
        }
        if (!selectMotion(action.clip) && action.motionEnabled)
            return fail();
        if (action.legacyLayout && action.motionEnabled && clipDuration)
        {
            const float source = static_cast<float>(clipDuration());
            const float length = fminf(source, action.duration - action.motionStart);
            if (length >= Sequence::minimum)
                clips.push_back({controls.clipName, false, action.motionStart, 0, length, source});
        }
        if (!Sequence::valid(clips))
            return fail();
        timeline.clips = std::move(clips);
        timeline.selection.clear();
        timeline.markers = action.markers;
        timeline.keys = {};
        timeline.dragOrigin.clear();
        timeline.view.constrain(action.duration);
        timeline.dragScale = 0;
        timeline.motionStart = action.legacyLayout ? 0.f : action.motionStart;
        timeline.speed = action.speed;
        controls.baseMorphIndex = base == morphs.end() ? -1 : static_cast<int>(base - morphs.begin());
        controls.morphIndex = target == morphs.end() ? 0 : static_cast<int>(target - morphs.begin());
        controls.extraMorphs.clear();
        for (const auto& morph : action.extraMorphs)
        {
            const auto found = std::find(morphs.begin(), morphs.end(), morph.name);
            if (found != morphs.end() && morph.name != morphs[controls.morphIndex])
                controls.extraMorphs.push_back(morph);
        }
        controls.effectX = action.effectX;
        controls.effectHeight = action.effectHeight;
        timeline.duration = fmaxf(action.duration, Sequence::end(timeline.clips));
        timeline.motionEnabled = action.motionEnabled;
        timeline.faceEnabled = action.faceEnabled;
        timeline.faceStart = action.faceStart;
        timeline.facePeak = action.facePeak;
        timeline.faceEnd = action.faceEnd;
        timeline.faceStrength = action.faceStrength;
        timeline.faceCurve = action.faceCurve;
        timeline.effectEnabled = action.effectEnabled;
        timeline.effectStart = action.effectStart;
        timeline.playing = false;
        timeline.soloTrack = -1;
        timeline.seek(0.0f);
        return nullptr;
    }

    void recordHistory(ActionSequence& before, const PreviewTimeline& timeline, PreviewControls& controls,
                       const std::vector<std::string>& morphs)
    {
        const auto after = captureAction(timeline, controls, morphs);
        if (controls.actionLoaded)
        {
            controls.actions.reset();
            controls.actionLoaded = false;
        }
        else if (actionFields(before) != actionFields(after))
            controls.actions.record(std::move(before), ImGui::IsAnyItemActive());
        if (!ImGui::IsAnyItemActive())
            controls.actions.finish();
    }

    void restoreHistory(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs,
                        const std::function<bool(const std::string&)>& selectMotion, bool redo)
    {
        auto state = TimelineActions::captureAction(timeline, controls, morphs);
        controls.actions.step(state, redo);
        if (const char* error = TimelineActions::applyAction(state, timeline, controls, morphs, selectMotion))
        {
            // 素材を復元できなければ履歴の位置も元に戻す。
            controls.actions.step(state, !redo);
            controls.actionStatus = error;
        }
    }
}
