// =========================================================
// ファイルの情報[TitleEditor.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/Title.h"
#include "title/TitleTrain.h"
#include "title/TitleLandscape.h"
#include "title/TitleUiAnimation.h"
#include "heroine/Heroine.h"
#include "scenes/Game.h"
#include "framework/manager.h"
#include "editor/ToonPanel.h"
#include "editor/ResizablePanel.h"
#include "imgui/imgui.h"
#include <cfloat>
#include <numeric>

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
        editVector(u8"位置", transform.position, 0.005f, -10000, 10000);
        editVector(u8"回転（度）", transform.rotation, 0.25f, -36000, 36000);
        editVector(u8"拡大率", transform.scale, 0.005f, 0.001f, 1000);
        ImGui::PopID();
    }

    void editAudio(TitleAudioSettings& settings, TitleAudio& audio, Camera* camera, Heroine* heroine)
    {
        constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
        ImGui::SliderFloat(u8"ヒロインの声", &settings.voiceVolume, 0, 1, "%.2f", clamp);
        ImGui::SliderFloat(u8"車内音", &settings.trainVolume, 0, 1, "%.2f", clamp);
        ImGui::SliderFloat(u8"タイトルBGM", &settings.bgmVolume, 0, 1, "%.2f", clamp);
        editVector(u8"口元からの位置（m）", settings.mouthOffset, 0.005f, -1, 1);
        ImGui::TextWrapped(u8"頭に合わせて追従する補正です。Xは左右、Yは上下、Zの正方向は顔の前です。");
        ImGui::SliderFloat(u8"左右の定位の強さ", &settings.panStrength, 0, 1, "%.2f", clamp);
        ImGui::SliderFloat(u8"距離による減衰", &settings.distanceFalloff, 0, 1, "%.3f", clamp);
        ImGui::SliderFloat(u8"口パクの強さ", &settings.lipSyncStrength, 0, 2, u8"%.2f 倍", clamp);
        ImGui::Separator();
        ImGui::TextUnformatted(u8"試聴");
        ImGui::BeginDisabled(!camera || !heroine);
        const char* items[] = { u8"はじめる", u8"つづきから", u8"おわる" };
        for (int i = 0; i < 3; ++i)
        {
            if (i) ImGui::SameLine();
            if (ImGui::Button(items[i])) audio.select(i, *camera, *heroine, settings);
        }
        ImGui::EndDisabled();
        if (ImGui::Button(u8"音声を初期値に戻す")) settings = TitleAudioSettings{};
    }
}

// =========================================================
// UnityのInspector同様に数値を編集し、そのフレームの描画へ反映
// =========================================================
void Title::drawEditor()
{
    const auto& io = ImGui::GetIO();
    if (landscape && measuringRoute)
    {
        auto& samples = routeFrameTimes[previousRouteSection];
        if (samples.size() < 2400) samples.push_back(io.DeltaTime * 1000);
        previousRouteSection = static_cast<size_t>(landscape->section());
    }
    constexpr float introDuration = 1.45f;
    const float dt = std::clamp(io.DeltaTime, 0.0f, 0.1f);
    const bool entering = introSeconds < introDuration;
    const auto action = ui.draw(editorOpen, !entering && pendingAction == TitleUi::Action::none);
    if (camera && heroine && ui.spokenItem() >= 0)
        audio.select(ui.spokenItem(), *camera, *heroine, settings.audio);
    if (entering)
    {
        const float visible = TitleUiAnimation::smooth(introSeconds / introDuration);
        ImGui::GetForegroundDrawList()->AddRectFilled({ 0, 0 }, io.DisplaySize,
            IM_COL32(0, 0, 0, static_cast<int>((1.0f - visible) * 255)));
        audio.setBackgroundGain(visible, settings.audio);
        introSeconds = std::min(introSeconds + dt, introDuration);
        return;
    }
    if (action != TitleUi::Action::none)
    {
        pendingAction = action;
        editorOpen = false;
    }
    if (pendingAction != TitleUi::Action::none)
    {
        // 返事を聞き終えてから、環境音とBGMを画面と一緒にフェードアウトする。
        if (audio.speaking()) return;
        constexpr float fadeDuration = 0.65f;
        exitFadeSeconds += dt;
        const float opacity = TitleUiAnimation::smooth(exitFadeSeconds / fadeDuration);
        ImGui::GetForegroundDrawList()->AddRectFilled({ 0, 0 }, io.DisplaySize,
            IM_COL32(0, 0, 0, static_cast<int>(opacity * 255)));
        audio.setBackgroundGain(1 - opacity, settings.audio);
        if (exitFadeSeconds >= fadeDuration && !transitionRequested)
        {
            transitionRequested = true;
            if (pendingAction == TitleUi::Action::start) Manager::ChangeScene<Game>(0.0f);
            else PostMessage(GetWindow(), WM_CLOSE, 0, 0);
        }
        return;
    }
    audio.setBackgroundGain(1, settings.audio);
    if (!editorOpen) return;
    ImGui::GetForegroundDrawList()->AddText({ 16, io.DisplaySize.y - 28 },
        IM_COL32(245, 245, 245, 255), u8"F1  タイトル設定を閉じる");
    ImGui::SetNextWindowPos({ std::max(16.0f, io.DisplaySize.x - 440), 16 }, ImGuiCond_FirstUseEver);
    static ResizablePanel panel({ 410, 690 });
    ImGui::SetNextWindowSizeConstraints({ 300, 180 }, { FLT_MAX, FLT_MAX });
    if (panel.begin(u8"タイトル設定###Title Inspector", &editorOpen))
    {
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.48f);
        if (ImGui::BeginTabBar("TitleSettingsTabs"))
        {
            if (ImGui::BeginTabItem(u8"シーン"))
            {
                ImGui::TextWrapped(u8"ドラッグで調整、Ctrl＋クリックで数値入力。単位はメートルと度。");
                ui.drawEditor();
                if (ImGui::CollapsingHeader(u8"顔のライティング", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    auto& light = settings.lighting;
                    ImGui::SliderFloat(u8"顔の補助光", &light.faceFill, 0, 1, "%.2f");
                    ImGui::SliderFloat(u8"補助光の暖かさ", &light.faceWarmth, 0, 1, "%.2f");
                    ImGui::SliderFloat(u8"顔に届く範囲", &light.faceRadius, 0.15f, 0.50f, "%.2f m");
                    ImGui::TextWrapped(u8"補助光を0にすると調整前の照明です。暖かさは0で淡い空の色、1で暖色になります。");
                }
                if (ImGui::CollapsingHeader(u8"ヒロインの髪揺れ"))
                {
                    ImGui::PushID("hairWind");
                    auto& wind = settings.hairWind;
                    const auto boneCount = heroine->hairWind().boneCount();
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
                if (heroine) HeroineSkirtPanel::draw(heroine->skirt());
                if (ImGui::CollapsingHeader(u8"車窓の風景", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    ImGui::SliderFloat(u8"走行速度", &settings.landscapeSpeed, -40, 40, "%.1f m/s");
                    ImGui::Checkbox(u8"車窓のスクロールを停止", &settings.landscapePaused);
                    ImGui::SliderFloat(u8"夕景の時刻", &settings.eveningHour, 16, 19.5f, u8"%.2f 時");
                    ImGui::SliderFloat(u8"夕日のブルームの強さ", &settings.lighting.sunsetBloom, 0, 3, u8"%.2f 倍");
                    ImGui::SliderFloat(u8"夕日のにじみの広がり", &settings.lighting.sunsetSpread, 0.25f, 3, u8"%.2f 倍");
                    ImGui::SliderFloat(u8"地平線の傾き", &settings.landscapeHorizonPitch, -5, 25, u8"%.1f°");
                    ImGui::Text(u8"速度  %.1f km/h", fabsf(settings.landscapeSpeed) * 3.6f);
                    if (landscape)
                    {
                        int mode = static_cast<int>(landscape->debugRoute());
                        if (ImGui::Combo(u8"区間固定（デバッグ）", &mode, u8"自動走行\0田園のみ\0海辺のみ\0トンネルのみ\0"))
                        {
                            landscape->setDebugRoute(static_cast<TitleLandscape::DebugRoute>(mode));
                            previousRouteSection = static_cast<size_t>(landscape->section());
                        }
                        const bool automatic = landscape->debugRoute() == TitleLandscape::DebugRoute::automatic;
                        const char* sections[] = { u8"田園", u8"トンネル", u8"出口の光フェード", u8"海岸" };
                        ImGui::Text(u8"現在の区間  %s", sections[static_cast<size_t>(landscape->section())]);
                        ImGui::BeginDisabled(!automatic);
                        for (size_t i = 0; i < 4; ++i)
                        {
                            if (i) ImGui::SameLine();
                            if (ImGui::Button(sections[i]))
                            {
                                landscape->jumpTo(static_cast<TitleLandscape::Section>(i));
                                previousRouteSection = i;
                            }
                        }
                        ImGui::EndDisabled();
                        if (ImGui::Button(measuringRoute ? u8"計測を終了" : u8"区間ごとのFPSを計測"))
                        {
                            measuringRoute = !measuringRoute;
                            if (measuringRoute)
                            {
                                for (auto& samples : routeFrameTimes) { samples.clear(); samples.reserve(2400); }
                                if (automatic) landscape->jumpTo(TitleLandscape::Section::fields);
                                previousRouteSection = static_cast<size_t>(landscape->section());
                            }
                            else
                                for (auto& samples : routeFrameTimes) std::sort(samples.begin(), samples.end());
                        }
                        if (!measuringRoute)
                            for (size_t i = 0; i < routeFrameTimes.size(); ++i)
                            {
                                const auto& samples = routeFrameTimes[i];
                                if (samples.empty()) continue;
                                const auto p99 = (samples.size() * 99 + 99) / 100 - 1;
                                const float total = std::accumulate(samples.begin(), samples.end(), 0.0f);
                                ImGui::Text(u8"%s  平均 %.1f FPS ｜ P99 %.2f ms ｜ %zu フレーム", sections[i], 1000 * samples.size() / total, samples[p99], samples.size());
                            }
                    }
                    if (landscape && landscape->missingModels())
                        ImGui::Text(u8"未読込の車窓素材  %u 件", landscape->missingModels());
                }
                if (ImGui::CollapsingHeader(u8"列車の揺れ", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    auto& motion = settings.trainMotion;
                    ImGui::Checkbox(u8"揺れを有効化", &motion.enabled);
                    ImGui::SameLine();
                    ImGui::Checkbox(u8"揺れを固定", &motion.paused);
                    ImGui::SliderFloat(u8"揺れの強さ", &motion.strength, 0, 3, "%.2f");
                    ImGui::SliderFloat(u8"車体の傾き", &motion.bodyRoll, 0, 1.5f, u8"%.2f°");
                    ImGui::SliderFloat(u8"車体の上下動", &motion.bodyHeave, 0, 0.06f, "%.3f m");
                    ImGui::SliderFloat(u8"視点の揺れ", &motion.eyeSway, 0, 1.5f, u8"%.2f°");
                    ImGui::SliderFloat(u8"視点の微振動", &motion.eyeJitter, 0, 0.3f, u8"%.3f°");
                    ImGui::SliderFloat(u8"揺れの頻度", &motion.frequency, 0.25f, 2, u8"%.2f 倍");
                    ImGui::SliderFloat(u8"レール継ぎ目の衝撃", &motion.railImpact, 0, 2, "%.2f");
                    ImGui::TextWrapped(u8"走行速度に応じて揺れます。配置の設定値はそのままです。");
                }
                if (ImGui::CollapsingHeader(u8"光の筋と浮遊粒子", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    auto& air = settings.atmosphere;
                    ImGui::Checkbox(u8"光の筋", &air.shaftsEnabled);
                    ImGui::SameLine();
                    ImGui::Checkbox(u8"浮遊粒子", &air.dustEnabled);
                    ImGui::Checkbox(u8"高画質（解像度1/2）", &air.highQuality);
                    ImGui::Checkbox(u8"効果を一時停止", &air.paused);
                    ImGui::SliderFloat(u8"光の筋の強さ", &air.shaftStrength, 0, 4, "%.2f");
                    ImGui::SliderFloat(u8"光の筋のくっきりさ", &air.shaftSharpness, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::SliderFloat(u8"空気の密度", &air.airDensity, 0.01f, 0.3f, "%.3f");
                    ImGui::SliderFloat(u8"前方散乱", &air.forwardScattering, 0, 0.8f, "%.2f");
                    ImGui::SliderFloat(u8"光の届く距離", &air.maxDistance, 2, 20, "%.1f m");
                    ImGui::SliderInt(u8"粒子の数", &air.dustCount, 0, 1600);
                    ImGui::SliderFloat(u8"粒子の大きさ", &air.dustSize, 0.002f, 0.03f, "%.3f m");
                    ImGui::SliderFloat(u8"粒子の明るさ", &air.dustBrightness, 0, 5, "%.2f");
                    ImGui::SliderFloat(u8"粒子の漂う速さ", &air.dustSpeed, 0, 3, "%.2f");
                    ImGui::SliderFloat(u8"粒子と物体の境界", &air.dustSoftness, 0.02f, 0.3f, "%.2f m");
                    ImGui::SliderFloat(u8"手前の粒子のぼけ", &air.nearBlur, 0, 1, "%.2f");
                    ImGui::Text(u8"空気の描画  %s", atmosphere.ready() ? u8"有効" : u8"無効");
                    if (!shadow.ready()) ImGui::TextWrapped(u8"窓枠に沿った光の筋を出すには、リアルタイムシャドウを有効にしてください。");
                }
                if (ImGui::CollapsingHeader(u8"リアルタイムシャドウ", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    auto& shadows = settings.shadows;
                    ImGui::Checkbox(u8"影を有効化", &shadows.enabled);
                    constexpr int resolutions[] = { 1024, 2048, 3072 };
                    int quality = shadows.resolution / 1024 - 1;
                    if (ImGui::Combo(u8"影の解像度", &quality, u8"1024（軽量）\0" "2048（高精細）\0" "3072（最高精細）\0"))
                        shadows.resolution = resolutions[quality];
                    ImGui::SliderFloat(u8"影の濃さ", &shadows.strength, 0, 1, "%.2f");
                    ImGui::SliderFloat(u8"影の柔らかさ", &shadows.softness, 0.5f, 3, "%.2f");
                    ImGui::DragFloat(u8"影のバイアス", &shadows.bias, 0.00001f, 0.00001f, 0.002f, "%.5f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::Text(u8"シャドウマップ  %s ｜ 車内の更新 %u 回", shadow.ready() ? u8"有効" : u8"無効", shadow.cacheUpdates());
                }
                editTransform(u8"車内の配置", settings.train);
                if (ImGui::CollapsingHeader(u8"遠景の山", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    auto& mountains = settings.mountains;
                    ImGui::SliderFloat(u8"山までの距離", &mountains.distance, 100, 600, "%.0f m");
                    ImGui::SliderFloat(u8"山の高さ倍率", &mountains.height, 0.5f, 4, u8"%.2f 倍");
                    ImGui::SliderInt(u8"山並みの層数", &mountains.layers, 1, 6);
                    ImGui::SliderFloat(u8"層の間隔", &mountains.spacing, 30, 200, "%.0f m");
                    ImGui::SliderFloat(u8"山の上下位置", &mountains.verticalOffset, -80, 80, "%.1f m");
                    ImGui::SliderFloat(u8"山の向き", &mountains.rotation, -180, 180, u8"%.1f°");
                }
                editTransform(u8"ヒロインの配置", settings.heroine);
                if (ImGui::CollapsingHeader(u8"プレイヤー視点", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    editVector(u8"視点の位置", settings.cameraPosition, 0.005f, -10000, 10000);
                    ImGui::DragFloat(u8"上下の角度（度）", &settings.cameraRotation.x, 0.1f, -89, 89, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::DragFloat(u8"左右の角度（度）", &settings.cameraRotation.y, 0.1f, -36000, 36000, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::DragFloat(u8"傾き（度）", &settings.cameraRotation.z, 0.1f, -89, 89, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::SliderFloat(u8"画角", &settings.fieldOfView, 15, 100, u8"%.1f°");
                }
                if (ImGui::CollapsingHeader(u8"カーソルへの視線追従", ImGuiTreeNodeFlags_DefaultOpen))
                {
                    ImGui::Checkbox(u8"視線追従を有効化", &settings.cursorLook);
                    ImGui::SliderFloat(u8"視線の広がり", &settings.gazeSpread, 0, 2, "%.2f m");
                    ImGui::SliderFloat(u8"瞳の追従速度", &settings.eyeResponse, 2, 30, "%.1f");
                    ImGui::TextUnformatted(heroine->eyesReady() ? u8"瞳のボーン  利用可" : u8"瞳のボーン  利用不可");
                    ImGui::Text(u8"視線  %s ｜ 左右 %.2f° ／ 上下 %.2f°", heroine->lookAt().tracking() ? u8"追従中" : u8"待機中",
                        XMConvertToDegrees(heroine->lookAt().eyeYaw()), XMConvertToDegrees(heroine->lookAt().eyePitch()));
                    ImGui::Checkbox(u8"頭も追従させる", &settings.headFollow);
                    ImGui::SliderFloat(u8"頭の左右の上限", &settings.headYawDegrees, 0, 35, u8"%.1f°");
                    ImGui::SliderFloat(u8"頭の上下の上限", &settings.headPitchDegrees, 0, 20, u8"%.1f°");
                    ImGui::SliderFloat(u8"頭の追従速度", &settings.headResponse, 1, 12, "%.1f");
                    ImGui::SliderFloat(u8"首への回転配分", &settings.neckWeight, 0, 0.5f, "%.2f");
                    ImGui::Text(u8"頭  左右 %.2f° ／ 上下 %.2f°",
                        XMConvertToDegrees(heroine->lookAt().headYaw()), XMConvertToDegrees(heroine->lookAt().headPitch()));
                }
                if (ImGui::CollapsingHeader(u8"ヒロインの見た目（保存対象外）"))
                    ToonPanel::editAppearance(heroine->toonSettings(), true);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(u8"音声"))
            {
                editAudio(settings.audio, audio, camera, heroine);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        if (ImGui::Button(u8"設定を保存")) status = settings.save() ? u8"設定を保存しました。" : u8"設定を保存できませんでした。";
        ImGui::SameLine();
        if (ImGui::Button(u8"設定を読込")) status = settings.load() ? u8"設定を読み込みました。" : u8"有効な設定ファイルがありません。";
        ImGui::SameLine();
        if (ImGui::Button(u8"全設定を初期値に戻す")) { settings = TitleSettings{}; status = u8"全設定を初期値に戻しました。"; }
        ImGui::TextWrapped("%s", status.c_str());
        if (!train->ready()) ImGui::TextUnformatted(u8"車内モデル（train_inside.fbx）を読み込めませんでした。");
        else if (train->missingTextures()) ImGui::Text(u8"未読込の車内テクスチャ  %u 件", train->missingTextures());
        if (!sittingReady) ImGui::TextUnformatted(u8"ヒロインの座りモーションを利用できません。");
        ImGui::PopItemWidth();
    }
    panel.end();
    applySettings();
}
