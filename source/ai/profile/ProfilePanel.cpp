#include "framework/main.h"
#include "graphics/renderer.h"
#include "heroine/HeroineConversation.h"
#include "ai/profile/ProfilePanel.h"
#include "imgui/imgui.h"

void AI::ProfilePanel::draw(HeroineConversation& conversation)
{
    if (!ImGui::CollapsingHeader(u8"人格・背景・個別設定")) return;
    bool automatic = conversation.automaticProfile();
    if (ImGui::Checkbox(u8"モデルに合わせて人格を切替", &automatic)) conversation.setAutomaticProfile(automatic);
    if (ImGui::BeginCombo(u8"人格", conversation.profile().displayName.c_str()))
    {
        for (const auto& profile : conversation.profiles())
            if (ImGui::Selectable(profile.displayName.c_str(), profile.id == conversation.profile().id)) conversation.selectProfile(profile.id);
        ImGui::EndCombo();
    }
    if (ImGui::Button(u8"人格ファイルを再読込")) conversation.reloadProfiles();
    ImGui::TextWrapped("%s", conversation.profileStatus().c_str());
    if (!conversation.profile().id.empty())
    {
        ImGui::TextWrapped("asset/ai/heroines/%s/profile.json", conversation.profile().id.c_str());
        ImGui::TextWrapped("asset/ai/heroines/%s/player.local.json", conversation.profile().id.c_str());
        ImGui::TextUnformatted(conversation.profile().hasPlayerFile ? u8"プレイヤー個別設定あり" : u8"個別設定なし。exampleファイルをコピーして記入できます。");
    }
    int context = static_cast<int>(conversation.config().contextTokens);
    ImGui::BeginDisabled(conversation.busy());
    if (ImGui::SliderInt(u8"文脈容量", &context, 2048, 8192, "%d", ImGuiSliderFlags_AlwaysClamp)) conversation.config().contextTokens = context;
    ImGui::EndDisabled();
    ImGui::TextWrapped("%s", conversation.promptStatus().c_str());
    ImGui::TextWrapped(u8"基本設定は常時送信し、詳細は質問との関連語と優先度で選びます。enabled=falseの秘密は送信しません。");
    ImGui::TextWrapped(u8"人格を切り替えると進行中の返答は破棄します。直近の会話は人格ごとに起動中だけ保持します。");
}
