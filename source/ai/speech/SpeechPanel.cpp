#include "framework/main.h"
#include "imgui/imgui.h"
#include "ai/speech/SpeechPlayback.h"
#include "ai/speech/SpeechPanel.h"

void Speech::drawPanel(Playback& p)
{
    if (!ImGui::CollapsingHeader(u8"ボイス・字幕同期")) return;
    ImGui::BeginDisabled(p.busy());
    ImGui::Checkbox(u8"ローカル音声を使う", &p.config.enabled);
    int port = static_cast<int>(p.config.port);
    if (ImGui::InputInt(u8"AivisSpeechポート", &port)) p.config.port = port > 0 ? static_cast<unsigned int>(port) : 0;
    if (ImGui::Button(u8"話者一覧を取得")) p.refreshVoices();
    std::string name = std::to_string(p.config.style);
    for (const auto& v : p.voices()) if (v.id == p.config.style) name = v.name;
    if (ImGui::BeginCombo(u8"声・スタイル", name.c_str()))
    {
        for (const auto& v : p.voices()) if (ImGui::Selectable(v.name.c_str(), v.id == p.config.style)) p.config.style = v.id;
        ImGui::EndCombo();
    }
    ImGui::InputScalar(u8"スタイルID", ImGuiDataType_U32, &p.config.style);
    ImGui::SliderFloat(u8"話速", &p.config.speed, 0.5f, 2, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat(u8"音量", &p.config.volume, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::Button(u8"ヒロインの音声設定を保存")) p.save();
    ImGui::EndDisabled();
    ImGui::TextWrapped("%s", p.status().c_str());
    if (p.synchronized()) ImGui::Text(u8"音声: %.2f / %.2f 秒", p.elapsed(), p.duration());
    ImGui::TextWrapped(u8"再生開始に字幕・仕草を合わせ、音声の進み具合で字幕ページを切り替えます。接続先はこのPCのみです。");
}
