#pragma once
#include <map>
#include <memory>

#include "editor/preview/PreviewWorkspace.h"
#include "editor/preview/PoseOverlay.h"
#include "title/TitleAudio.h"
#include "editor/EditHistory.h"
#include "ai/events/PerformanceTimeline.h"
#include "title/TitleSettings.h"
#include "heroine/HeroineLookAt.h"

class AnimationModel;
struct ImGuiTextFilter;
struct PreviewTimeline;

class PreviewPerformance
{
public:
    void init();
    void shutdown() { audio.shutdown(); voices.clear(); }
    void dragAsset(bool voice, const std::string& value, const char* label);
    void updateAssetDrag();
    bool draggingAsset() const { return assetDragging; }
    bool draggingVoice() const { return voiceDrag; }
    const std::string& dragValue() const { return assetValue; }
    float prepareVoice(const std::string& name, int copy = 0);
    const TitleLipSync* voiceTrack(const std::string& name) const;
    static const char* audioLabel(const std::string& name);
    void syncActionAudio(const PreviewTimeline& action);
    void bind(AnimationModel& model, const std::string& path);
    void drawLip();
    void drawAudioAssets(const ImGuiTextFilter& filter, bool refresh);
    void saveVoice();
    unsigned long long revision() const { return history.revision(); }
    std::string voiceSnapshot() const;
    bool restoreVoiceSnapshot(const std::string& data);
    void saveSettings();
    void captureSettings();
    void restoreSettings(bool redo);
    EditHistory<TitleSettings> settingsHistory;
    void recoverKeys();
    void captureEdits();
    void restoreEdit(bool redo);
    void transport(int command);
    void pauseVoice() { if (audio.previewPlaying()) audio.previewAt(lipItem, audio.previewSeconds()); }
    void markLoop(bool start);
    void toggleLoop() { loopEnabled = !loopEnabled; if (loopEnabled) validateLoop(); }
    void copyKeys();
    bool canUndo() const { return history.canUndo(); }
    bool canRedo() const { return history.canRedo(); }
    bool dirty() const { return unsaved || keysDirty; }
    bool external() const { return lipItem == TitleAudio::externalItem; }
    bool keyMode() const { return external() && editingKeys; }
    const std::string& message() const { return status; }
    void importWave();
    void keyCommand(int command);
    void drawVoiceTimeline();
    bool syncBody = false;
    float voiceTime() const { return audio.previewSeconds(); }
    void drawHair();
    void drawGaze();
    void drawSettings();
    void update(AnimationModel& model, float seconds, DirectX::FXMMATRIX modelView, PreviewWorkspace::Rect viewport);
    void locateFace(AnimationModel& model, DirectX::FXMMATRIX world);
    void apply(AnimationModel& model, bool useTitleHair);
    PoseOverlay overlay;
    void drawOverlay(DirectX::FXMMATRIX transform, PreviewWorkspace::Rect viewport, bool interactive);
    bool openLipTab = false;
    bool lipActive = false;
    bool focusFace = false;
    DirectX::XMFLOAT3 face{ 0, 1.52f, 0 };

private:
    struct Edit
    {
        std::vector<int> shapes;
        std::string keys;
        float strength;
    };
    Edit snapshot() const;
    void resetHistory();
    EditHistory<Edit> history;
    Edit previous{}, baseline{};
    int historyItem = -1;
    TitleSettings settings, previousSettings;
    bool assetDragging = false, voiceDrag = false;
    std::string assetValue, assetLabel;
    TitleAudio audio;
    struct Player
    {
        TitleAudio sound;
        int item = -1;
        float strength = 1;
        bool used = false;
        int index = -1;
    };
    std::map<std::pair<std::string,int>,std::unique_ptr<Player>> voices;
    TitleMouthPose mixedMouth{};
    bool actionSpeaking = false, wasActionSpeaking = false;
    HeroineHairWind hair;
    HeroineLookAt look;
    HeroineLookAtSettings dialogueLook;
    HeroineGesture gesture;
    HeroineExpression expression;
    Dialogue::Node line;
    Dialogue::LayerPose layers;
    std::string modelPath, failedLayer;
    std::vector<std::string> motions;
    int selectedLayer = 0;
    int previewLayer = -1; // -1: full mix, 0: base, 1..5: one dialogue layer
    void drawLayerMonitor();
    bool maskMissing = false;
    std::vector<bool> highlighted;
    Dialogue::Timeline timeline;
    bool editingKeys = false;
    bool keysDirty = false;
    bool settingsSaved = false;
    std::array<std::string, 4> bones;
    std::array<std::string, 5> vowels;
    std::vector<std::pair<std::string, float>> mouth;
    std::string status;
    bool testGaze = false;
    bool wasLip = false;
    bool loadRecording(const std::string& name);
    bool recordingList(const ImGuiTextFilter* filter);
    std::vector<std::string> recordings;
    std::string recording, draftSlot;
    unsigned long long fingerprint = 0;
    float voiceStrength = 1;
    bool unsaved = false;
    int lipItem = 0;
    void validateLoop();
    bool loopEnabled = false;
    float loopStart = 0, loopEnd = 0;
    float lipRangeStart = 0;
    float lipRangeEnd = 0.1f;
};
