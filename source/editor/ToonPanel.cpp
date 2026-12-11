// =========================================================
// ファイルの情報[ToonPanel.cpp]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "framework/input.h"
#include "graphics/toon/ToonShader.h"
#include "editor/SceneEditor.h"
#include "editor/ToonPanel.h"
#include "gameplay/Camera.h"
#include "title/Title.h"
#include "world/SkyDome.h"
#include "graphics/toon/ToonPreset.h"
#include "editor/DebugPanel.h"
#include "framework/manager.h"
#include "heroine/HeroineConversation.h"
#include "ai/dialogue/DialoguePanel.h"
#include "ai/subtitle/SubtitlePanel.h"
#include "title/TitleUi.h"
#include "ai/events/EventPanel.h"
#include "imgui/imgui.h"
#include "imgui/imgui_impl_dx11.h"
#include "imgui/imgui_impl_win32.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace
{
    bool panelOpen = false;
    bool previewWorkspace = false;
    bool pauseMenuOpen = false;
    const char* presetStatus = nullptr;
    constexpr ImGuiSliderFlags sliderFlags = ImGuiSliderFlags_AlwaysClamp;

    void updateUiInput(HWND window)
    {
        const bool uiOpen = ToonPanel::isOpen();
        Input::SetMouseCapture(!uiOpen && GetFocus() == window);
        if (uiOpen)
        {
            SetCursor(LoadCursor(nullptr, IDC_ARROW));
            return;
        }

        if (GetCapture() == window) ReleaseCapture();
        auto& io = ImGui::GetIO();
        io.ClearEventsQueue();
        io.ClearInputKeys();
        io.ClearInputMouse();
        if (Input::IsMouseCaptured()) SetCursor(nullptr);
    }

    void drawPauseMenu()
    {
        if (!pauseMenuOpen || SceneEditor::isOpen()) return;
        const auto size = ImGui::GetIO().DisplaySize;
        ImGui::GetBackgroundDrawList()->AddRectFilled({ 0, 0 }, size, IM_COL32(0, 0, 0, 165));
        ImGui::SetNextWindowPos({ size.x * 0.5f, size.y * 0.5f }, ImGuiCond_Always, { 0.5f, 0.5f });
        ImGui::SetNextWindowSize({ 260, 0 });
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove
            | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse;
        bool resume = false;
        if (ImGui::Begin(u8"ポーズメニュー", nullptr, flags))
        {
            resume = ImGui::Button(u8"ゲームに戻る", { -1, 36 });
            if (ImGui::Button(u8"ゲーム終了", { -1, 36 }))
                PostMessageW(GetWindow(), WM_CLOSE, 0, 0);
        }
        ImGui::End();
        if (resume)
        {
            pauseMenuOpen = false;
            updateUiInput(GetWindow());
        }
    }

    // パネルは度数表示、描画と保存ではラジアンを使う。
    void editAngle(const char* label, float& angle, float minimum, float maximum)
    {
        float degrees = XMConvertToDegrees(angle);
        if (ImGui::SliderFloat(label, &degrees, XMConvertToDegrees(minimum),
            XMConvertToDegrees(maximum), "%.2f deg", sliderFlags))
        {
            angle = fmaxf(minimum, fminf(maximum, XMConvertToRadians(degrees)));
        }
    }

    void editShading(ToonSettings& settings, bool japanese = false)
    {
        if (!ImGui::CollapsingHeader(japanese ? u8"陰影" : "Shading", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        ImGui::Combo(japanese ? u8"描画方式" : "Mode", &settings.shadingMode, japanese ? u8"トゥーン\0滑らか\0照明なし\0" : "Toon\0Smooth\0Unlit\0");
        if (settings.shadingMode == 0)
        {
            ImGui::SliderInt(japanese ? u8"明暗の段数" : "Bands", &settings.lightBands, 2, 8, "%d", sliderFlags);
            ImGui::SliderFloat(japanese ? u8"明暗のしきい値" : "Threshold", &settings.lightThreshold, 0.0f, 0.98f, "%.3f", sliderFlags);
            ImGui::SliderFloat(japanese ? u8"明暗境界の柔らかさ" : "Softness", &settings.edgeSoftness, 0.0f, 0.20f, "%.4f", sliderFlags);
        }

        if (settings.shadingMode != 2)
        {
            ImGui::SliderFloat(japanese ? u8"影の明るさ" : "Shadow level", &settings.shadowBrightness, 0.0f, 1.0f, "%.3f", sliderFlags);
            ImGui::ColorEdit3(japanese ? u8"影の色" : "Shadow tint", settings.shadowTint, ImGuiColorEditFlags_Float);
        }
        ImGui::Checkbox(japanese ? u8"元のテクスチャを使用" : "Base textures", &settings.useBaseTextures);
        ImGui::SliderFloat(japanese ? u8"露出" : "Exposure", &settings.exposure, 0.0f, 3.0f, "%.3f", sliderFlags);
    }

    void editOutline(ToonSettings& settings, bool japanese = false)
    {
        if (!ImGui::CollapsingHeader(japanese ? u8"輪郭線と縁の光" : "Outline & rim", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        ImGui::Checkbox(japanese ? u8"輪郭線を表示" : "Outline", &settings.outlineEnabled);
        ImGui::SliderFloat(japanese ? u8"輪郭線の太さ" : "Outline width", &settings.outlineWidth, 0.0f, 0.08f, "%.4f", sliderFlags);
        ImGui::ColorEdit3(japanese ? u8"輪郭線の色" : "Outline color", settings.outlineColor, ImGuiColorEditFlags_Float);
        ImGui::SliderFloat(japanese ? u8"縁の光の強さ" : "Rim strength", &settings.rimStrength, 0.0f, 1.0f, "%.3f", sliderFlags);
        ImGui::SliderFloat(japanese ? u8"縁の光の絞り" : "Rim power", &settings.rimPower, 1.0f, 12.0f, "%.2f", sliderFlags);
        ImGui::ColorEdit3(japanese ? u8"縁の光の色" : "Rim color", settings.rimColor, ImGuiColorEditFlags_Float);
    }

    void editLighting(ToonSettings& settings, bool japanese = false)
    {
        editAngle(japanese ? u8"光の左右の角度" : "Light yaw", settings.lightYaw, -XM_PI, XM_PI);
        editAngle(japanese ? u8"光の上下の角度" : "Light pitch", settings.lightPitch, -XM_PIDIV2, XM_PIDIV2);
        editAngle(japanese ? u8"モデルの左右の向き" : "Model yaw", settings.modelYaw, -XM_PI, XM_PI);
    }

    void editCamera(ToonSettings& settings, CameraOrbit& orbit)
    {
        if (!ImGui::CollapsingHeader("Light & camera", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        editLighting(settings);
        editAngle("View yaw", orbit.yaw, -XM_PI, XM_PI);
        editAngle("View pitch", orbit.pitch, CameraOrbit::minPitch, CameraOrbit::maxPitch);
        ImGui::SliderFloat("Eye height", &orbit.lookHeight, 0.8f, 2.0f, "%.3f", sliderFlags);
        if (ImGui::Button("Reset view"))
        {
            orbit.yaw = 0.0f;
            orbit.pitch = 0.0f;
            orbit.lookHeight = 1.60f;
        }
    }

    void editPreset(ToonSettings& settings, CameraOrbit& orbit)
    {
        ImGui::Separator();
        if (ImGui::Button("Save settings"))
            presetStatus = ToonPreset::save(settings, orbit) ? "Settings saved." : "Could not save settings.";
        ImGui::SameLine();
        if (ImGui::Button("Load settings"))
            presetStatus = ToonPreset::load(settings, orbit) ? "Settings loaded." : "No valid saved settings.";
        ImGui::SameLine();
        if (ImGui::Button("Reset"))
        {
            settings = ToonSettings{};
            orbit = CameraOrbit{};
            presetStatus = "Defaults restored.";
        }

        ImGui::TextDisabled("Ctrl + click a slider to enter a value.");
        if (presetStatus)
            ImGui::TextUnformatted(presetStatus);
    }
}

// =========================================================
// Win32・DirectX 11 の ImGui バックエンドを初期化
// =========================================================
void ToonPanel::init(HWND window, bool previewMode)
{
    previewWorkspace = previewMode;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigWindowsResizeFromEdges = true;
    ImGui::GetStyle().WindowBorderHoverPadding = 6.0f;
    // ImGuiの表示文字列はUTF-8。日本語の字形はWindows標準フォントから読み込む。
    std::string subtitleFallbackPath;
    char windowsDirectory[MAX_PATH]{};
    const UINT length = GetWindowsDirectoryA(windowsDirectory, MAX_PATH);
    if (length > 0 && length < MAX_PATH)
    {
        const std::string fontsDirectory = std::string(windowsDirectory, length) + "/Fonts/";
        for (const char* font : { "meiryo.ttc", "YuGothM.ttc", "msgothic.ttc", "NotoSansJP-Regular.otf" })
        {
            const auto path = fontsDirectory + font;
            if (GetFileAttributesA(path.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
            io.FontDefault = io.Fonts->AddFontFromFileTTF(path.c_str(), 14.0f);
            if (io.FontDefault) { subtitleFallbackPath = path; break; }
        }
    }
    if (!io.FontDefault) io.Fonts->AddFontDefault();
    AI::SubtitlePanel::initFont(subtitleFallbackPath);
    TitleUi::initFonts();

    if (!ImGui_ImplWin32_Init(window))
    {
        AI::SubtitlePanel::reset();
        TitleUi::resetFonts();
        ImGui::DestroyContext();
        return;
    }

    if (!ImGui_ImplDX11_Init(Renderer::GetDevice(), Renderer::GetDeviceContext()))
    {
        ImGui_ImplWin32_Shutdown();
        AI::SubtitlePanel::reset();
        TitleUi::resetFonts();
        ImGui::DestroyContext();
    }
}

void ToonPanel::uninit()
{
    if (!ImGui::GetCurrentContext())
        return;

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    AI::SubtitlePanel::reset();
    TitleUi::resetFonts();
    ImGui::DestroyContext();
    panelOpen = false;
    pauseMenuOpen = false;
    DebugPanel::close();
}





bool ToonPanel::isOpen()
{
    // Title always keeps the pointer free for gaze and its inspector.
    if (Manager::currentScene<Title>()) return true;
    if (SceneEditor::isBenchRestOpen()) return true;
    if (Dialogue::EventPanel::isOpen()) return true;
    if (auto* c = Manager::GetGameObj<HeroineConversation>()) if (c->eventPlayer().active()) return true;
    return panelOpen || previewWorkspace || pauseMenuOpen || SceneEditor::isOpen() || DebugPanel::isOpen();
}

bool ToonPanel::isPauseMenuOpen()
{
    return pauseMenuOpen;
}

// =========================================================
// F1 の押下でパネルを開閉し、マウスをカメラと切り替える
// =========================================================
LRESULT ToonPanel::handleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (!ImGui::GetCurrentContext())
        return 0;
    if (Manager::isLoading())
        return ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam);

    if (previewWorkspace && message == WM_SYSCOMMAND && (wParam & 0xfff0) == SC_KEYMENU)
        return 1;

    constexpr LPARAM previousKeyState = 1L << 30;
    if (auto* title = Manager::currentScene<Title>())
    {
        if (message == WM_KEYDOWN && (wParam == VK_F1 || wParam == VK_ESCAPE))
        {
            if (!(lParam & previousKeyState))
            {
                if (wParam == VK_F1) title->toggleEditor();
                else title->closeEditor();
            }
            return 1;
        }
        return ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam);
    }
    if (!previewWorkspace && message == WM_KEYDOWN && wParam == VK_ESCAPE)
    {
        if ((lParam & previousKeyState) == 0)
        {
            if (Dialogue::EventPanel::isOpen())
            {
                Dialogue::EventPanel::close();
                if (auto* c = Manager::GetGameObj<HeroineConversation>()) c->cancelEvent();
            }
            else if (auto* c = Manager::GetGameObj<HeroineConversation>(); c && c->eventPlayer().active()) c->cancelEvent();
            else if (SceneEditor::isBenchRestOpen())
                SceneEditor::closeBenchRest();
            else if (SceneEditor::isOpen())
                SceneEditor::close();
            else if (panelOpen)
                panelOpen = false;
            else if (DebugPanel::isOpen())
                DebugPanel::close();
            else if (SceneEditor::isPlaying())
                SceneEditor::toggle();
            else
                pauseMenuOpen = !pauseMenuOpen;

            updateUiInput(window);
        }
        return 1;
    }
    if (!previewWorkspace && message == WM_KEYDOWN && wParam == 'T' && !(lParam & previousKeyState)
        && !isOpen() && SceneEditor::tryOpenBenchRest())
    {
        updateUiInput(window);
        return 1;
    }
    if (!previewWorkspace && message == WM_KEYDOWN && wParam == VK_F4)
    {
        if ((lParam & previousKeyState) == 0 && !pauseMenuOpen && !Dialogue::EventPanel::isOpen()
            && !ImGui::GetIO().WantTextInput)
        {
            if (auto* sky = Manager::GetGameObj<SkyDome>())
                sky->clock().showConstellations = !sky->clock().showConstellations;
        }
        return 1;
    }
    if (!previewWorkspace && message == WM_KEYDOWN
        && (wParam == VK_F1 || ((wParam == VK_F2 || wParam == VK_F3) && SceneEditor::isAvailable())))
    {
        if (pauseMenuOpen || SceneEditor::isBenchRestOpen()) return 1;
        if ((lParam & previousKeyState) == 0)
        {
            if (wParam == VK_F2)
            {
                panelOpen = false;
                DebugPanel::close();
                SceneEditor::toggle();
            }
            else if (wParam == VK_F3)
            {
                panelOpen = false;
                SceneEditor::close();
                DebugPanel::toggle();
            }
            else
            {
                DebugPanel::close();
                SceneEditor::close();
                panelOpen = !panelOpen;
            }
            updateUiInput(window);
        }
        return 1;
    }

    if (isOpen())
        return ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam);

    return 0;
}

// =========================================================
// 描画前に調整値を更新し、そのフレームのモデルに反映
// =========================================================
void ToonPanel::beginImGuiFrame()
{
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();

    // スワップチェーンの解像度は固定。ウィンドウの拡縮に合わせて補正する。
    ImGuiIO& io = ImGui::GetIO();
    if (io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f)
        // ウィンドウと描画先でサイズが異なる場合の UI 座標を補正する。 担当:ozawa souma  日付:2026/12/01
        io.DisplayFramebufferScale = ImVec2(renderWidth() / io.DisplaySize.x, renderHeight() / io.DisplaySize.y);

    ImGui::NewFrame();
}

void ToonPanel::beginFrame()
{
    beginImGuiFrame();
    if (auto* c = Manager::GetGameObj<HeroineConversation>())
        c->pauseVoice(pauseMenuOpen || SceneEditor::isOpen() || SceneEditor::isBenchRestOpen());
    static bool previousUiOpen = false;
    const bool currentUiOpen = isOpen();
    if (currentUiOpen != previousUiOpen) { updateUiInput(GetWindow()); previousUiOpen = currentUiOpen; }
    if (!previewWorkspace && !pauseMenuOpen && !SceneEditor::isOpen()) DebugPanel::draw();
}

void ToonPanel::beginFrame(ToonSettings* settings, CameraOrbit* orbit)
{
    beginFrame();
    if (!panelOpen) return;
    ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(365.0f, 640.0f), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Player / Toon Lab"))
    {
        if (settings && orbit)
        {
            ImGui::PushItemWidth(-112.0f);
            editShading(*settings);
            editOutline(*settings);
            editCamera(*settings, *orbit);
            ImGui::PopItemWidth();
            editPreset(*settings, *orbit);
        }
        else
        {
            ImGui::TextUnformatted("Player and camera are unavailable.");
        }
    }
    ImGui::End();
}

// =========================================================
// 3D 描画が完了した後、Present の前にパネルを描画
// =========================================================
void ToonPanel::editAppearance(ToonSettings& settings, bool japanese)
{
    editShading(settings, japanese);
    editOutline(settings, japanese);
    if (ImGui::CollapsingHeader(japanese ? u8"光とモデルの向き" : "Light & model", ImGuiTreeNodeFlags_DefaultOpen))
        editLighting(settings, japanese);
}

void ToonPanel::draw()
{
    if (!previewWorkspace && !pauseMenuOpen && !SceneEditor::isOpen())
        if (auto* conversation = Manager::GetGameObj<HeroineConversation>()) AI::SubtitlePanel::draw(*conversation);
    if (!previewWorkspace && !pauseMenuOpen && !SceneEditor::isOpen()) DebugPanel::drawWorldMarkers();
    if (!previewWorkspace && !pauseMenuOpen && !SceneEditor::isOpen())
        if (auto* c = Manager::GetGameObj<HeroineConversation>())
        {
            Dialogue::EventPanel::drawEditor(*c);
            Dialogue::EventPanel::drawPlayback(*c);
        }
    drawPauseMenu();
    renderImGuiFrame();
}

void ToonPanel::renderImGuiFrame()
{
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}
