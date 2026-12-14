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
    void init(bool background = true);
    void restart();
    void shutdown();
    void select(int item, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings, VoiceSource source);
    int playingMenuItem() const { return menuVoice && speaking() ? current : -1; }
    void cancelMenuVoice();
    void update(Camera& camera, Heroine& heroine, float seconds, const TitleAudioSettings& settings);
    void setBackgroundGain(float gain, const TitleAudioSettings& settings);
    bool speaking() const;
    void restoreOverrides(int item, const std::vector<int>& values)
    {
        auto& track = voices[item].mouth;
        if (track.overrides.size() == values.size()) track.overrides = values;
    }
    const TitleLipSync& lipTrack(int item) const { return voices[item].mouth; }
    void updateMouth(float seconds, const TitleAudioSettings& settings);
    static constexpr int externalItem = 3;
    bool setExternalVoice(unsigned int rate, const std::vector<unsigned char>& pcm, TitleLipSync track);
    void previewAt(int item, float seconds);
    void previewPose(int shape);
    void playPreview(const TitleAudioSettings& settings);
    void closePreview();
    void setPreviewVolume(float volume)
    {
        if (previewItem >= 0) voices[previewItem].sound.SetVolume(volume);
    }
    void setPreviewRate(float rate)
    {
        if (previewItem >= 0) voices[previewItem].sound.SetPlaybackRate(rate);
    }
    bool previewPlaying() const { return previewItem >= 0 && current == previewItem && speaking(); }
    bool previewFinished() const { return previewItem >= 0 && current == previewItem && !speaking(); }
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
    void playVoice(int item, float seconds);
    void positionVoice(Audio& sound, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings) const;
    std::array<Voice, externalItem + 1> voices;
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
