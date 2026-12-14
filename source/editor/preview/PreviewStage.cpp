#include "framework/main.h"
#include "editor/preview/PreviewStage.h"
#include "editor/preview/PreviewPanel.h"
#include "editor/preview/PreviewCamera.h"
#include "imgui/imgui.h"

namespace
{
    constexpr ImGuiSliderFlags sliderFlags = ImGuiSliderFlags_AlwaysClamp;
}

namespace PreviewStage
{
    void draw(PreviewControls& controls, PreviewCamera& camera)
    {
        if (controls.workspace.begin(PreviewWorkspace::Stage, controls))
        {
            ImGui::SeparatorText(u8"ステージ");
            ImGui::Checkbox(u8"グリッド", &controls.showGrid);
            ImGui::SameLine();
            ImGui::Checkbox(u8"XYZ 軸", &controls.showWorldAxes);
            ImGui::BeginDisabled(!controls.showGrid);
            ImGui::SetNextItemWidth(-72);
            ImGui::SliderFloat(u8"間隔", &controls.gridSpacing, 0.05f, 1.0f, "%.2f m", sliderFlags);
            ImGui::EndDisabled();
            controls.performance.overlay.controls();
            ImGui::SeparatorText(u8"カメラ");
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip(u8"右ドラッグで回転 / 中ドラッグで移動\nホイールで拡縮 / F で全身表示");
            if (ImGui::Button(u8"全身"))
            {
                camera.reset();
                controls.performance.focusFace = false;
            }
            ImGui::SameLine();
            if (ImGui::Button(u8"顔・口元"))
            {
                camera.reset();
                camera.distance = 0.68f;
                camera.pitch = 0;
                controls.performance.focusFace = true;
            }
            ImGui::SameLine();
            if (ImGui::Button(u8"側面"))
                camera.yaw = XM_PIDIV2;
            ImGui::SameLine();
            if (ImGui::Button(u8"正面"))
                camera.yaw = 0;
            if (ImGui::CollapsingHeader(u8"詳細設定"))
            {
                ImGui::SliderAngle(u8"左右", &camera.yaw);
                ImGui::SliderAngle(u8"上下", &camera.pitch, -25.0f, 65.0f);
                ImGui::SliderFloat(u8"距離", &camera.distance, PreviewCamera::minDistance, PreviewCamera::maxDistance,
                                   "%.2f", sliderFlags);
                ImGui::SliderFloat(u8"注視点", &camera.lookHeight, 0.0f, 2.5f, "%.2f", sliderFlags);
                if (ImGui::Button(u8"初期位置"))
                {
                    camera.reset();
                    controls.performance.focusFace = false;
                }
            }

        }
        ImGui::End();
    }
}
