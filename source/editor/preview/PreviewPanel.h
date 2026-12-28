// =========================================================
// ファイルの情報[PreviewPanel.h]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#pragma once

#include <functional>
#include <string>
#include <vector>
#include "graphics/animation/ActionSequence.h"
#include "editor/preview/timeline/TimelineData.h"
#include "editor/preview/PreviewWorkspace.h"
#include "heroine/HeroineSkirt.h"
#include "editor/preview/PreviewPerformance.h"
#include "editor/preview/PartEditor.h"
struct ToonSettings;
class PreviewCamera;

enum class InspectorTab
{
    Motion,
    Expression,
    LipSync,
    Gaze,
    Hair,
    Skirt,
    Effect,
    Appearance,
    Parts
};

struct PreviewControls
{
    PreviewWorkspace workspace;
    HeroineSkirt skirt;
    PartEditor parts;
    PreviewPerformance performance;
    EditHistory<ActionSequence> actions;
    bool actionLoaded = false;
    bool showAssets = true;
    bool openMotionTab = false;
    bool openRig = false;
    bool showStage = true;
    char assetSearch[128] = {};
    bool refreshAudio = true;
    bool showInspector = true;
    bool showTimeline = true;
    bool showHelp = false;
    bool showProfiler = false;
    bool showRecovery = false;
    bool backupNow = false;
    InspectorTab activeTab = InspectorTab::Motion;
    std::string notice;
    double noticeUntil = 0;
    bool showGrid = true;
    float gridSpacing = 0.20f;
    std::string clipName = "Walk";
    std::vector<std::string> motionNames;
    bool bindPose = false;
    std::vector<std::string> characterPaths;
    std::string loadedCharacterPath;
    const char* motionStatus = nullptr;
    int morphIndex = 0;
    int baseMorphIndex = -1;
    std::vector<MorphTarget> extraMorphs;
    float effectX = 0.75f;
    float effectHeight = 0.20f;
    bool showWorldAxes = false;
    char characterPath[512]{};
    std::string assetStatus;
    const char* shaderStatus = nullptr;
    char actionName[70] = "HeroineAction";
    std::vector<std::string> savedActionNames;
    std::string actionStatus;
};

namespace PreviewPanel
{
    bool draw(PreviewTimeline& timeline, PreviewControls& controls, PreviewCamera& camera, ToonSettings& shader,
              const std::vector<std::string>& morphs, const std::function<bool(const std::string&)>& selectMotion,
              const std::function<double()>& clipDuration);
}
