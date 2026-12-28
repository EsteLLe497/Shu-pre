#include "framework/main.h"
#include "ai/events/PerformanceEvaluator.h"
#include "ai/events/LayerMixer.h"
#include "ai/events/LayerPanel.h"
#include "heroine/HeroineAnimationAssets.h"
#include <iomanip>
#include <sstream>
#include "ai/speech/DialogueVoice.h"
#include "editor/preview/PreviewPerformance.h"
#include "editor/preview/timeline/TimelineData.h"
#include "graphics/animation/animationModel.h"
#include "graphics/animation/UpperBodyBlend.h"
#include "imgui/imgui.h"
#include <cfloat>
#include <fstream>
#include <tuple>

namespace
{
    bool drawMaskSelection(const PoseOverlay& overlay, Dialogue::Mask& current)
    {
        if (!overlay.bones || overlay.selected < 0 || overlay.selected >= static_cast<int>(overlay.after.size()))
            return false;

        using Mask = Dialogue::Mask;
        const auto& joint = overlay.after[overlay.selected];
        const auto accepts = [&](Mask mask) { return UpperBodyBlend::includes(joint.name.c_str(), mask); };
        if (!accepts(Mask::torsoAndArms))
        {
            ImGui::TextDisabled(u8"上半身マスクの対象外です");
            return false;
        }

        const Mask mask = accepts(Mask::leftArm) ? Mask::leftArm :
            accepts(Mask::rightArm) ? Mask::rightArm : Mask::torso;
        const char* label = mask == Mask::leftArm ? u8"左腕" : mask == Mask::rightArm ? u8"右腕" : u8"胴体";
        if (current == mask)
        {
            ImGui::TextDisabled(u8"適用範囲は%sのみです", label);
            return false;
        }
        ImGui::Text(u8"選択部位  %s", label);
        ImGui::SameLine();
        const bool apply = ImGui::Button(u8"この部位に限定");
        ImGui::SetItemTooltip(u8"上半身モーションの適用範囲を変更します。緑色が対象です");
        if (apply) current = mask;
        return apply;
    }

    constexpr const char* clips[] = { u8"はじめる", u8"つづきから", u8"おわる" };
    constexpr ImU32 colors[] = { IM_COL32(82, 83, 90, 255), IM_COL32(213, 89, 89, 255),
        IM_COL32(99, 173, 242, 255), IM_COL32(95, 188, 154, 255), IM_COL32(222, 173, 85, 255),
        IM_COL32(159, 110, 220, 255) };
}

void PreviewPerformance::dragAsset(bool voice, const std::string& value, const char* label)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", voice ? u8"ドラッグで音声段に配置" : u8"ドラッグで動作段に配置");
    if (!ImGui::IsItemClicked()) return;
    voiceDrag = voice;
    assetValue = value;
    assetLabel = label;
}

void PreviewPerformance::updateAssetDrag()
{
    if (assetValue.empty()) return;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsMouseClicked(1) ||
        (!ImGui::IsMouseDown(0) && !ImGui::IsMouseReleased(0)))
    {
        assetValue.clear();
        assetDragging = false;
        return;
    }
    // A fast drop can enter and leave the target in the release frame.
    const auto& io = ImGui::GetIO();
    const float dx = io.MousePos.x - io.MouseClickedPos[0].x;
    const float dy = io.MousePos.y - io.MouseClickedPos[0].y;
    assetDragging |= dx*dx + dy*dy >= io.MouseDragThreshold*io.MouseDragThreshold;
    if (assetDragging)
        ImGui::SetTooltip(u8"%s  →  %s",assetLabel.c_str(),voiceDrag ? u8"音声" : u8"動作");
}

const char* PreviewPerformance::audioLabel(const std::string& name)
{
    for (int i = 0; i < TitleAudio::externalItem; ++i)
        if (name == "ui:" + std::to_string(i)) return clips[i];
    return name.c_str();
}

float PreviewPerformance::prepareVoice(const std::string& name, int copy)
{
    const auto key = std::make_pair(name,copy);
    const auto found = voices.find(key);
    if (found != voices.end()) return found->second->sound.lipTrack(found->second->item).duration;
    auto player = std::make_unique<Player>();
    for (int i = 0; i < TitleAudio::externalItem; ++i)
        if (name == "ui:" + std::to_string(i)) player->item = i;
    if (player->item < 0)
    {
        DialogueVoice::Clip clip;
        std::string error;
        if (!DialogueVoice::validName(name) || !DialogueVoice::load(name,clip,error) ||
            !player->sound.setExternalVoice(clip.wave.rate,clip.wave.data,std::move(clip.track))) return 0;
        player->item = TitleAudio::externalItem;
        player->strength = clip.strength;
    }
    else player->sound.init(false);
    const float length = player->sound.lipTrack(player->item).duration;
    if (length > 0) voices.emplace(key,std::move(player));
    return length;
}

const TitleLipSync* PreviewPerformance::voiceTrack(const std::string& name) const
{
    const auto found = voices.find({name, 0});
    if (found == voices.end())
        return nullptr;
    const auto& player = *found->second;
    return &player.sound.lipTrack(player.item);
}

void PreviewPerformance::syncActionAudio(const PreviewTimeline& action)
{
    wasActionSpeaking = actionSpeaking;
    actionSpeaking = false;
    mixedMouth = {};
    const auto mix = Sequence::sample(action.clips,true,action.time);
    for (auto& entry : voices) entry.second->used = false;
    for (int index : {mix.first,mix.second})
    {
        if (lipActive || !action.trackEnabled(PreviewTimeline::Voice) || index < 0) continue;
        const auto& c = action.clips[index];
        const float local = c.local(action.time);
        // Retain the incoming voice when a self-crossfade finishes.
        auto primary = voices.find({c.name,0});
        if (primary == voices.end()) continue;
        auto secondary = voices.find({c.name,1});
        const bool useSecond = secondary != voices.end() && !secondary->second->used &&
            (primary->second->used || secondary->second->index == index);
        auto& player = *(useSecond ? secondary : primary)->second;
        player.index = index;
        auto& sound = player.sound;
        player.used = actionSpeaking = true;
        const float gain = index == mix.first ? 1-mix.weight : mix.weight;
        if (!action.playing || !sound.previewPlaying() || fabsf(sound.previewSeconds()-local) > 0.06f)
        {
            sound.previewAt(player.item,local);
            if (action.playing)
            {
                auto playback = settings.audio;
                playback.voiceVolume *= gain;
                sound.playPreview(playback);
            }
        }
        if (action.playing)
        {
            sound.setPreviewRate(action.speed);
            sound.setPreviewVolume(settings.audio.voiceVolume*gain);
        }
        const float strength = player.item == TitleAudio::externalItem ? player.strength : settings.audio.lipSyncStrength;
        const auto pose = sound.lipTrack(player.item).sample(local,strength);
        for (size_t i = 0; i < pose.size(); ++i) mixedMouth[i] += pose[i]*gain;
    }
    for (auto it = voices.begin(); it != voices.end(); )
    {
        if (!it->second->used) it->second->sound.closePreview();
        const auto& name = it->first.first;
        if (!it->second->used && std::none_of(action.clips.begin(),action.clips.end(),
            [&](const auto& c){ return c.voice && c.name == name; })) it = voices.erase(it);
        else ++it;
    }
}

void PreviewPerformance::drawVoiceTimeline()
{
    const auto& track = audio.lipTrack(lipItem);
    if (track.duration <= 0 || track.envelope().empty()) return;
    constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
    float time = std::min(audio.previewSeconds(), track.duration);
    if (ImGui::Button(audio.previewPlaying() ? u8"一時停止" : u8"ここから再生"))
        transport(0);
    ImGui::SameLine();
    if (ImGui::Button(u8"先頭へ")) { time = 0; audio.previewAt(lipItem, time); }
    ImGui::SameLine();
    ImGui::Text(u8"%.2f / %.2f 秒", time, track.duration);
    ImGui::SameLine();
    if (ImGui::Button(u8"-10 ms")) audio.previewAt(lipItem, time = std::max(0.0f, time - 0.01f));
    ImGui::SameLine();
    if (ImGui::Button(u8"+10 ms")) audio.previewAt(lipItem, time = std::min(track.duration, time + 0.01f));
    ImGui::SameLine();
    ImGui::Checkbox(u8"身体の動作を台詞に同期", &syncBody);
    if (lipItem == TitleAudio::externalItem)
    {
        ImGui::SameLine();
        ImGui::Checkbox(u8"演出トラック", &editingKeys);
        ImGui::SameLine();
        if (ImGui::Button(keysDirty ? u8"演出をコピー *" : u8"演出をコピー"))
        {
            copyKeys();
        }
        ImGui::SameLine();
        ImGui::Text(u8"%d キー", static_cast<int>(line.keys.size()));
    }
    ImGui::SameLine();
    if (ImGui::SmallButton(u8"始点 I")) markLoop(true);
    ImGui::SameLine();
    if (ImGui::SmallButton(u8"終点 O")) markLoop(false);
    ImGui::SameLine();
    if (ImGui::Checkbox(u8"区間ループ L", &loopEnabled) && loopEnabled) validateLoop();
    ImGui::SameLine();
    ImGui::TextDisabled("%.2f - %.2f", loopStart, loopEnd);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##LipTime", &time, 0, track.duration, u8"%.2f 秒", clamp))
        audio.previewAt(lipItem, time);

    const auto& levels = track.envelope();
    const auto waveTop = ImGui::GetCursorScreenPos();
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    auto highlightLoop = [&]() {
        if (!loopEnabled) return;
        auto* draw = ImGui::GetWindowDrawList();
        const float a = waveTop.x + width * loopStart / track.duration;
        const float b = waveTop.x + width * loopEnd / track.duration;
        draw->AddRectFilled({a, waveTop.y}, {b, waveTop.y + 20}, IM_COL32(70, 213, 190, 50));
        draw->AddLine({a, waveTop.y}, {b, waveTop.y}, IM_COL32(70, 213, 190, 255), 2);
    };
    if (editingKeys && lipItem == TitleAudio::externalItem)
    {
        timeline.time = time;
        if (timeline.draw(line, track.duration, &levels, loopStart, loopEnabled ? loopEnd : 0))
        {
            keysDirty = true;
            status = u8"演出を編集中。Ctrl+Sで下書きを保存できます。";
            audio.previewAt(lipItem, timeline.time);
        }
        else if (time != timeline.time) audio.previewAt(lipItem, timeline.time);
        return;
    }
    ImGui::PlotLines("##LipWaveform", levels.data(), static_cast<int>(levels.size()), 0, u8"音量",
        0, 1, { width, 42 });
    highlightLoop();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##LipTimeline", { width, 22 });
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        time = track.duration * std::clamp((ImGui::GetIO().MousePos.x - origin.x) / width, 0.0f, 1.0f);
        audio.previewAt(lipItem, time);
    }
    auto* timeline = ImGui::GetWindowDrawList();
    const float frameWidth = width / levels.size();
    for (size_t frame = 0; frame < levels.size(); ++frame)
    {
        const int manual = track.overrides[frame];
        const int shape = manual == TitleLipSync::automatic ? track.automaticShapes()[frame] : manual;
        const float x = origin.x + frameWidth * frame;
        timeline->AddRectFilled({ x, origin.y }, { x + frameWidth, origin.y + 17 }, colors[shape]);
        if (manual != TitleLipSync::automatic)
            timeline->AddRectFilled({ x, origin.y + 18 }, { x + frameWidth, origin.y + 22 }, IM_COL32_WHITE);
    }
    const float playhead = origin.x + width * time / track.duration;
    const float rangeLeft = origin.x + width * std::clamp(std::min(lipRangeStart, lipRangeEnd) / track.duration, 0.0f, 1.0f);
    const float rangeRight = origin.x + width * std::clamp(std::max(lipRangeStart, lipRangeEnd) / track.duration, 0.0f, 1.0f);
    timeline->AddRect({ rangeLeft, origin.y }, { rangeRight, origin.y + 17 }, IM_COL32(255, 221, 140, 255));
    timeline->AddLine({ playhead, origin.y - 44 }, { playhead, origin.y + 22 }, IM_COL32_WHITE, 2);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip(u8"色の帯をドラッグして確認   /   黄枠は補正範囲   /   白線は手動補正済み");

}

bool PreviewPerformance::loadRecording(const std::string& name)
{
    DialogueVoice::Clip clip;
    if (!DialogueVoice::load(name, clip, status)) return false;
    if (!audio.setExternalVoice(clip.wave.rate, clip.wave.data, std::move(clip.track)))
    {
        status = u8"音声デバイスでWAVを再生できません。";
        return false;
    }
    if (recording != name || lipItem != TitleAudio::externalItem) { line = {}; timeline = {}; draftSlot.clear(); }
    lipItem = TitleAudio::externalItem;
    editingKeys = true;
    recording = name;
    previewLayer = -1;
    fingerprint = clip.fingerprint;
    voiceStrength = clip.strength;
    lipRangeStart = 0;
    lipRangeEnd = 0.1f;
    unsaved = false;
    const bool keepDirty = keysDirty;
    const auto oldKeys = baseline.keys;
    resetHistory();
    if (keepDirty) baseline.keys = oldKeys;
    return true;
}

bool PreviewPerformance::recordingList(const ImGuiTextFilter* filter)
{
    bool selected = false;
    ImGui::SeparatorText(u8"タイトル");
    for (int i = 0; i < IM_ARRAYSIZE(clips); ++i)
    {
        if (filter && !filter->PassFilter(clips[i])) continue;
        if (ImGui::Selectable(clips[i], i == lipItem))
        {
            lipItem = i;
            status.clear();
            audio.previewAt(lipItem, 0);
            lipRangeStart = 0;
            lipRangeEnd = 0.10f;
            selected = true;
        }
        if (filter) dragAsset(true,"ui:" + std::to_string(i),clips[i]);
    }
    ImGui::SeparatorText(u8"固定会話");
    int matches = 0;
    for (const auto& name : recordings)
    {
        if (filter && !filter->PassFilter(name.c_str())) continue;
        ++matches;
        if (ImGui::Selectable(name.c_str(), external() && name == recording))
            selected = loadRecording(name);
        if (filter) dragAsset(true,name,name.c_str());
    }
    if (!matches) ImGui::TextDisabled(u8"該当する音声なし");
    return selected;
}

void PreviewPerformance::drawAudioAssets(const ImGuiTextFilter& filter, bool refresh)
{
    if (refresh) recordings = DialogueVoice::list();
    if (dirty()) ImGui::TextWrapped(u8"台詞を保存すると音声を切り替えられます。");
    ImGui::BeginDisabled(dirty());
    if (ImGui::Button(u8"WAVを取り込む"))
    {
        std::string name;
        if (DialogueVoice::browse(name, status))
        {
            recordings = DialogueVoice::list();
            if (loadRecording(name)) openLipTab = true;
        }
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(u8"固定会話の共有フォルダーにコピーします。元ファイルは残ります。");
    if (recordingList(&filter)) openLipTab = true;
    ImGui::EndDisabled();
    if (!status.empty()) ImGui::TextWrapped("%s",status.c_str());
}

void PreviewPerformance::drawLayerMonitor()
{
    ImGui::SeparatorText(u8"演技の合成  /  比較");
    if (ImGui::RadioButton(u8"合成後",previewLayer < 0)) previewLayer = -1;
    ImGui::SameLine();
    if (ImGui::RadioButton(u8"台詞演技なし",previewLayer == 0)) previewLayer = 0;
    ImGui::SetItemTooltip(u8"プレビュー専用。台詞に保存されている設定は変わりません");
    const char* names[] = {u8"上半身",u8"仕草",u8"視線",u8"表情",u8"口形"};
    const float weights[] = {layers.motion.empty() || maskMissing ? 0.f : layers.upper,
        layers.gesture,layers.gaze,layers.face,layers.mouth};
    const ImU32 colors[] = {IM_COL32(71,160,255,255),IM_COL32(245,162,65,255),
        IM_COL32(62,201,177,255),IM_COL32(207,127,242,255),IM_COL32(254,99,122,255)};
    for (int i = 0; i < Dialogue::layerCount; ++i)
    {
        ImGui::PushID(i);
        if (ImGui::Selectable(names[i],previewLayer == i+1,0,{68,ImGui::GetTextLineHeight()}))
            previewLayer = previewLayer == i+1 ? -1 : i+1;
        ImGui::SetItemTooltip(u8"この行だけを試聴。もう一度押すと合成後に戻ります");
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram,colors[i]);
        ImGui::ProgressBar(weights[i],{-1,ImGui::GetTextLineHeight()});
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip(u8"ミュート・ソロ・フェード・キー反映後の合成係数。実際の変位量とは異なります");
        ImGui::PopID();
    }

    // The five values below show the actual voice signal after the mouth layer gain.
    const auto& vowelsNow = audio.mouthPose();
    const char* kana[] = {u8"あ",u8"い",u8"う",u8"え",u8"お"};
    const float width = (ImGui::GetContentRegionAvail().x - 4*ImGui::GetStyle().ItemSpacing.x)/5;
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram,IM_COL32(192,57,99,255));
    for (int i = 0; i < 5; ++i)
    {
        if (i) ImGui::SameLine();
        ImGui::ProgressBar(vowelsNow[i]*layers.mouth,{width,ImGui::GetFrameHeight()},kana[i]);
        ImGui::SetItemTooltip(u8"音声の母音ウェイト × 口形レイヤー");
    }
    ImGui::PopStyleColor();
}

void PreviewPerformance::drawLip()
{
    if (!wasLip) audio.previewAt(lipItem, 0);
    ImGui::BeginDisabled(dirty());
    if (ImGui::Button(u8"WAVを取り込む")) importWave();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##LipClip", external() ? recording.c_str() : clips[lipItem]))
    {
        if (ImGui::IsWindowAppearing()) recordings = DialogueVoice::list();
        recordingList(nullptr);
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    const bool external = lipItem == TitleAudio::externalItem;
    auto& strength = external ? voiceStrength : settings.audio.lipSyncStrength;
    if (ImGui::SliderFloat(u8"口パクの強さ", &strength, 0, 2, u8"%.2f 倍", ImGuiSliderFlags_AlwaysClamp) && external)
    {
        status = u8"保存または再読込で台詞を切り替えられます。";
        unsaved = true;
    }
    if (vowels[0].empty()) ImGui::TextWrapped(u8"開口モーフがありません。モデルを確認してください。");
    const auto& track = audio.lipTrack(lipItem);
    if (track.duration <= 0)
    {
        ImGui::TextUnformatted(u8"台詞のWAVを読み込めませんでした。");
        return;
    }
    constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
    constexpr const char* shapes[] = { u8"閉", u8"あ", u8"い", u8"う", u8"え", u8"お" };
    float time = std::min(audio.previewSeconds(), track.duration);
    if (external)
    {
        drawLayerMonitor();
        overlay.controls();
        if (drawMaskSelection(overlay, line.layers.mask))
        {
            selectedLayer = static_cast<int>(Dialogue::Layer::upper);
            keysDirty = true;
        }
        const float previousTime = time;
        if (Dialogue::drawLayers(line.layers, selectedLayer, motions, time, track.duration))
            keysDirty = true;
        if (time != previousTime) audio.previewAt(lipItem, time);
        if (!line.layers.motion.empty() && (failedLayer == line.layers.motion || maskMissing))
            ImGui::TextWrapped(u8"このモデルで指定部位を動かせません。モーションとマスクを確認してください。");
    }
    if (ImGui::CollapsingHeader(u8"口形を確認", ImGuiTreeNodeFlags_DefaultOpen))
    {
        const auto& pose = audio.mouthPose();
        for (int shape = TitleLipSync::closed; shape <= TitleLipSync::o; ++shape)
        {
            if (shape != TitleLipSync::closed) ImGui::SameLine();
            if (shape != TitleLipSync::closed) ImGui::PushStyleColor(ImGuiCol_Button, colors[shape]);
            if (ImGui::Button(shapes[shape], { 38, 26 })) audio.previewPose(shape);
            if (shape != TitleLipSync::closed) ImGui::PopStyleColor();
            if (shape > TitleLipSync::closed && ImGui::IsItemHovered() && vowels[shape - 1].empty())
                ImGui::SetTooltip(u8"モデルに専用の口形がないため開口モーフで代用します。");
        }
        if (ImGui::Button(u8"台詞の口形に戻す")) audio.previewAt(lipItem, time);
        ImGui::Text(u8"あ %.2f  い %.2f  う %.2f  え %.2f  お %.2f", pose[0], pose[1], pose[2], pose[3], pose[4]);
    }
    if (ImGui::CollapsingHeader(u8"母音の範囲を補正", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::SetNextItemWidth(150);
        ImGui::DragFloat(u8"開始", &lipRangeStart, 0.01f, 0, track.duration, u8"%.2f 秒", clamp);
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"現在位置を開始に")) lipRangeStart = time;
        ImGui::SetNextItemWidth(150);
        ImGui::DragFloat(u8"終了", &lipRangeEnd, 0.01f, 0, track.duration, u8"%.2f 秒", clamp);
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"現在位置を終了に")) lipRangeEnd = time;
        ImGui::PushID("LipCorrection");
        for (int shape = TitleLipSync::closed; shape <= TitleLipSync::o; ++shape)
        {
            if (shape != TitleLipSync::closed) ImGui::SameLine();
            if (ImGui::Button(shapes[shape])) { audio.editLipRange(lipItem, lipRangeStart, lipRangeEnd, shape); unsaved = external; if (external) status = u8"補正を編集中"; }
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"自動に戻す"))
        {
            audio.editLipRange(lipItem, lipRangeStart, lipRangeEnd, TitleLipSync::automatic);
            unsaved = external; if (external) status = u8"補正を編集中";
        }
        ImGui::PopID();
        if (ImGui::Button(u8"母音の補正を保存"))
        {
            const bool saved = external ? DialogueVoice::save(recording, fingerprint, track, voiceStrength) : audio.saveLipSync();
            if (saved)
            {
                unsaved = false;
                baseline.shapes = track.overrides;
                if (external) baseline.strength = voiceStrength;
                history.finish();
            }
            status = saved ? u8"母音の補正を保存しました。" : u8"母音の補正を保存できませんでした。";
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"補正を再読込"))
        {
            if (external) loadRecording(recording);
            else status = audio.loadLipSync() ? u8"母音の補正を読み込みました。" : u8"有効な補正ファイルがありません。";
        }
    }
}

void PreviewPerformance::drawHair()
{
    ImGui::PushID("hairWind");
    auto& wind = settings.hairWind;
    const auto boneCount = hair.boneCount();
    ImGui::Text(u8"対応する髪のボーン  %u 本", boneCount);
    ImGui::BeginDisabled(boneCount == 0);
    ImGui::Checkbox(u8"髪揺れを有効化", &wind.enabled);
    ImGui::SameLine();
    ImGui::Checkbox(u8"揺れを一時停止", &wind.paused);
    constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
    ImGui::SliderFloat(u8"揺れの強さ", &wind.strength, 0, 24, u8"%.1f°", clamp);
    ImGui::SliderFloat(u8"風の向き", &wind.direction, -180, 180, u8"%.0f°", clamp);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(u8"画面から見て 0°は右、±180°は左です。");
    if (ImGui::Button(u8"画面右へ")) wind.direction = 0.0f;
    ImGui::SameLine();
    if (ImGui::Button(u8"画面左へ")) wind.direction = 180.0f;
    ImGui::SliderFloat(u8"揺れの速さ", &wind.frequency, 0.10f, 3, u8"%.2f Hz", clamp);
    ImGui::SliderFloat(u8"風のムラ", &wind.gust, 0, 1, "%.2f", clamp);
    ImGui::SliderFloat(u8"毛先の揺れ", &wind.tipMotion, 0, 1, "%.2f", clamp);
    ImGui::SliderFloat(u8"毛先の遅れ", &wind.tipDelay, 0, 0.55f, u8"%.2f 周期", clamp);
    if (ImGui::Button(u8"髪揺れを初期値に戻す")) wind = HeroineHairWindSettings{};
    ImGui::EndDisabled();
    ImGui::PopID();
}

void PreviewPerformance::drawGaze()
{
    ImGui::Checkbox(u8"プレビューで追従を試す", &testGaze);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip(u8"中央の画面内でカーソルを動かしてください。");
    ImGui::Checkbox(u8"視線追従を有効化", &settings.cursorLook);
    ImGui::SliderFloat(u8"視線の広がり", &settings.gazeSpread, 0, 2, "%.2f m");
    ImGui::SliderFloat(u8"瞳の追従速度", &settings.eyeResponse, 2, 30, "%.1f");
    ImGui::TextUnformatted((!bones[2].empty() && !bones[3].empty()) ? u8"瞳のボーン  利用可" : u8"瞳のボーン  利用不可");
    ImGui::Text(u8"視線  %s ｜ 左右 %.2f° ／ 上下 %.2f°", look.tracking() ? u8"追従中" : u8"待機中",
        XMConvertToDegrees(look.eyeYaw()), XMConvertToDegrees(look.eyePitch()));
    ImGui::Checkbox(u8"頭も追従させる", &settings.headFollow);
    ImGui::SliderFloat(u8"頭の左右の上限", &settings.headYawDegrees, 0, 35, u8"%.1f°");
    ImGui::SliderFloat(u8"頭の上下の上限", &settings.headPitchDegrees, 0, 20, u8"%.1f°");
    ImGui::SliderFloat(u8"頭の追従速度", &settings.headResponse, 1, 12, "%.1f");
    ImGui::SliderFloat(u8"首への回転配分", &settings.neckWeight, 0, 0.5f, "%.2f");
    ImGui::Text(u8"頭  左右 %.2f° ／ 上下 %.2f°",
        XMConvertToDegrees(look.headYaw()), XMConvertToDegrees(look.headPitch()));
}

void PreviewPerformance::init()
{
    settings.load();
    previousSettings = settings;
    std::ifstream input("asset/heroine-look-at.txt");
    look.settings.read(input);
    dialogueLook = look.settings;
    audio.init(false);
    std::ifstream expressions("asset/ai/heroine-expressions.cfg");
    expression.read(expressions);
    std::ifstream gestures("asset/ai/heroine-gestures.cfg");
    gesture.settings.read(gestures);
    std::string keys;
    std::string slot;
    const auto name = DialogueVoice::previewArgument(keys, slot);
    if (!name.empty())
    {
        openLipTab = true;
        if (loadRecording(name) && !keys.empty()) { draftSlot = slot; Dialogue::decodeKeys(keys, line); resetHistory(); }
    }
}

void PreviewPerformance::bind(AnimationModel& model, const std::string& path)
{
    modelPath = path;
    motions = HeroineAnimationAssets::listMotions(path);
    previewLayer = -1;
    failedLayer.clear();
    overlay.reset();
    hair.bind(model);
    expression.bind(model.morphNames());
    look.reset();
    bones.fill({});
    const std::initializer_list<const char*> names[] = {
        { "J_Bip_C_Neck", "Neck", "mixamorig:Neck" },
        { "J_Bip_C_Head", "Head", "mixamorig:Head" },
        { "J_Adj_L_FaceEye", "J_Bip_L_Eye", "LeftEye", "mixamorig:LeftEye" },
        { "J_Adj_R_FaceEye", "J_Bip_R_Eye", "RightEye", "mixamorig:RightEye" }
    };
    aiMatrix4x4 pose;
    for (size_t i = 0; i < bones.size(); ++i)
        for (const auto* name : names[i])
            if (model.boneModelTransform(name, pose)) { bones[i] = name; break; }
    const auto& morphs = model.morphNames();
    auto available = [&](const char* name) { return std::find(morphs.begin(), morphs.end(), name) != morphs.end(); };
    const char* keys[] = { "Fcl_MTH_A", "Fcl_MTH_I", "Fcl_MTH_U", "Fcl_MTH_E", "Fcl_MTH_O" };
    for (size_t i = 0; i < vowels.size(); ++i) vowels[i] = available(keys[i]) ? keys[i] : "";
    if (vowels[0].empty())
        for (const auto* key : { "Fcl_MTH_Large", "JawOpen" })
            if (available(key)) { vowels[0] = key; break; }
    face = { 0, 1.52f, 0 };
}

void PreviewPerformance::captureSettings()
{
    auto fields = [](const TitleSettings& s) {
        const auto& w = s.hairWind;
        return std::tie(s.cursorLook, s.gazeSpread, s.eyeResponse, s.headFollow, s.headYawDegrees,
            s.headPitchDegrees, s.headResponse, s.neckWeight, w.enabled, w.paused, w.strength,
            w.direction, w.frequency, w.gust, w.tipMotion, w.tipDelay);
    };
    if (fields(settings) != fields(previousSettings))
    {
        settingsHistory.record(previousSettings, ImGui::IsAnyItemActive());
        previousSettings = settings;
    }
    if (!ImGui::IsAnyItemActive()) settingsHistory.finish();
}

void PreviewPerformance::restoreSettings(bool redo)
{
    const float strength = settings.audio.lipSyncStrength;
    if (!settingsHistory.step(settings, redo)) return;
    settings.audio.lipSyncStrength = strength;
    previousSettings = settings;
    status = redo ? u8"やり直しました。" : u8"元に戻しました。";
}

void PreviewPerformance::saveSettings()
{
    settingsSaved = false;
    TitleSettings latest;
    if (latest.load())
    {
        latest.cursorLook = settings.cursorLook;
        latest.gazeSpread = settings.gazeSpread;
        latest.eyeResponse = settings.eyeResponse;
        latest.headFollow = settings.headFollow;
        latest.headYawDegrees = settings.headYawDegrees;
        latest.headPitchDegrees = settings.headPitchDegrees;
        latest.headResponse = settings.headResponse;
        latest.neckWeight = settings.neckWeight;
        latest.hairWind = settings.hairWind;
        latest.audio.lipSyncStrength = settings.audio.lipSyncStrength;
        settingsSaved = latest.save();
        if (settingsSaved) settingsHistory.markSaved();
        status = settingsSaved ? u8"保存しました。タイトルの次回起動時に反映します。" : u8"保存できませんでした。";
    }
    else status = u8"既存のタイトル設定を読み込めません。保存を中止しました。";
}

void PreviewPerformance::drawSettings()
{
    if (lipActive && lipItem == TitleAudio::externalItem)
    {
        ImGui::TextWrapped(draftSlot.empty() ? u8"固定会話用  %s" : u8"台詞連携中  /  %s", recording.c_str());
        if (dirty()) ImGui::TextColored(ImVec4(1, 0.8f, 0.4f, 1), u8"未保存  /  %s", status.c_str());
        else if (!status.empty()) ImGui::TextWrapped("%s", status.c_str());
        return;
    }
    // 背景や車両の設定は、保存直前に読み直した値を残す。
    if (ImGui::Button(u8"視線・髪・口パク強度を保存"))
    {
        saveSettings();
    }
    ImGui::SameLine();
    if (ImGui::Button(u8"再読込"))
    {
        if (settings.load())
        {
            settingsHistory.reset();
            previousSettings = settings;
            status = u8"タイトル設定を読み込みました。";
        }
        else status = u8"読み込めませんでした。";
    }
    if (!status.empty()) ImGui::TextWrapped("%s", status.c_str());
    ImGui::Separator();
}

void PreviewPerformance::update(AnimationModel& model, float seconds, FXMMATRIX modelView, PreviewWorkspace::Rect viewport)
{
    if (wasLip && !lipActive) audio.closePreview();
    const bool directed = lipActive && lipItem == TitleAudio::externalItem;
    if (lipActive && loopEnabled && (audio.previewPlaying() || audio.previewFinished()))
    {
        if (audio.previewFinished() || audio.previewSeconds() >= loopEnd || audio.previewSeconds() < loopStart)
        {
            audio.previewAt(lipItem, loopStart);
            audio.playPreview(settings.audio);
        }
    }
    const auto time = directed ? audio.previewSeconds() : 0.0f;
    if (directed)
    {
        const int ms = static_cast<int>(std::lround(time * 1000));
        const int duration = static_cast<int>(std::lround(audio.lipTrack(lipItem).duration * 1000));
        layers = line.layers.sample(ms, duration);
        if (previewLayer >= 0)
        {
            if (previewLayer != 1) layers.upper = 0;
            if (previewLayer != 2) layers.gesture = 0;
            if (previewLayer != 3) layers.gaze = 0;
            if (previewLayer != 4) layers.face = 0;
            if (previewLayer != 5) layers.mouth = 0;
        }
        layers.motion = HeroineAnimationAssets::canonicalMotionName(layers.motion);
        if (!layers.motion.empty() && !model.hasAnimation(layers.motion.c_str()) && layers.motion != failedLayer &&
            !HeroineAnimationAssets::loadMotion(model, layers.motion, modelPath))
            failedLayer = layers.motion;
        const auto perf = Dialogue::evaluatePerformance(line, ms, expression, gesture);
        look.dialogueGaze = perf.gaze;
    }
    else
    {
        previewLayer = -1;
        layers = {};
        gesture.reset();
        look.dialogueGaze = Dialogue::Gaze::player;
    }
    if (lipActive || wasLip || actionSpeaking || wasActionSpeaking)
    {
        mouth.clear();
        if (lipActive || actionSpeaking)
        {
            auto playback = settings.audio;
            if (lipActive && external()) playback.lipSyncStrength = voiceStrength;
            if (lipActive) audio.updateMouth(seconds, playback);
            const auto& pose = actionSpeaking ? mixedMouth : audio.mouthPose();
            if (directed)
                Dialogue::mixFace(mouth, layers, expression.weights(), vowels, pose);
            else
            {
                float opening = pose[0];
                for (size_t i = 1; i < pose.size(); ++i)
                    if (vowels[i].empty()) opening += pose[i];
                    else if (pose[i] > 0) mouth.emplace_back(vowels[i], pose[i]);
                if (!vowels[0].empty()) mouth.emplace_back(vowels[0], std::min(1.0f, opening));
            }
        }
        model.setExpressionMorphs(mouth, directed ? expression.blendWeight() * layers.face : 0);
    }
    wasLip = lipActive;
    const auto right = XMVector3TransformNormal(XMVectorSet(1,0,0,0), XMMatrixInverse(nullptr, modelView));
    hair.settings = settings.hairWind;
    hair.setDirectionReference(XMConvertToDegrees(atan2f(-XMVectorGetZ(right), XMVectorGetX(right))));
    hair.update(seconds);

    auto& config = look.settings;
    config.enabled = settings.cursorLook && testGaze && !lipActive;
    config.eyesEnabled = true;
    config.closeEyesWhenNear = false;
    config.eyeResponse = settings.eyeResponse;
    config.headEnabled = settings.headFollow;
    config.headYawDegrees = settings.headYawDegrees;
    config.headPitchDegrees = settings.headPitchDegrees;
    config.headResponse = settings.headResponse;
    config.neckWeight = settings.neckWeight;
    if (directed)
    {
        config = dialogueLook;
        look.update(0, 0, 2, true, seconds);
        return;
    }
    if (!ImGui::GetCurrentContext()) return;
    const auto& io = ImGui::GetIO();
    const float height = std::max(1.0f, viewport.h);
    const bool valid = !io.WantCaptureMouse && ImGui::IsMousePosValid() && !bones[1].empty()
        && viewport.contains(io.MousePos.x,io.MousePos.y);
    const float x = valid ? (viewport.w - 2 * (io.MousePos.x - viewport.x)) * settings.gazeSpread / height : 0;
    const float y = valid ? (height - 2 * (io.MousePos.y - viewport.y)) * settings.gazeSpread / height : 0;
    look.update(atan2f(x, 2.0f), atan2f(y, hypotf(x, 2.0f)), 2.0f, valid, seconds);
}

void PreviewPerformance::apply(AnimationModel& model, bool useTitleHair)
{
    maskMissing = !model.applyUpperBody(layers);
    aiMatrix4x4 head;
    if (!bones[1].empty() && model.boneModelTransform(bones[1].c_str(), head))
    {
        auto rotate = [&](const std::string& bone, float yaw, float pitch, float roll = 0) {
            if (bone.empty() || (yaw == 0 && pitch == 0 && roll == 0)) return;
            aiVector3D front(-head.a3, -head.b3, -head.c3), up(head.a2, head.b2, head.c2);
            aiVector3D right = (up ^ front).Normalize();
            up = (front ^ right).Normalize();
            aiMatrix4x4 a, b;
            aiMatrix4x4::Rotation(yaw, up, a);
            aiMatrix4x4::Rotation(-pitch, aiMatrix3x3(a) * right, b);
            aiMatrix4x4 c;
            aiMatrix4x4::Rotation(roll, front, c);
            model.rotateBoneModelSpace(bone.c_str(), c * b * a);
        };
        const float neck = bones[0].empty() ? 0 : look.settings.neckWeight;
        const auto pose = Dialogue::headPose(layers, look, gesture);
        rotate(bones[0], pose.yaw * neck, pose.pitch * neck, pose.roll * neck);
        rotate(bones[1], pose.yaw * (1-neck), pose.pitch * (1-neck), pose.roll * (1-neck));
        model.boneModelTransform(bones[1].c_str(), head);
        rotate(bones[2], look.eyeYaw() * layers.gaze, look.eyePitch() * layers.gaze);
        rotate(bones[3], look.eyeYaw() * layers.gaze, look.eyePitch() * layers.gaze);
    }
    if (useTitleHair) hair.apply(model);
    if (overlay.bones || overlay.ghost) model.captureJoints(overlay.after);
}

void PreviewPerformance::drawOverlay(DirectX::FXMMATRIX transform, PreviewWorkspace::Rect viewport, bool interactive)
{
    highlighted.clear();
    if (lipActive && external() && overlay.bones)
    {
        for (const auto& joint : overlay.after)
            highlighted.push_back(UpperBodyBlend::includes(joint.name.c_str(), line.layers.mask));
    }
    overlay.draw(transform, {viewport.x, viewport.y, viewport.w, viewport.h},
        interactive && !draggingAsset(), highlighted);
}

void PreviewPerformance::locateFace(AnimationModel& model, FXMMATRIX world)
{
    aiMatrix4x4 head;
    if (bones[1].empty() || !model.boneModelTransform(bones[1].c_str(), head)) return;
    auto point = XMVectorSet(head.a4, head.b4 + 0.07f, head.c4, 1);
    aiMatrix4x4 left, right;
    if (model.boneModelTransform(bones[2].c_str(), left) && model.boneModelTransform(bones[3].c_str(), right))
        point = XMVectorSet((left.a4 + right.a4) * 0.5f, (left.b4 + right.b4) * 0.5f - 0.035f,
            (left.c4 + right.c4) * 0.5f, 1);
    XMStoreFloat3(&face, XMVector3TransformCoord(point, world));
}

PreviewPerformance::Edit PreviewPerformance::snapshot() const
{
    return { audio.lipTrack(lipItem).overrides, Dialogue::encodeKeys(line),
        external() ? voiceStrength : settings.audio.lipSyncStrength };
}

// 復旧先は現在の音声だけ。別の台詞や差し替えたWAVには適用しない。
std::string PreviewPerformance::voiceSnapshot() const
{
    const auto edit = snapshot();
    std::ostringstream out;
    out << lipItem << ' ' << std::quoted(external() ? recording : "") << ' '
        << std::quoted(external() ? draftSlot : "") << ' ' << (external() ? fingerprint : 0) << '\n'
        << std::setprecision(9) << edit.strength << ' ' << edit.keys << '\n';
    for (int value : edit.shapes)
        out << static_cast<char>('1' + value);
    return out.str();
}

bool PreviewPerformance::restoreVoiceSnapshot(const std::string& data)
{
    std::istringstream in(data);
    int item;
    unsigned long long id;
    std::string name, slot, shapes;
    Edit edit{};
    if (!(in >> item >> std::quoted(name) >> std::quoted(slot) >> id >> edit.strength >> edit.keys >> shapes))
        return false;
    if (item != lipItem || !(edit.strength >= 0 && edit.strength <= 2) ||
        shapes.size() != audio.lipTrack(item).overrides.size() || shapes.find_first_not_of("0123456") != std::string::npos)
        return false;
    if (external() && (name != recording || slot != draftSlot || id != fingerprint))
        return false;
    auto candidate = line;
    if (!Dialogue::decodeKeys(edit.keys, candidate))
        return false;
    for (char value : shapes)
        edit.shapes.push_back(value - '1');

    if (historyItem != lipItem)
        resetHistory();
    history.record(snapshot(), false);
    previous = edit;
    audio.previewAt(lipItem, voiceTime());
    audio.restoreOverrides(lipItem, edit.shapes);
    (external() ? voiceStrength : settings.audio.lipSyncStrength) = edit.strength;
    line = std::move(candidate);
    timeline.clearSelection();
    unsaved = edit.shapes != baseline.shapes || edit.strength != baseline.strength;
    keysDirty = external() && edit.keys != baseline.keys;
    openLipTab = true;
    return true;
}

void PreviewPerformance::resetHistory()
{
    loopStart = 0;
    loopEnd = audio.lipTrack(lipItem).duration;
    loopEnabled = false;
    historyItem = lipItem;
    history.reset();
    previous = baseline = snapshot();
}

void PreviewPerformance::captureEdits()
{
    if (historyItem != lipItem) resetHistory();
    const float strength = external() ? voiceStrength : settings.audio.lipSyncStrength;
    if (previous.strength != strength || previous.shapes != audio.lipTrack(lipItem).overrides
        || previous.keys != Dialogue::encodeKeys(line))
    {
        history.record(std::move(previous), ImGui::IsAnyItemActive());
        previous = snapshot();
        unsaved = previous.shapes != baseline.shapes || strength != baseline.strength;
        keysDirty = external() && previous.keys != baseline.keys;
    }
    if (!ImGui::IsAnyItemActive()) history.finish();
}

void PreviewPerformance::restoreEdit(bool redo)
{
    if (historyItem != lipItem || !history.step(previous, redo)) return;
    audio.previewAt(lipItem, voiceTime());
    audio.restoreOverrides(lipItem, previous.shapes);
    (external() ? voiceStrength : settings.audio.lipSyncStrength) = previous.strength;
    Dialogue::decodeKeys(previous.keys, line);
    timeline.clearSelection();
    unsaved = previous.shapes != baseline.shapes || previous.strength != baseline.strength;
    keysDirty = external() && previous.keys != baseline.keys;
    status = redo ? u8"やり直しました。" : u8"元に戻しました。";
}

void PreviewPerformance::importWave()
{
    if (dirty()) { status = u8"台詞を切り替える前に保存してください。"; return; }
    std::string name;
    if (DialogueVoice::browse(name, status)) loadRecording(name);
}

void PreviewPerformance::copyKeys()
{
    const auto keys = Dialogue::encodeKeys(line);
    ImGui::SetClipboardText(keys.c_str());
    // Copying to the clipboard does not save the draft.
    history.finish();
    status = keysDirty ? u8"コピーしました。Ctrl+Sで下書きを保存できます。" : u8"会話エディタで「演出を貼り付け」→「保存」してください。";
}

void PreviewPerformance::saveVoice()
{
    const auto& track = audio.lipTrack(lipItem);
    if (track.duration <= 0) { status = u8"音声がありません。"; return; }
    if (!external())
    {
        if (!audio.saveLipSync()) { status = u8"母音の補正を保存できません。"; return; }
        saveSettings();
        if (!settingsSaved) return;
    }
    else
    {
        if (!DialogueVoice::save(recording, fingerprint, track, voiceStrength))
        { status = u8"母音の補正を保存できません。"; return; }
        if (!DialogueVoice::saveDraft(recording, draftSlot, fingerprint, Dialogue::encodeKeys(line)))
        {
            status = u8"母音を保存しましたが、演出の下書きは保存できません。";
            return;
        }
    }
    status = !external() ? u8"口パクを保存しました。" : draftSlot.empty()
        ? u8"補正と下書きを保存。会話への反映は「演出をコピー」から。"
        : u8"保存しました。会話エディタで「下書きを反映」を押してください。";
    baseline = snapshot();
    history.markSaved();
    unsaved = keysDirty = false;
}

void PreviewPerformance::recoverKeys()
{
    if (!external()) return;
    std::string keys;
    if (!DialogueVoice::readDraft(recording, draftSlot, fingerprint, keys) || !Dialogue::decodeKeys(keys, line))
    { status = u8"この音声に対応する下書きがありません。"; return; }
    timeline.clearSelection();
    editingKeys = true;
    status = u8"演出の下書きを復元しました。";
}

void PreviewPerformance::markLoop(bool start)
{
    if (start) loopStart = voiceTime();
    else loopEnd = voiceTime();
    if (loopEnabled) validateLoop();
}

void PreviewPerformance::validateLoop()
{
    const float duration = audio.lipTrack(lipItem).duration;
    loopEnd = std::min(loopEnd, duration);
    if (loopEnd - loopStart < 0.05f)
    {
        loopEnabled = false;
        status = u8"終点は始点より50ms以上後に設定してください。";
    }
}

void PreviewPerformance::transport(int command)
{
    const float time = voiceTime();
    if (command == 0 && !audio.previewPlaying())
    {
        if (loopEnabled && (time < loopStart || time >= loopEnd)) audio.previewAt(lipItem, loopStart);
        audio.playPreview(settings.audio);
    }
    else audio.previewAt(lipItem, command == -1 ? 0 : command == 1 ? audio.lipTrack(lipItem).duration : time + command * 0.001f);
}

void PreviewPerformance::keyCommand(int command)
{
    if (!keyMode()) return;
    const int ms = static_cast<int>(std::lround(voiceTime() * 1000));
    const auto lane = static_cast<Dialogue::Track>(timeline.lane);
    if (command == 0 && !timeline.selected.empty())
    {
        if (!timeline.erase(line)) return;
    }
    else if (command == 0)
    {
        const auto item = std::find_if(line.keys.begin(), line.keys.end(), [&](const Dialogue::Key& k) {
            return k.ms == ms && k.track == lane;
        });
        if (item == line.keys.end()) return;
        line.keys.erase(item);
    }
    else if (command == 1)
    {
        timeline.clearSelection();
        if (!Dialogue::setKey(line, { ms, lane, timeline.values[timeline.lane] })) return;
    }
    else
    {
        const Dialogue::Key* target = nullptr;
        for (const auto& k : line.keys)
        {
            if (k.track != lane || k.ms > audio.lipTrack(lipItem).duration * 1000) continue;
            if (command < 0 && k.ms < ms) target = &k;
            if (command > 0 && k.ms > ms) { target = &k; break; }
        }
        if (!target) return;
        timeline.clearSelection();
        timeline.values[timeline.lane] = target->value;
        audio.previewAt(lipItem, target->ms * 0.001f);
        return;
    }
    audio.previewAt(lipItem, ms * 0.001f);
    status = u8"演出を編集中";
}
