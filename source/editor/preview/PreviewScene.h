// =========================================================
// ファイルの情報[PreviewScene.h]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#pragma once

#include <memory>
#include "framework/Scene.h"
#include "framework/GameObject.h"
#include "graphics/effects/Explosion.h"
#include "graphics/toon/ToonShader.h"
#include "graphics/animation/animationModel.h"
#include "editor/preview/PreviewPanel.h"
#include "editor/preview/PreviewCamera.h"
#include "editor/preview/PreviewGrid.h"
#include "editor/preview/PreviewRecovery.h"
#include "editor/preview/PreviewProfiler.h"
#include "editor/preview/PoseGhost.h"
#include "editor/preview/RigEditor.h"
#include "editor/preview/timeline/TimelineData.h"

class PreviewScene : public Scene
{
private:
    GameObject m_modelAnchor;
    std::unique_ptr<AnimationModel> m_model;
    ToonShader m_toonShader;
    Explosion m_effect;
    PreviewTimeline m_timeline;
    PreviewControls m_controls;
    PreviewCamera m_camera;
    PreviewGrid m_grid;
    PreviewRecovery m_recovery;
    PreviewProfiler m_profiler;
    PoseGhost m_ghost;
    RigEditor m_rig;
    bool m_samplingBase = false;
    std::string m_lastClip;
    float m_lastTime = -1;

    bool loadModel(const char* path);
    bool selectMotion(const std::string& name);
    void sampleModel();

public:
    void Init() override;
    void Uninit() override;
    void Update() override;
    void Draw() override;
};
