// =========================================================
// ファイルの情報[Title.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "Scene.h"
#include "TitleSettings.h"
#include <string>

class Camera;
class Heroine;
class TitleTrain;

class Title : public Scene
{
public:
	void Init() override;
	void Uninit() override;
	void Update() override;
	void Draw() override;
    void drawEditor();
    void toggleEditor() { editorOpen = !editorOpen; }
    void closeEditor() { editorOpen = false; }

private:
    void applySettings();
    void updateCursorLook();
    TitleSettings settings;
    Camera* camera = nullptr;
    Heroine* heroine = nullptr;
    TitleTrain* train = nullptr;
    bool editorOpen = true;
    bool sittingReady = false;
    bool changingScene = false;
    std::string status;
};

