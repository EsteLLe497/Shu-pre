#include "framework/main.h"
#include "editor/preview/PreviewMenu.h"
#include "editor/preview/PreviewPanel.h"
#include "editor/preview/PreviewCamera.h"
#include "graphics/toon/ToonPreset.h"
#include "editor/preview/timeline/TimelineActions.h"
#include "imgui/imgui.h"

namespace
{
    void drawHelp(PreviewControls& controls)
    {
        ImGui::SetNextWindowSize({485, 540}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin(u8"操作一覧", &controls.showHelp))
        {
            ImGui::SeparatorText(u8"編集");
            ImGui::TextUnformatted(
                u8"Ctrl+S   上部に表示中の対象を保存\nCtrl+Z   元に戻す    Ctrl+Y / Ctrl+Shift+Z   やり直す\nCtrl+O   WAVを取り込む    Ctrl+C   口パク編集中は演出をコピー");
            ImGui::TextWrapped(u8"演出の下書きはWAVごとに1件。会話に貼り付けて保存すると本編に反映されます。");
            ImGui::SeparatorText(u8"再生・演出");
            ImGui::TextUnformatted(
                u8"Space   再生 / 一時停止    Home / End   先頭 / 末尾\n左右キー   1フレーム / 音声10ms    Shift併用で10倍\nI / O   始点・終点    L   区間ループ切替\nCtrl+左右   選択段の前後のキーへ\nK   キー追加・更新    Delete   選択キーを削除\n演出段でCtrl+A   全選択    Shift+クリック   選択切替");
            ImGui::SeparatorText(u8"表示");
            ImGui::TextUnformatted(
                u8"段の L ロック / M ミュート / S ソロ（プレビュー専用）\nM キー   マーカーとコメントを追加\n表情・演出のひし形   Ctrl / Shift で選択、ドラッグで移動\nクリップ中央で移動 / 両端でトリム / 重ねてフェード\nCtrl / Shift + クリック   選択を切替\nCtrl+A   全選択   Esc   選択解除\n目盛りをドラッグ   動作と音声を範囲選択\nCtrl+ホイール   拡縮   中ドラッグ   横移動\n右クリック   クリップ編集メニュー\nCtrl+C   コピー   Ctrl+X   切り取り   Ctrl+V   貼り付け\nCtrl+B   再生位置で分割（未選択なら全段）\nCtrl+D   複製   Delete   削除   Alt   スナップ解除");
            ImGui::TextUnformatted(
                u8"F   全身    Shift+F   口元    G   グリッド\nCtrl+1 / 2 / 3 / 4   各パネル    F11   一括表示切替\nCtrl+Shift+R   レイアウトを初期化");
        }
        ImGui::End();
    }
}

namespace PreviewMenu
{
    void draw(PreviewTimeline& timeline, PreviewControls& controls, PreviewCamera& camera, ToonSettings& shader,
              const std::vector<std::string>& morphs, const std::function<bool(const std::string&)>& selectMotion)
    {
        auto& voice = controls.performance;
        const bool lip = voice.lipActive;
        const bool keys = lip && voice.keyMode();
        const bool action =
            !lip && (controls.activeTab == InspectorTab::Motion || controls.activeTab == InspectorTab::Expression ||
                     controls.activeTab == InspectorTab::Effect);
        const bool settings =
            !lip && (controls.activeTab == InspectorTab::Gaze || controls.activeTab == InspectorTab::Hair);
        const bool parts = !lip && controls.activeTab == InspectorTab::Parts;
        const bool canUndo = parts ? controls.parts.canUndo() : lip        ? voice.canUndo()
                             : settings ? voice.settingsHistory.canUndo()
                                        : action && controls.actions.canUndo();
        const bool canRedo = parts ? controls.parts.canRedo() : lip        ? voice.canRedo()
                             : settings ? voice.settingsHistory.canRedo()
                                        : action && controls.actions.canRedo();
        const auto& io = ImGui::GetIO();
        const bool free = !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
        auto pressed = [&](ImGuiKeyChord chord) {
            return free && !io.WantTextInput && ImGui::IsKeyChordPressed(chord);
        };
        bool save = free && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S);
        bool undo = pressed(ImGuiMod_Ctrl | ImGuiKey_Z);
        bool redo = pressed(ImGuiMod_Ctrl | ImGuiKey_Y) || pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z);
        bool open = pressed(ImGuiMod_Ctrl | ImGuiKey_O);
        bool play = pressed(ImGuiKey_Space);
        bool start = pressed(ImGuiKey_Home), end = pressed(ImGuiKey_End);
        bool reset = pressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_R);
        bool focus = pressed(ImGuiKey_F11);
        bool closeUp = pressed(ImGuiMod_Shift | ImGuiKey_F);
        bool insert = pressed(ImGuiKey_K), remove = pressed(ImGuiKey_Delete);

        if (pressed(ImGuiKey_G))
            controls.showGrid = !controls.showGrid;
        if (pressed(ImGuiKey_F1))
            controls.showHelp = !controls.showHelp;
        if (pressed(ImGuiMod_Ctrl | ImGuiKey_1))
            controls.workspace.toggle(PreviewWorkspace::Assets, controls.showAssets);
        if (pressed(ImGuiMod_Ctrl | ImGuiKey_2))
            controls.workspace.toggle(PreviewWorkspace::Inspector, controls.showInspector);
        if (pressed(ImGuiMod_Ctrl | ImGuiKey_4))
            controls.workspace.toggle(PreviewWorkspace::Stage, controls.showStage);
        if (pressed(ImGuiMod_Ctrl | ImGuiKey_3))
            controls.workspace.toggle(PreviewWorkspace::Timeline, controls.showTimeline);

        const char* target = parts ? u8"部位" : lip                                              ? u8"口パク・演出下書き"
                             : action                                         ? u8"アクション"
                             : controls.activeTab == InspectorTab::Skirt      ? u8"衣装"
                             : controls.activeTab == InspectorTab::Appearance ? u8"質感"
                                                                              : u8"タイトル設定";
        if (pressed(ImGuiKey_F8))
            controls.showProfiler = !controls.showProfiler;
        if (ImGui::BeginMainMenuBar())
        {
            if (ImGui::MenuItem(u8"リグ・転送"))
            {
                controls.openRig = true;
                voice.pauseVoice();
                timeline.playing = false;
            }
            if (ImGui::BeginMenu(u8"ファイル"))
            {
                if (ImGui::MenuItem(u8"復旧用コピーを作成"))
                    controls.backupNow = true;
                ImGui::MenuItem(u8"自動保存・復旧", nullptr, &controls.showRecovery);
                ImGui::Separator();
                save |= ImGui::MenuItem(u8"現在の編集を保存", "Ctrl+S");
                open |= ImGui::MenuItem(u8"WAVを取り込む", "Ctrl+O", false, !voice.dirty());
                if (ImGui::MenuItem(u8"このWAVの演出下書きを復元", nullptr, false, lip && voice.external()))
                    voice.recoverKeys();
                if (ImGui::MenuItem(u8"会話用に演出をコピー", "Ctrl+C", false, lip && voice.external()))
                    voice.copyKeys();
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu(u8"編集"))
            {
                undo |= ImGui::MenuItem(u8"元に戻す", "Ctrl+Z", false, canUndo);
                redo |= ImGui::MenuItem(u8"やり直す", "Ctrl+Y", false, canRedo);
                ImGui::Separator();
                insert |= ImGui::MenuItem(u8"現在位置にキーを追加・更新", "K", false, keys);
                remove |= ImGui::MenuItem(u8"選択キーまたは現在位置のキーを削除", "Delete", false, keys);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu(u8"再生"))
            {
                play |= ImGui::MenuItem(u8"再生・一時停止", "Space");
                start |= ImGui::MenuItem(u8"先頭へ", "Home");
                end |= ImGui::MenuItem(u8"末尾へ", "End");
                if (lip)
                    ImGui::MenuItem(u8"身体の動作も同期", nullptr, &voice.syncBody);
                else
                    ImGui::MenuItem(u8"ループ", nullptr, &timeline.loop);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu(u8"ウィンドウ"))
            {
                ImGui::MenuItem(u8"プロファイラー", "F8", &controls.showProfiler);
                if (ImGui::MenuItem(u8"アセットブラウザ", "Ctrl+1",
                                    controls.workspace.visible(PreviewWorkspace::Assets)))
                    controls.workspace.toggle(PreviewWorkspace::Assets, controls.showAssets);
                if (ImGui::MenuItem(u8"インスペクター", "Ctrl+2",
                                    controls.workspace.visible(PreviewWorkspace::Inspector)))
                    controls.workspace.toggle(PreviewWorkspace::Inspector, controls.showInspector);
                if (ImGui::MenuItem(u8"タイムライン", "Ctrl+3", controls.workspace.visible(PreviewWorkspace::Timeline)))
                    controls.workspace.toggle(PreviewWorkspace::Timeline, controls.showTimeline);
                if (ImGui::MenuItem(u8"ステージ", "Ctrl+4", controls.workspace.visible(PreviewWorkspace::Stage)))
                    controls.workspace.toggle(PreviewWorkspace::Stage, controls.showStage);
                if (ImGui::MenuItem(u8"口パクを開く"))
                {
                    controls.showTimeline = controls.showInspector = voice.openLipTab = true;
                }
                ImGui::Separator();
                ImGui::MenuItem(u8"グリッド", "G", &controls.showGrid);
                ImGui::MenuItem(u8"座標軸", nullptr, &controls.showWorldAxes);
                closeUp |= ImGui::MenuItem(u8"顔と口元を拡大", "Shift+F");
                focus |= ImGui::MenuItem(u8"パネルを一括表示・非表示", "F11");
                reset |= ImGui::MenuItem(u8"レイアウトを初期化", "Ctrl+Shift+R");
                ImGui::EndMenu();
            }
            controls.workspace.menu(controls);
            ImGui::MenuItem(u8"操作一覧", "F1", &controls.showHelp);
            ImGui::Separator();
            ImGui::TextDisabled("%s%s", target,
                                (lip        ? voice.dirty()
                                 : settings ? voice.settingsHistory.changed()
                                            : action && controls.actions.changed())
                                    ? " *"
                                    : "");
            if (ImGui::GetTime() < controls.noticeUntil)
                ImGui::TextColored({0.58f, 0.88f, 0.81f, 1}, "%s", controls.notice.c_str());
            ImGui::EndMainMenuBar();
        }
        if (focus)
            controls.workspace.focus();
        if (reset)
            controls.workspace.reset(controls);
        if (closeUp)
        {
            camera.reset();
            camera.distance = 0.68f;
            camera.pitch = 0;
            voice.focusFace = true;
        }
        if (open && !voice.dirty())
        {
            controls.showInspector = controls.showTimeline = voice.openLipTab = true;
            voice.importWave();
        }
        if (save)
        {
            if (lip)
            {
                voice.saveVoice();
                controls.notice = voice.message();
            }
            else if (action)
            {
                TimelineActions::saveAction(timeline, controls, morphs);
                controls.notice = controls.actionStatus;
            }
            else if (parts)
                controls.notice = controls.parts.save() ? u8"部位設定を保存しました" : u8"保存できませんでした";
            else if (controls.activeTab == InspectorTab::Skirt)
                controls.notice = controls.skirt.save() ? u8"衣装を保存しました。" : u8"衣装を保存できません。";
            else if (controls.activeTab == InspectorTab::Appearance)
                controls.notice =
                    ToonPreset::saveAppearance(shader) ? u8"質感を保存しました。" : u8"質感を保存できません。";
            else
            {
                voice.saveSettings();
                controls.notice = voice.message();
            }
            controls.noticeUntil = ImGui::GetTime() + 3;
        }
        if ((undo && canUndo) || (redo && canRedo))
        {
            if (parts) controls.parts.undo(redo);
            else if (lip)
                voice.restoreEdit(redo);
            else if (settings)
                voice.restoreSettings(redo);
            else
                TimelineActions::restoreHistory(timeline, controls, morphs, selectMotion, redo);
        }
        if (lip && voice.external() && pressed(ImGuiMod_Ctrl | ImGuiKey_C))
            voice.copyKeys();
        if (keys)
        {
            if (insert || remove)
                voice.keyCommand(insert ? 1 : 0);
            if (pressed(ImGuiMod_Ctrl | ImGuiKey_LeftArrow))
                voice.keyCommand(-2);
            if (pressed(ImGuiMod_Ctrl | ImGuiKey_RightArrow))
                voice.keyCommand(2);
        }
        const int direction = pressed(ImGuiKey_LeftArrow) || pressed(ImGuiMod_Shift | ImGuiKey_LeftArrow)     ? -1
                              : pressed(ImGuiKey_RightArrow) || pressed(ImGuiMod_Shift | ImGuiKey_RightArrow) ? 1
                                                                                                              : 0;
        if (lip)
        {
            if (pressed(ImGuiKey_I))
                voice.markLoop(true);
            if (pressed(ImGuiKey_O))
                voice.markLoop(false);
            if (pressed(ImGuiKey_L))
                voice.toggleLoop();
            if (play || start || end || direction)
                voice.transport(start ? -1 : end ? 1 : direction * (io.KeyShift ? 100 : 10));
        }
        else if (play)
        {
            if (!timeline.playing && timeline.time >= timeline.playbackEnd())
                timeline.seek(0);
            timeline.playing = !timeline.playing;
        }
        else if (start || end || direction)
        {
            timeline.playing = false;
            timeline.seek(start ? 0
                          : end ? timeline.playbackEnd()
                                : timeline.time + direction * PreviewTimeline::frameStep * (io.KeyShift ? 10 : 1));
        }
        if (controls.showHelp)
            drawHelp(controls);
    }
}
