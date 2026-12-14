#include "framework/main.h"
#include "editor/preview/PreviewAssetBrowser.h"
#include "editor/preview/PreviewPanel.h"
#include "heroine/HeroineAnimationAssets.h"
#include "imgui/imgui.h"

namespace PreviewAssetBrowser
{
    bool draw(PreviewControls& controls, const std::vector<std::string>& morphs,
              const std::function<bool(const std::string&)>& selectMotion, bool motionLocked)
    {
        bool reload = false;
        if (controls.workspace.begin(PreviewWorkspace::Assets, controls))
        {
            ImGui::SetNextItemWidth(-54);
            ImGui::InputTextWithHint("##Search", u8"素材を検索", controls.assetSearch, sizeof(controls.assetSearch));
            ImGui::SameLine();
            if (ImGui::Button(u8"更新"))
            {
                controls.characterPaths = HeroineAnimationAssets::listCharacters();
                controls.motionNames = HeroineAnimationAssets::listMotions(controls.loadedCharacterPath);
                controls.refreshAudio = true;
            }
            const ImGuiTextFilter filter(controls.assetSearch);
            if (ImGui::BeginTabBar("AssetKinds"))
            {
                if (ImGui::BeginTabItem(u8"モデル"))
                {
                    int matches = 0;
                    for (const auto& path : controls.characterPaths)
                    {
                        const auto name = path.substr(path.find_last_of("/\\") + 1);
                        if (!filter.PassFilter(name.c_str()))
                            continue;
                        ++matches;
                        ImGui::PushID(path.c_str());
                        if (ImGui::Selectable(name.c_str(), path == controls.loadedCharacterPath))
                        {
                            if (path.size() < sizeof(controls.characterPath))
                            {
                                strcpy_s(controls.characterPath, path.c_str());
                                reload = true;
                            }
                            else
                                controls.assetStatus = u8"モデルのパスが長すぎます。";
                        }
                        if (ImGui::IsItemHovered())
                            ImGui::SetTooltip("%s", path.c_str());
                        ImGui::PopID();
                    }
                    if (!matches)
                        ImGui::TextDisabled(u8"該当するモデルなし");
                    ImGui::Separator();
                    if (controls.assetStatus.find("Loaded: ") != 0)
                        ImGui::TextWrapped("%s", controls.assetStatus.c_str());
                    ImGui::Text(u8"表情モーフ  %zu 個", morphs.size());
                    if (morphs.empty())
                        ImGui::TextWrapped(u8"このモデルには表情モーフがありません。");
                    if (ImGui::TreeNode(u8"ファイルを指定"))
                    {
                        ImGui::TextUnformatted(u8"モデルファイル");
                        ImGui::SetNextItemWidth(-1);
                        ImGui::InputText("##CharacterFBX", controls.characterPath, sizeof(controls.characterPath));
                        if (ImGui::Button(u8"読込"))
                            reload = true;
                        ImGui::SameLine();
                        if (ImGui::Button(u8"再出力を読込"))
                        {
                            strcpy_s(controls.characterPath, HeroineAnimationAssets::previewModel);
                            reload = true;
                        }
                        ImGui::TreePop();
                    }
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"モーション"))
                {
                    if (controls.motionStatus)
                        ImGui::TextWrapped("%s", controls.motionStatus);
                    int matches = 0;
                    for (const auto& name : controls.motionNames)
                    {
                        if (!filter.PassFilter(name.c_str()))
                            continue;
                        ++matches;
                        ImGui::BeginDisabled(motionLocked);
                        if (ImGui::Selectable(name.c_str(), name == controls.clipName))
                            controls.motionStatus =
                                selectMotion(name) ? nullptr : u8"FBXを読み込めないか、ボーン構成が一致しません。";
                        controls.performance.dragAsset(false, name, name.c_str());
                        ImGui::EndDisabled();
                    }
                    if (!matches)
                        ImGui::TextDisabled(u8"該当するモーションなし");
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(u8"音声"))
                {
                    controls.performance.drawAudioAssets(filter, controls.refreshAudio || ImGui::IsWindowAppearing());
                    if (controls.performance.openLipTab)
                        controls.showInspector = controls.showTimeline = true;
                    controls.refreshAudio = false;
                    ImGui::EndTabItem();
                }
                else
                    controls.refreshAudio = true;
                ImGui::EndTabBar();
            }
        }
        ImGui::End();
        return reload;
    }
}
