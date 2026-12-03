// =========================================================
// ファイルの情報[TitleEditor.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "main.h"
#include "renderer.h"
#include "Title.h"
#include "TitleTrain.h"
#include "Heroine.h"
#include "Game.h"
#include "manager.h"
#include "ToonPanel.h"
#include "imgui/imgui.h"

namespace
{
    void editVector(const char* label, Vector3& value, float step, float low, float high)
    {
        float components[] = { value.x, value.y, value.z };
        if (ImGui::DragFloat3(label, components, step, low, high, "%.3f", ImGuiSliderFlags_AlwaysClamp))
            value = { components[0], components[1], components[2] };
    }

    void editTransform(const char* name, TitleTransform& transform)
    {
        if (!ImGui::CollapsingHeader(name, ImGuiTreeNodeFlags_DefaultOpen)) return;
        ImGui::PushID(name);
        editVector("Position", transform.position, 0.005f, -10000, 10000);
        editVector("Rotation (deg)", transform.rotation, 0.25f, -36000, 36000);
        editVector("Scale", transform.scale, 0.005f, 0.001f, 1000);
        ImGui::PopID();
    }
}

// =========================================================
// UnityのInspector同様に数値を編集し、そのフレームの描画へ反映
// =========================================================
void Title::drawEditor()
{
    const auto& io = ImGui::GetIO();
    ImGui::GetForegroundDrawList()->AddText({ 16, io.DisplaySize.y - 28 },
        IM_COL32(245, 245, 245, 255), "F1: Title Inspector   |   Enter: Start game");

    // テキスト入力の確定Enterで誤ってゲームへ遷移しない。
    if (!changingScene && !io.WantTextInput && !ImGui::IsAnyItemActive()
        && GetFocus() == GetWindow() && ImGui::IsKeyPressed(ImGuiKey_Enter, false))
    {
        changingScene = true;
        Manager::ChangeScene<Game>(0.0f);
    }
    if (!editorOpen) return;
    ImGui::SetNextWindowPos({ 16, 16 }, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize({ 410, 690 }, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Title Inspector", &editorOpen))
    {
        ImGui::TextWrapped("Drag values / Ctrl+click to type. Units: meters, degrees.");
        editTransform("Train interior", settings.train);
        editTransform("Heroine", settings.heroine);
        if (ImGui::CollapsingHeader("Player viewpoint", ImGuiTreeNodeFlags_DefaultOpen))
        {
            editVector("Eye position", settings.cameraPosition, 0.005f, -10000, 10000);
            ImGui::DragFloat("Pitch (deg)", &settings.cameraRotation.x, 0.1f, -89, 89, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::DragFloat("Yaw (deg)", &settings.cameraRotation.y, 0.1f, -36000, 36000, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::DragFloat("Roll (deg)", &settings.cameraRotation.z, 0.1f, -89, 89, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("Field of view", &settings.fieldOfView, 15, 100, "%.1f deg");
        }
        if (ImGui::CollapsingHeader("Cursor gaze", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::Checkbox("Follow cursor (eyes / head)", &settings.cursorLook);
            ImGui::SliderFloat("Gaze spread", &settings.gazeSpread, 0, 2, "%.2f m");
            ImGui::SliderFloat("Eye response", &settings.eyeResponse, 2, 30, "%.1f");
            ImGui::TextUnformatted(heroine->eyesReady() ? "Eye bones: ready" : "Eye bones: unavailable");
            ImGui::Text("Gaze: %s | yaw %.2f / pitch %.2f deg", heroine->lookAt().tracking() ? "tracking" : "idle",
                XMConvertToDegrees(heroine->lookAt().eyeYaw()), XMConvertToDegrees(heroine->lookAt().eyePitch()));
            ImGui::Checkbox("Head follows cursor", &settings.headFollow);
            ImGui::SliderFloat("Head yaw limit", &settings.headYawDegrees, 0, 35, "%.1f deg");
            ImGui::SliderFloat("Head pitch limit", &settings.headPitchDegrees, 0, 20, "%.1f deg");
            ImGui::SliderFloat("Head response", &settings.headResponse, 1, 12, "%.1f");
            ImGui::SliderFloat("Neck share", &settings.neckWeight, 0, 0.5f, "%.2f");
            ImGui::Text("Head: yaw %.2f / pitch %.2f deg",
                XMConvertToDegrees(heroine->lookAt().headYaw()), XMConvertToDegrees(heroine->lookAt().headPitch()));
        }
        if (ImGui::CollapsingHeader("Character appearance (session only)"))
            ToonPanel::editAppearance(heroine->toonSettings());
        if (ImGui::Button("Save layout")) status = settings.save() ? "Layout saved." : "Save failed.";
        ImGui::SameLine();
        if (ImGui::Button("Load layout")) status = settings.load() ? "Layout loaded." : "No valid layout file.";
        ImGui::SameLine();
        if (ImGui::Button("Reset layout")) { settings = TitleSettings{}; status = "Default layout restored."; }
        ImGui::TextWrapped("%s", status.c_str());
        if (!train->ready()) ImGui::TextUnformatted("ERROR: train_inside.fbx could not be loaded.");
        else if (train->missingTextures()) ImGui::Text("Missing train textures: %u", train->missingTextures());
        if (!sittingReady) ImGui::TextUnformatted("ERROR: heroine Sitting is unavailable.");
        if (changingScene) ImGui::TextUnformatted("Starting game...");
    }
    ImGui::End();
    applySettings();
}
