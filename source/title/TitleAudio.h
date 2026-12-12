#pragma once
#include "audio/audio.h"
#include <array>

class Camera;
class Heroine;
struct TitleAudioSettings;

class TitleAudio
{
public:
    void init();
    void shutdown();
    void select(int item, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings);
    void update(Camera& camera, Heroine& heroine, float seconds, const TitleAudioSettings& settings);
    void setBackgroundGain(float gain, const TitleAudioSettings& settings);
    bool speaking() const;

private:
    struct Voice
    {
        Audio sound{ nullptr };
        std::vector<float> mouth;
    };
    void positionVoice(Audio& sound, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings) const;
    std::array<Voice, 3> voices;
    Audio train{ nullptr };
    Audio bgm{ nullptr };
    int current = -1;
    float mouthOpen = 0;
};
