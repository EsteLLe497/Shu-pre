// =========================================================
// ファイルの情報[Title.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "framework/Scene.h"
#include "title/TitleSettings.h"
#include "title/TitleShadow.h"
#include "title/TitleAtmosphere.h"
#include "title/TitleTrainMotion.h"
#include <string>
#include <array>
#include <vector>

class Camera;
class Heroine;
class TitleTrain;
class TitleLandscape;
class SkyDome;

class Title : public Scene
{
public:
	void Init() override;
	void Uninit() override;
	void Update() override;
	void Draw() override;
    void drawEditor();
    void drawShadows(const DirectX::XMFLOAT4& sun, LabLightingFrame* frame);
    void drawAtmosphere();
    void toggleEditor() { editorOpen = !editorOpen; }
    void closeEditor() { editorOpen = false; }

private:
    void applySettings();
    void updateCursorLook();
    TitleSettings settings;
    TitleShadow shadow;
    TitleAtmosphere atmosphere;
    TitleTrainMotion trainMotion;
    Camera* camera = nullptr;
    Heroine* heroine = nullptr;
    TitleTrain* train = nullptr;
    TitleLandscape* landscape = nullptr;
    SkyDome* sky = nullptr;
    bool editorOpen = true;
    bool sittingReady = false;
    bool changingScene = false;
    std::string status;
    std::array<std::vector<float>, 4> routeFrameTimes;
    size_t previousRouteSection = 0;
    bool measuringRoute = false;
};

