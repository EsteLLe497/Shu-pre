// =========================================================
// ファイルの情報[LabLightPanel.h]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#pragma once

#include "editor/graphicsLab/LabLightSettings.h"
#include "imgui/imgui.h"

namespace LabLightPanel
{
    inline void drawLighting(LabLightSettings& settings)
    {
        ImGui::Checkbox(u8"太陽光", &settings.sunEnabled);
        ImGui::SliderFloat(u8"方位", &settings.yaw, -180, 180, "%.0f deg");
        ImGui::SliderFloat(u8"仰角", &settings.pitch, 8, 85, "%.0f deg");
        ImGui::ColorEdit3(u8"太陽色", settings.sun, ImGuiColorEditFlags_NoInputs);
        ImGui::SliderFloat(u8"太陽強度", &settings.sunPower, 0, 9);
        ImGui::Checkbox(u8"環境光", &settings.ambientEnabled);
        ImGui::ColorEdit3(u8"環境光色", settings.ambient, ImGuiColorEditFlags_NoInputs);
        ImGui::SliderFloat(u8"環境光強度", &settings.ambientPower, 0, 2);
        ImGui::Checkbox(u8"シャドウマップ", &settings.shadows);
        ImGui::SliderFloat(u8"影の強度", &settings.shadowStrength, 0, 1);
        ImGui::SliderFloat(u8"影の柔らかさ", &settings.shadowSoftness, 0, 4);
        ImGui::SliderFloat(u8"葉の透過光", &settings.leafTransmission, 0, 1.65f);
        ImGui::Checkbox(u8"木漏れ日の光芒", &settings.groveRays);
        if (settings.groveRays)
            ImGui::SliderFloat(u8"光芒の強さ", &settings.groveStrength, 0, 1.5f);
    }

    inline void drawAtmosphere(LabLightSettings& settings)
    {
        ImGui::Checkbox(u8"青空と雲", &settings.atmosphere);
        ImGui::Checkbox(u8"距離フォグ", &settings.fogEnabled);
        ImGui::ColorEdit3(u8"フォグ色", settings.fog, ImGuiColorEditFlags_NoInputs);
        ImGui::SliderFloat(u8"フォグ開始距離", &settings.fogStart, 0, 85);
        ImGui::SliderFloat(u8"フォグ密度", &settings.fogDensity, 0, 0.12f, "%.3f");
        ImGui::Checkbox(u8"高さで薄まる霞", &settings.aerialHaze);
        if (settings.aerialHaze)
        {
            ImGui::SliderFloat(u8"霞の高さ減衰", &settings.hazeFalloff, 0.002f, 0.15f, "%.3f /m");
            ImGui::SliderFloat(u8"太陽側の霞の明るさ", &settings.hazeSun, 0, 3);
            ImGui::SliderFloat(u8"霞の明るさ", &settings.hazeBrightness, 0.3f, 2);
        }
        ImGui::Checkbox(u8"HDRと色調整", &settings.hdr);
        ImGui::SliderFloat("Exposure", &settings.exposure, -3, 3, "%.2f EV");
        ImGui::SliderFloat(u8"彩度", &settings.saturation, 0, 2);
        ImGui::SliderFloat(u8"コントラスト", &settings.contrast, 0.4f, 1.7f);
    }

    inline void drawPost(LabLightSettings& settings)
    {
        ImGui::Checkbox(u8"アンビエントオクルージョン", &settings.ambientOcclusion);
        if (settings.ambientOcclusion)
        {
            ImGui::SliderFloat(u8"遮蔽の強さ", &settings.aoStrength, 0, 1.5f);
            ImGui::SliderFloat(u8"遮蔽の半径", &settings.aoRadius, 0.2f, 3.0f, "%.2f m");
            ImGui::SliderFloat(u8"遮蔽が消える距離", &settings.aoDistance, 10, 150, "%.0f m");
        }
        ImGui::Checkbox(u8"ブルーム", &settings.bloom);
        if (settings.bloom)
        {
            ImGui::SliderFloat(u8"にじみの強さ", &settings.bloomStrength, 0, 1);
            ImGui::SliderFloat(u8"にじみのしきい値", &settings.bloomThreshold, 0.2f, 3.0f);
        }
        ImGui::Checkbox(u8"色調補正", &settings.grading);
        if (settings.grading)
        {
            ImGui::SliderFloat(u8"日向と日陰の色分け", &settings.splitTone, 0, 1.5f);
            ImGui::SliderFloat(u8"緑のくすみ", &settings.olive, 0, 1);
            ImGui::SliderFloat(u8"周辺減光", &settings.vignette, 0, 0.8f);
        }
        if (!settings.hdr && settings.bloom)
            ImGui::TextWrapped(u8"ブルームは HDR が有効なときだけ働きます。");
    }
}
