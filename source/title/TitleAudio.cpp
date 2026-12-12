#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleAudio.h"
#include "title/TitleSettings.h"
#include "ai/speech/SpeechSession.h"
#include "gameplay/Camera.h"
#include "heroine/Heroine.h"
#include <fstream>
#include <iterator>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

namespace
{
    using Microsoft::WRL::ComPtr;
    constexpr float mouthRate = 60;
    constexpr const char* voiceFiles[] = {
        "asset/Audio/Voice/UI/start.wav", "asset/Audio/Voice/UI/load.wav", "asset/Audio/Voice/UI/end.wav"
    };

    WAVEFORMATEX pcmFormat(unsigned int rate, unsigned short channels)
    {
        const auto align = static_cast<WORD>(channels * 2);
        return { WAVE_FORMAT_PCM, channels, rate, rate * align, align, 16, 0 };
    }

    bool loadMp3(Audio& audio, const wchar_t* path)
    {
        if (FAILED(MFStartup(MF_VERSION))) return false;
        const bool loaded = [&]()
        {
            ComPtr<IMFSourceReader> reader;
            if (FAILED(MFCreateSourceReaderFromURL(path, nullptr, &reader))) return false;
            constexpr DWORD stream = MF_SOURCE_READER_FIRST_AUDIO_STREAM;
            ComPtr<IMFMediaType> type;
            if (FAILED(MFCreateMediaType(&type))
                || FAILED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio))
                || FAILED(type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM))
                || FAILED(type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16))
                || FAILED(reader->SetCurrentMediaType(stream, nullptr, type.Get()))
                || FAILED(reader->GetCurrentMediaType(stream, type.ReleaseAndGetAddressOf()))) return false;
            UINT32 rate = 0, channels = 0, bits = 0;
            if (FAILED(type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate)) || rate == 0
                || FAILED(type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels)) || channels < 1 || channels > 2
                || FAILED(type->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits)) || bits != 16) return false;
            std::vector<BYTE> pcm;
            for (;;)
            {
                DWORD flags = 0;
                ComPtr<IMFSample> sample;
                if (FAILED(reader->ReadSample(stream, 0, nullptr, &flags, nullptr, &sample))
                    || (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))) return false;
                if (sample)
                {
                    ComPtr<IMFMediaBuffer> buffer;
                    BYTE* data = nullptr;
                    DWORD size = 0;
                    if (FAILED(sample->ConvertToContiguousBuffer(&buffer))
                        || FAILED(buffer->Lock(&data, nullptr, &size))) return false;
                    constexpr size_t limit = 32 * 1024 * 1024;
                    if (size > limit - pcm.size()) { buffer->Unlock(); return false; }
                    if (size) pcm.insert(pcm.end(), data, data + size);
                    buffer->Unlock();
                }
                if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
            }
            return audio.LoadPcm(pcmFormat(rate, static_cast<WORD>(channels)), pcm);
        }();
        MFShutdown();
        return loaded;
    }

    void startLoop(Audio& audio, const wchar_t* path)
    {
        if (!loadMp3(audio, path)) return;
        audio.SetVolume(0);
        audio.Play(true);
    }
}

void TitleAudio::init()
{
    shutdown();
    for (size_t i = 0; i < voices.size(); ++i)
    {
        auto& voice = voices[i];
        std::ifstream file(voiceFiles[i], std::ios::binary);
        Speech::Wave wave;
        const std::vector<BYTE> bytes{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
        if (!Speech::parseWave(bytes, wave) || wave.format != WAVE_FORMAT_PCM || wave.bits != 16 || wave.channels != 1
            || !voice.sound.LoadPcm(pcmFormat(wave.rate, 1), wave.data)) continue;
        const size_t frame = wave.rate / static_cast<unsigned int>(mouthRate);
        const size_t samples = wave.data.size() / sizeof(short);
        for (size_t start = 0; start < samples; start += frame)
        {
            const size_t end = std::min(start + frame, samples);
            float energy = 0;
            for (size_t n = start; n < end; ++n)
            {
                short sample;
                memcpy(&sample, wave.data.data() + n * sizeof(sample), sizeof(sample));
                const float normalized = sample / 32768.0f;
                energy += normalized * normalized;
            }
            const float rms = sqrtf(energy / static_cast<float>(end - start));
            voice.mouth.push_back(std::clamp((rms - 0.010f) * 8.0f, 0.0f, 1.0f));
        }
        voice.mouth.push_back(0);
    }
    startLoop(train, L"asset/Audio/BGM/trainInside.mp3");
    startLoop(bgm, L"asset/Audio/BGM/Title.mp3");
}

void TitleAudio::shutdown()
{
    for (auto& voice : voices)
    {
        voice.sound.Uninit();
        voice.mouth.clear();
    }
    train.Uninit();
    bgm.Uninit();
    current = -1;
    mouthOpen = 0;
}

void TitleAudio::positionVoice(Audio& sound, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings) const
{
    const auto mouth = heroine.mouthPosition(settings.mouthOffset);
    XMFLOAT3 local;
    XMStoreFloat3(&local, XMVector3TransformCoord(XMVectorSet(mouth.x, mouth.y, mouth.z, 1), camera.GetViewMatrix()));
    const float distance = std::max(0.1f, std::sqrt(local.x * local.x + local.y * local.y + local.z * local.z));
    sound.SetMonoPan(settings.panStrength * local.x / distance);
    sound.SetVolume(settings.voiceVolume / (1.0f + settings.distanceFalloff * distance));
}

void TitleAudio::select(int item, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings)
{
    if (item < 0 || item >= static_cast<int>(voices.size()) || (item == current && speaking())) return;
    if (current >= 0) voices[current].sound.Stop();
    current = -1;
    auto& voice = voices[item];
    if (voice.mouth.empty()) return;
    positionVoice(voice.sound, camera, heroine, settings);
    if (voice.sound.Play()) current = item;
}

void TitleAudio::update(Camera& camera, Heroine& heroine, float seconds, const TitleAudioSettings& settings)
{
    float target = 0;
    if (speaking())
    {
        auto& voice = voices[current];
        positionVoice(voice.sound, camera, heroine, settings);
        const float frame = voice.sound.PlaybackSeconds() * mouthRate;
        const size_t low = std::min(static_cast<size_t>(frame), voice.mouth.size() - 1);
        const size_t high = std::min(low + 1, voice.mouth.size() - 1);
        const float amount = voice.mouth[low] + (voice.mouth[high] - voice.mouth[low]) * (frame - floorf(frame));
        target = std::min(1.0f, amount * settings.lipSyncStrength);
    }
    else current = -1;
    mouthOpen += (target - mouthOpen) * (1.0f - expf(-32.0f * std::clamp(seconds, 0.0f, 0.1f)));
    heroine.setSpeechMouth(mouthOpen);
}

void TitleAudio::setBackgroundGain(float gain, const TitleAudioSettings& settings)
{
    const float fade = std::clamp(gain, 0.0f, 1.0f);
    train.SetVolume(settings.trainVolume * fade);
    bgm.SetVolume(settings.bgmVolume * fade);
}
bool TitleAudio::speaking() const { return current >= 0 && voices[current].sound.Playing(); }
