// =========================================================
// ファイルの情報[PreviewPanel.cpp]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#include "framework/main.h"
#include "editor/preview/PreviewPanel.h"
#include "editor/preview/PreviewCamera.h"
#include "editor/preview/PreviewAssetBrowser.h"
#include "editor/preview/PreviewStage.h"
#include "editor/preview/PreviewInspector.h"
#include "editor/preview/PreviewMenu.h"
#include "editor/preview/timeline/TimelineActions.h"
#include "editor/preview/timeline/TimelineEditor.h"
#include "editor/preview/timeline/TimelineRenderer.h"
#include "imgui/imgui.h"

namespace
{
    void pushPanelStyle()
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 2.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, IM_COL32(160, 179, 198, 255));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(21, 26, 35, 246));
        ImGui::PushStyleColor(ImGuiCol_TitleBgActive, IM_COL32(36, 57, 74, 255));
        ImGui::PushStyleColor(ImGuiCol_TabSelected, IM_COL32(30, 104, 119, 255));
        ImGui::PushStyleColor(ImGuiCol_SliderGrab, IM_COL32(102, 205, 204, 255));
    }

    void popPanelStyle()
    {
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(3);
    }
}

// =========================================================
// 描画用の状態を編集し、モデル再読み込みの要求を返す
// =========================================================
bool PreviewPanel::draw(PreviewTimeline& timeline, PreviewControls& controls, PreviewCamera& camera,
                        ToonSettings& shader, const std::vector<std::string>& morphs,
                        const std::function<bool(const std::string&)>& selectMotion,
                        const std::function<double()>& clipDuration)
{
    if (camera.mouseOverViewport() && ImGui::IsKeyChordPressed(ImGuiKey_F) && !ImGui::GetIO().WantTextInput)
        controls.performance.focusFace = false;
    PreviewMenu::draw(timeline, controls, camera, shader, morphs, selectMotion);
    if (controls.performance.openLipTab)
        controls.openMotionTab = false;
    controls.workspace.frame(controls);

    // メニューの操作が終わった時点を基準に、1フレームの編集を履歴にまとめる。
    auto before = TimelineActions::captureAction(timeline, controls, morphs);
    TimelineEditor::handleShortcuts(timeline, controls);

    pushPanelStyle();
    bool reload = false;
    if (controls.workspace.visible(PreviewWorkspace::Assets))
        reload = PreviewAssetBrowser::draw(controls, morphs, selectMotion, timeline.locked[PreviewTimeline::Motion]);
    if (controls.workspace.visible(PreviewWorkspace::Stage))
        PreviewStage::draw(controls, camera);
    if (controls.workspace.visible(PreviewWorkspace::Inspector))
    {
        controls.performance.lipActive = false;
        PreviewInspector::draw(timeline, controls, camera, shader, morphs, clipDuration);
        if (controls.openMotionTab)
        {
            controls.activeTab = InspectorTab::Motion;
            controls.performance.lipActive = false;
        }
        else if (controls.activeTab == InspectorTab::LipSync)
            controls.performance.lipActive = true;
    }

    // 素材側が更新したドラッグ情報を同じフレームのタイムラインで受け取る。
    controls.performance.updateAssetDrag();
    controls.performance.captureSettings();
    if (controls.workspace.visible(PreviewWorkspace::Timeline))
        TimelineRenderer::draw(timeline, controls, morphs, selectMotion, clipDuration);
    if (controls.performance.lipActive)
        controls.performance.captureEdits();
    else
        TimelineActions::recordHistory(before, timeline, controls, morphs);

    if (controls.performance.lipActive && controls.performance.syncBody)
    {
        timeline.playing = false;
        timeline.seek(controls.performance.voiceTime());
    }
    popPanelStyle();
    return reload;
}
