#pragma once
#include "audio/audio.h"
#include "title/TitleLipSync.h"
#include <array>

class Camera;
class Heroine;
struct TitleAudioSettings;

class TitleAudio
{
public:
    enum class VoiceSource { menu, audition };
    void init();
    void restart();
    void shutdown();
    void select(int item, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings, VoiceSource source);
    int playingMenuItem() const { return menuVoice && speaking() ? current : -1; }
    void cancelMenuVoice();
    void update(Camera& camera, Heroine& heroine, float seconds, const TitleAudioSettings& settings);
    void setBackgroundGain(float gain, const TitleAudioSettings& settings);
    bool speaking() const;
    const TitleLipSync& lipTrack(int item) const { return voices[item].mouth; }
    void previewAt(int item, float seconds);
    void previewPose(int shape);
    void playPreview(Camera& camera, Heroine& heroine, const TitleAudioSettings& settings);
    void closePreview();
    bool previewPlaying() const { return previewItem >= 0 && current == previewItem && speaking(); }
    float previewSeconds() const;
    const TitleMouthPose& mouthPose() const { return mouthPoseWeights; }
    void editLipRange(int item, float first, float last, int shape);
    bool saveLipSync() const;
    bool loadLipSync();

private:
    struct Voice
    {
        Audio sound{ nullptr };
        TitleLipSync mouth;
    };
    void stopVoice();
    void playVoice(int item, float seconds, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings);
    void positionVoice(Audio& sound, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings) const;
    std::array<Voice, 3> voices;
    Audio train{ nullptr };
    Audio bgm{ nullptr };
    int current = -1;
    bool menuVoice = false;
    int previewItem = -1;
    int heldShape = TitleLipSync::automatic;
    float sampleOffset = 0;
    float previewCursor = 0;
    TitleMouthPose mouthPoseWeights{};
};
