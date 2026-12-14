#pragma once

#include <xaudio2.h>
#include <vector>
#include "framework/component.h"

class Audio : public Component
{
private:
    static IXAudio2* m_Xaudio;
    static IXAudio2MasteringVoice* m_MasteringVoice;
    static bool m_ComInitialized;

    IXAudio2SourceVoice* m_SourceVoice = nullptr;
    std::vector<BYTE> m_SoundData;
    unsigned int m_SampleRate = 0;
    unsigned int m_BlockAlign = 0;
    UINT64 m_StartSample = 0;
    bool playAt(bool loop, UINT32 firstSample);

public:
    static void InitMaster();
    static void UninitMaster();

    using Component::Component;
    ~Audio() override;

    void Uninit() override;
    bool Load(const char* fileName);
    bool Load(const wchar_t* fileName);
    bool Play(bool loop = false);
    bool PlayFrom(float seconds);
    bool LoadPcm(const WAVEFORMATEX& format, const std::vector<BYTE>& data);
    bool Playing() const;
    float PlaybackSeconds() const;
    void Pause(bool paused);
    void Stop();
    void SetVolume(float volume);
    void SetPlaybackRate(float rate) { if (m_SourceVoice) m_SourceVoice->SetFrequencyRatio(rate); }
    void SetMonoPan(float pan);
};
