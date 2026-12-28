#include "framework/main.h"
#include "editor/preview/PreviewInspector.h"
#include "editor/preview/PreviewPanel.h"
#include "editor/preview/PreviewCamera.h"
#include "editor/ToonPanel.h"
#include "graphics/toon/ToonPreset.h"
#include "editor/preview/timeline/TimelineEditor.h"
#include "imgui/imgui.h"
#include "editor/preview/timeline/CurveEditor.h"

namespace
{
    constexpr ImGuiSliderFlags sliderFlags = ImGuiSliderFlags_AlwaysClamp;

    bool hasExtraMorph(const std::string& name, const std::vector<MorphTarget>& extras,
                       const MorphTarget* except = nullptr)
    {
        return std::any_of(extras.begin(), extras.end(),
                           [&](const MorphTarget& morph) { return &morph != except && morph.name == name; });
    }

    // -1 はモーフを加えないニュートラル姿勢として扱う。
    void selectMorph(const char* label, int& index, const std::vector<std::string>& morphs, bool allowNeutral,
                     const std::vector<MorphTarget>* extras = nullptr)
    {
        if (!ImGui::BeginCombo(label, index < 0 ? u8"標準" : morphs[index].c_str()))
            return;

        if (allowNeutral && ImGui::Selectable(u8"標準", index < 0))
            index = -1;

        for (int i = 0; i < static_cast<int>(morphs.size()); ++i)
        {
            if (extras && hasExtraMorph(morphs[i], *extras))
                continue;

            ImGui::PushID(i);
            if (ImGui::Selectable(morphs[i].c_str(), i == index))
                index = i;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    void editExpressionTiming(float& start, float& peak, float& end, float duration)
    {
        if (ImGui::SliderFloat(u8"開始", &start, 0.0f, duration, "%.3f s", sliderFlags))
        {
            peak = fmaxf(peak, start);
            end = fmaxf(end, peak);
        }
        if (ImGui::SliderFloat(u8"ピーク", &peak, 0.0f, duration, "%.3f s", sliderFlags))
        {
            start = fminf(start, peak);
            end = fmaxf(end, peak);
        }
        if (ImGui::SliderFloat(u8"終了", &end, 0.0f, duration, "%.3f s", sliderFlags))
        {
            peak = fminf(peak, end);
            start = fminf(start, peak);
        }
    }

    // 同じキーが二重に加算されないよう、使用中のキーを候補から外す。
    void editExtraMorphs(PreviewControls& controls, const std::vector<std::string>& morphs,
                         const PreviewTimeline& timeline)
    {
        auto& extras = controls.extraMorphs;
        const auto& main = morphs[controls.morphIndex];
        int removeIndex = -1;
        for (int i = 0; i < static_cast<int>(extras.size()); ++i)
        {
            auto& extra = extras[i];
            ImGui::PushID(i);
            if (ImGui::BeginCombo(u8"追加キー", extra.name.c_str()))
            {
                for (const auto& name : morphs)
                {
                    if (name != main && !hasExtraMorph(name, extras, &extra) &&
                        ImGui::Selectable(name.c_str(), name == extra.name))
                        extra.name = name;
                }
                ImGui::EndCombo();
            }

            editExpressionTiming(extra.start, extra.peak, extra.end, timeline.duration);
            CurveEditor::draw(u8"補間", extra.curve, u8"この表情の開始からピーク、ピークから終了までの変化を調整");
            ImGui::SetNextItemWidth(105.0f);
            ImGui::SliderFloat(u8"キーの強さ", &extra.weight, 0.0f, 1.0f, "%.2f", sliderFlags);
            ImGui::SameLine();
            if (ImGui::SmallButton(u8"削除"))
                removeIndex = i;
            ImGui::PopID();
        }
        if (removeIndex >= 0)
            extras.erase(extras.begin() + removeIndex);

        const auto available = std::find_if(morphs.begin(), morphs.end(), [&](const std::string& name) {
            return name != main && !hasExtraMorph(name, extras);
        });
        const bool canAdd = available != morphs.end() && extras.size() < MorphTarget::maxExtraTargets;
        ImGui::BeginDisabled(!canAdd);
        if (ImGui::Button(u8"表情キーを追加") && canAdd)
            extras.push_back(
                {*available, 1.0f, timeline.faceStart, timeline.facePeak, timeline.faceEnd, timeline.faceCurve});
        ImGui::EndDisabled();
    }

    void drawMotion(PreviewTimeline& timeline, PreviewControls& controls, const std::function<double()>& clipDuration)
    {
        ImGui::BeginDisabled(controls.clipName.empty());
        ImGui::Checkbox(u8"バインドポーズ", &controls.bindPose);
        ImGui::EndDisabled();
        ImGui::TextWrapped(u8"モーション  %s", controls.clipName.empty() ? u8"未選択" : controls.clipName.c_str());
        ImGui::TextDisabled(u8"クリップ長  %.2f s", clipDuration());
        const int index = timeline.selection.primary();
        if (timeline.selection.items().size() > 1)
        {
            ImGui::Text(u8"%d 本選択中", static_cast<int>(timeline.selection.items().size()));
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip(u8"まとめて移動・複製・削除できます");
        }
        else if (index >= 0 && index < static_cast<int>(timeline.clips.size()))
        {
            const auto clip = timeline.clips[index];
            ImGui::BeginDisabled(timeline.clipLocked(clip.voice));
            ImGui::SeparatorText(u8"選択クリップ");
            ImGui::TextWrapped("%s", clip.voice ? controls.performance.audioLabel(clip.name) : clip.name.c_str());
            float start = clip.start, sourceStart = clip.offset, length = clip.length;
            if (ImGui::DragFloat(u8"開始", &start, 0.01f, 0, Sequence::limit, "%.3f s", sliderFlags))
                TimelineEditor::commitClip(timeline, controls, index, Sequence::edit(clip, 0, start));
            if (ImGui::DragFloat(u8"素材の始点", &sourceStart, 0.01f, 0, clip.source, "%.3f s", sliderFlags))
                TimelineEditor::commitClip(timeline, controls, index,
                                           Sequence::edit(clip, -1, clip.start + sourceStart - clip.offset));
            if (ImGui::DragFloat(u8"使用時間", &length, 0.01f, Sequence::minimum, clip.source, "%.3f s", sliderFlags))
                TimelineEditor::commitClip(timeline, controls, index, Sequence::edit(clip, 1, clip.start + length));
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip(u8"元の長さ  %.3f s", clip.source);
            CurveEditor::draw(u8"フェード", timeline.clips[index].fadeIn,
                              u8"前のクリップと重なる区間で、このクリップの重みを調整");
            ImGui::EndDisabled();
        }
        ImGui::BeginDisabled(timeline.timingLocked());
        if (ImGui::Button(u8"尺を合わせる"))
        {
            const float length =
                timeline.clips.empty() ? static_cast<float>(clipDuration()) : Sequence::end(timeline.clips);
            timeline.duration = fmaxf(0.5f, fminf(Sequence::limit, length));
            TimelineEditor::resizeTimeline(timeline, controls);
        }
        ImGui::EndDisabled();
        if (controls.motionStatus)
            ImGui::TextWrapped("%s", controls.motionStatus);
    }

    void drawExpression(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs)
    {
        if (morphs.empty())
        {
            ImGui::TextWrapped(u8"表情モーフがありません。シェイプキーを含めて再出力してください。");
            ImGui::BeginDisabled();
            ImGui::Button(u8"表情キーを追加");
            ImGui::EndDisabled();
        }
        else
        {
            selectMorph(u8"基本表情", controls.baseMorphIndex, morphs, true);
            selectMorph(u8"表情キー", controls.morphIndex, morphs, false, &controls.extraMorphs);
            CurveEditor::draw(u8"補間", timeline.faceCurve, u8"開始からピーク、ピークから終了までの変化を調整");
            editExpressionTiming(timeline.faceStart, timeline.facePeak, timeline.faceEnd, timeline.duration);
            ImGui::SliderFloat(u8"強さ", &timeline.faceStrength, 0.0f, 1.0f, "%.3f", sliderFlags);
            ImGui::Separator();
            editExtraMorphs(controls, morphs, timeline);
        }
    }

    void drawLipSync(PreviewPerformance& performance, PreviewCamera& camera)
    {
        if (performance.openLipTab)
        {
            camera.reset();
            camera.distance = 0.68f;
            camera.pitch = 0;
            performance.focusFace = true;
            performance.openLipTab = false;
        }
        performance.lipActive = true;
        performance.drawSettings();
        if (ImGui::Button(u8"口元を拡大"))
        {
            camera.reset();
            camera.distance = 0.68f;
            camera.pitch = 0;
            performance.focusFace = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"全身に戻す"))
        {
            camera.reset();
            performance.focusFace = false;
        }
        performance.drawLip();
    }

    void drawAppearance(PreviewControls& controls, ToonSettings& shader)
    {
        if (ImGui::Button(u8"本編設定を読込"))
            controls.shaderStatus =
                ToonPreset::loadAppearance(shader) ? "Game preset loaded." : "No valid game preset.";
        ImGui::SameLine();
        if (ImGui::Button(u8"本編に保存"))
            controls.shaderStatus =
                ToonPreset::saveAppearance(shader) ? "Game preset saved." : "Could not save game preset.";

        if (controls.shaderStatus)
            ImGui::TextWrapped("%s", controls.shaderStatus);

        ImGui::Indent();
        ToonPanel::editAppearance(shader);
    }
}

namespace PreviewInspector
{
    void draw(PreviewTimeline& timeline, PreviewControls& controls, PreviewCamera& camera, ToonSettings& shader,
              const std::vector<std::string>& morphs, const std::function<double()>& clipDuration)
    {
        if (controls.workspace.begin(PreviewWorkspace::Inspector, controls))
        {
            ImGui::PushItemWidth(-102.0f);
            auto& performance = controls.performance;
            if (ImGui::BeginTabBar("PerformanceTabs"))
            {
                if (ImGui::BeginTabItem(u8"動作", nullptr, controls.openMotionTab ? ImGuiTabItemFlags_SetSelected : 0))
                {
                    controls.openMotionTab = false;
                    controls.activeTab = InspectorTab::Motion;
                    drawMotion(timeline, controls, clipDuration);
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem(u8"部位"))
                {
                    controls.activeTab = InspectorTab::Parts;
                    controls.parts.draw();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"表情"))
                {
                    controls.activeTab = InspectorTab::Expression;
                    ImGui::BeginDisabled(timeline.locked[PreviewTimeline::Expression]);
                    drawExpression(timeline, controls, morphs);
                    ImGui::EndDisabled();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"口パク", nullptr,
                                        performance.openLipTab ? ImGuiTabItemFlags_SetSelected : 0))
                {
                    controls.activeTab = InspectorTab::LipSync;
                    drawLipSync(performance, camera);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"視線"))
                {
                    controls.activeTab = InspectorTab::Gaze;
                    performance.drawSettings();
                    performance.drawGaze();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"髪"))
                {
                    controls.activeTab = InspectorTab::Hair;
                    performance.drawSettings();
                    performance.drawHair();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"衣装"))
                {
                    controls.activeTab = InspectorTab::Skirt;
                    HeroineSkirtPanel::draw(controls.skirt);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"演出"))
                {
                    controls.activeTab = InspectorTab::Effect;
                    ImGui::BeginDisabled(timeline.locked[PreviewTimeline::Effect]);
                    ImGui::SliderFloat(u8"開始", &timeline.effectStart, 0.0f, timeline.duration, "%.3f s", sliderFlags);
                    ImGui::SliderFloat(u8"左右位置", &controls.effectX, -2.0f, 2.0f, "%.2f", sliderFlags);
                    ImGui::SliderFloat(u8"高さ", &controls.effectHeight, 0.0f, 2.0f, "%.2f", sliderFlags);
                    ImGui::EndDisabled();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"質感"))
                {
                    controls.activeTab = InspectorTab::Appearance;
                    drawAppearance(controls, shader);
                    ImGui::Unindent();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::PopItemWidth();
        }
        ImGui::End();
    }
}
