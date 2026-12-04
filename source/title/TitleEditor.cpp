// =========================================================
// ファイルの情報[TitleEditor.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/Title.h"
#include "title/TitleTrain.h"
#include "title/TitleLandscape.h"
#include "heroine/Heroine.h"
#include "scenes/Game.h"
#include "framework/manager.h"
#include "editor/ToonPanel.h"
#include "editor/ResizablePanel.h"
#include "imgui/imgui.h"
#include <cfloat>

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
    static ResizablePanel panel({ 410, 690 });
    ImGui::SetNextWindowSizeConstraints({ 300, 180 }, { FLT_MAX, FLT_MAX });
    if (panel.begin("Title Inspector", &editorOpen))
    {
        ImGui::TextWrapped("Drag values / Ctrl+click to type. Units: meters, degrees.");
        if (ImGui::CollapsingHeader("Window landscape", ImGuiTreeNodeFlags_DefaultOpen))
        {
            ImGui::SliderFloat("Train speed", &settings.landscapeSpeed, -40, 40, "%.1f m/s");
            ImGui::Checkbox("Pause scenery", &settings.landscapePaused);
            ImGui::SliderFloat("Evening time", &settings.eveningHour, 16, 19.5f, "%.2f h");
            ImGui::SliderFloat("Window horizon", &settings.landscapeHorizonPitch, -5, 25, "%.1f deg");
            ImGui::Text("Speed: %.1f km/h", fabsf(settings.landscapeSpeed) * 3.6f);
            if (landscape && landscape->missingModels())
                ImGui::Text("Missing landscape resources: %u", landscape->missingModels());
        }
        if (ImGui::CollapsingHeader("Train sway", ImGuiTreeNodeFlags_DefaultOpen))
        {
            auto& motion = settings.trainMotion;
            ImGui::Checkbox("Enable train sway", &motion.enabled);
            ImGui::SameLine();
            ImGui::Checkbox("Freeze sway", &motion.paused);
            ImGui::SliderFloat("Sway strength", &motion.strength, 0, 3, "%.2f");
            ImGui::SliderFloat("Carriage roll", &motion.bodyRoll, 0, 1.5f, "%.2f deg");
            ImGui::SliderFloat("Carriage heave", &motion.bodyHeave, 0, 0.06f, "%.3f m");
            ImGui::SliderFloat("Passenger head sway", &motion.eyeSway, 0, 1.5f, "%.2f deg");
            ImGui::SliderFloat("Fine eye vibration", &motion.eyeJitter, 0, 0.3f, "%.3f deg");
            ImGui::SliderFloat("Sway frequency", &motion.frequency, 0.25f, 2, "%.2f x");
            ImGui::SliderFloat("Rail joint impact", &motion.railImpact, 0, 2, "%.2f");
            ImGui::TextWrapped("Speed-linked sway. Layout values stay at their authored positions.");
        }
        if (ImGui::CollapsingHeader("Sun shafts & dust", ImGuiTreeNodeFlags_DefaultOpen))
        {
            auto& air = settings.atmosphere;
            ImGui::Checkbox("Sun shafts", &air.shaftsEnabled);
            ImGui::SameLine();
            ImGui::Checkbox("Floating dust", &air.dustEnabled);
            ImGui::Checkbox("High quality (half resolution)", &air.highQuality);
            ImGui::Checkbox("Freeze air", &air.paused);
            ImGui::SliderFloat("Shaft strength", &air.shaftStrength, 0, 4, "%.2f");
            ImGui::SliderFloat("Air density", &air.airDensity, 0.01f, 0.3f, "%.3f");
            ImGui::SliderFloat("Forward scattering", &air.forwardScattering, 0, 0.8f, "%.2f");
            ImGui::SliderFloat("Light range", &air.maxDistance, 2, 20, "%.1f m");
            ImGui::SliderInt("Dust count", &air.dustCount, 0, 1600);
            ImGui::SliderFloat("Dust size", &air.dustSize, 0.002f, 0.03f, "%.3f m");
            ImGui::SliderFloat("Dust brightness", &air.dustBrightness, 0, 5, "%.2f");
            ImGui::SliderFloat("Dust drift speed", &air.dustSpeed, 0, 3, "%.2f");
            ImGui::SliderFloat("Dust soft intersection", &air.dustSoftness, 0.02f, 0.3f, "%.2f m");
            ImGui::SliderFloat("Near dust blur", &air.nearBlur, 0, 1, "%.2f");
            ImGui::Text("Air renderer: %s", atmosphere.ready() ? "ready" : "inactive");
            if (!shadow.ready()) ImGui::TextWrapped("Enable realtime shadows to shape sunlight through windows.");
        }
        if (ImGui::CollapsingHeader("Realtime shadows", ImGuiTreeNodeFlags_DefaultOpen))
        {
            auto& shadows = settings.shadows;
            ImGui::Checkbox("Enable shadows", &shadows.enabled);
            int quality = shadows.resolution == 2048 ? 1 : 0;
            if (ImGui::Combo("Shadow resolution", &quality, "1024 (lightweight)\0 2048 (fine)\0"))
                shadows.resolution = quality == 0 ? 1024 : 2048;
            ImGui::SliderFloat("Shadow strength", &shadows.strength, 0, 1, "%.2f");
            ImGui::SliderFloat("Shadow softness", &shadows.softness, 0.5f, 3, "%.2f");
            ImGui::DragFloat("Shadow bias", &shadows.bias, 0.00001f, 0.00001f, 0.002f, "%.5f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Text("Shadow map: %s | train cache updates: %u", shadow.ready() ? "ready" : "inactive", shadow.cacheUpdates());
        }
        editTransform("Train interior", settings.train);
        if (ImGui::CollapsingHeader("Mountains", ImGuiTreeNodeFlags_DefaultOpen))
        {
            auto& mountains = settings.mountains;
            ImGui::SliderFloat("Mountain distance", &mountains.distance, 100, 600, "%.0f m");
            ImGui::SliderFloat("Mountain height", &mountains.height, 0.5f, 4, "%.2f x");
            ImGui::SliderInt("Mountain layers", &mountains.layers, 1, 6);
            ImGui::SliderFloat("Layer spacing", &mountains.spacing, 30, 200, "%.0f m");
            ImGui::SliderFloat("Mountain elevation", &mountains.verticalOffset, -80, 80, "%.1f m");
            ImGui::SliderFloat("Mountain rotation", &mountains.rotation, -180, 180, "%.1f deg");
        }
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
    panel.end();
    applySettings();
}
