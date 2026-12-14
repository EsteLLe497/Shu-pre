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
    constexpr char lipSyncPath[] = "asset/Audio/Voice/UI/lip-sync.cfg";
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

void TitleAudio::init(bool background)
{
    shutdown();
    for (size_t i = 0; i < externalItem; ++i)
    {
        auto& voice = voices[i];
        std::ifstream file(voiceFiles[i], std::ios::binary);
        Speech::Wave wave;
        const std::vector<BYTE> bytes{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
        if (!Speech::parseWave(bytes, wave) || wave.format != WAVE_FORMAT_PCM || wave.bits != 16 || wave.channels != 1
            || !voice.sound.LoadPcm(pcmFormat(wave.rate, 1), wave.data)) continue;
        voice.mouth.analyze(wave.data, wave.rate);
    }
    loadLipSync();
    if (!background) return;
    startLoop(train, L"asset/Audio/BGM/trainInside.mp3");
    startLoop(bgm, L"asset/Audio/BGM/Title.mp3");
}

void TitleAudio::restart()
{
    closePreview();
    stopVoice();
    mouthPoseWeights = {};
    train.SetVolume(0);
    bgm.SetVolume(0);
    train.Play(true);
    bgm.Play(true);
}

void TitleAudio::shutdown()
{
    for (auto& voice : voices)
    {
        voice.sound.Uninit();
        voice.mouth = {};
    }
    train.Uninit();
    bgm.Uninit();
    current = previewItem = -1;
    menuVoice = false;
    heldShape = TitleLipSync::automatic;
    sampleOffset = previewCursor = 0;
    mouthPoseWeights = {};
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

void TitleAudio::select(int item, Camera& camera, Heroine& heroine, const TitleAudioSettings& settings, VoiceSource source)
{
    closePreview();
    const bool fromMenu = source == VoiceSource::menu;
    if (item < 0 || item >= externalItem
        || (item == current && menuVoice == fromMenu && speaking())) return;
    positionVoice(voices[item].sound, camera, heroine, settings);
    playVoice(item, 0);
    menuVoice = fromMenu && current >= 0;
}

void TitleAudio::cancelMenuVoice()
{
    if (menuVoice) stopVoice();
}

void TitleAudio::stopVoice()
{
    if (current >= 0) voices[current].sound.Stop();
    current = -1;
    menuVoice = false;
}

void TitleAudio::playVoice(int item, float seconds)
{
    stopVoice();
    auto& voice = voices[item];
    if (voice.mouth.duration <= 0) return;
    if (voice.sound.PlayFrom(seconds))
    {
        current = item;
        sampleOffset = seconds;
    }
}

void TitleAudio::update(Camera& camera, Heroine& heroine, float seconds, const TitleAudioSettings& settings)
{
    if (speaking()) positionVoice(voices[current].sound, camera, heroine, settings);
    updateMouth(seconds, settings);
    heroine.setSpeechMouth(mouthPoseWeights);
}

void TitleAudio::updateMouth(float seconds, const TitleAudioSettings& settings)
{
    TitleMouthPose target{};
    if (speaking())
    {
        auto& voice = voices[current];
        target = voice.mouth.sample(sampleOffset + voice.sound.PlaybackSeconds(), settings.lipSyncStrength);
    }
    else
    {
        if (current >= 0 && current == previewItem) previewCursor = voices[current].mouth.duration;
        current = -1;
        menuVoice = false;
        if (previewItem >= 0 && heldShape == TitleLipSync::automatic)
            target = voices[previewItem].mouth.sample(previewCursor, settings.lipSyncStrength);
        else if (previewItem >= 0 && heldShape > TitleLipSync::closed)
            target[heldShape - 1] = 1.0f;
    }
    const float blend = previewItem >= 0 && !speaking() ? 1.0f
        : 1.0f - expf(-55.0f * std::clamp(seconds, 0.0f, 0.1f));
    for (size_t i = 0; i < target.size(); ++i) mouthPoseWeights[i] += (target[i] - mouthPoseWeights[i]) * blend;
}

bool TitleAudio::setExternalVoice(unsigned int rate, const std::vector<unsigned char>& pcm, TitleLipSync track)
{
    auto& voice = voices[externalItem];
    if (!voice.sound.LoadPcm(pcmFormat(rate, 1), pcm)) return false;
    voice.mouth = std::move(track);
    previewAt(externalItem, 0);
    mouthPoseWeights = {};
    return true;
}

void TitleAudio::previewAt(int item, float seconds)
{
    stopVoice();
    previewItem = item;
    previewCursor = std::clamp(seconds, 0.0f, voices[item].mouth.duration);
    heldShape = TitleLipSync::automatic;
}

void TitleAudio::previewPose(int shape)
{
    if (previewItem < 0) return;
    previewAt(previewItem, previewSeconds());
    heldShape = shape;
}

void TitleAudio::playPreview(const TitleAudioSettings& settings)
{
    if (previewItem < 0) return;
    heldShape = TitleLipSync::automatic;
    const float end = voices[previewItem].mouth.duration;
    voices[previewItem].sound.SetVolume(settings.voiceVolume);
    playVoice(previewItem, previewCursor < end ? previewCursor : 0.0f);
}

void TitleAudio::closePreview()
{
    if (previewItem < 0) return;
    if (current == previewItem) stopVoice();
    previewItem = -1;
    heldShape = TitleLipSync::automatic;
    previewCursor = 0;
}

float TitleAudio::previewSeconds() const
{
    return previewPlaying() ? sampleOffset + voices[current].sound.PlaybackSeconds() : previewCursor;
}

void TitleAudio::editLipRange(int item, float first, float last, int shape)
{
    auto& track = voices[item].mouth;
    if (track.overrides.empty() || !std::isfinite(first) || !std::isfinite(last)) return;
    if (last < first) std::swap(first, last);
    const auto frame = [&](float time) { return std::round(std::clamp(time, 0.0f, track.duration) * TitleLipSync::framesPerSecond); };
    const size_t begin = std::min(static_cast<size_t>(frame(first)), track.overrides.size() - 1);
    const size_t end = std::max(begin + 1, std::min(static_cast<size_t>(frame(last)), track.overrides.size()));
    std::fill(track.overrides.begin() + begin, track.overrides.begin() + end, shape);
}

bool TitleAudio::loadLipSync()
{
    std::ifstream input(lipSyncPath);
    int version = 0;
    std::string signature;
    if (!(input >> signature >> version) || signature != "titleLipSync" || version != 1) return false;
    std::array<std::vector<int>, 3> candidate;
    for (size_t i = 0; i < candidate.size(); ++i)
        candidate[i].assign(voices[i].mouth.overrides.size(), TitleLipSync::automatic);
    while (!(input >> std::ws).eof())
    {
        size_t item = 0, first = 0, last = 0;
        int shape = 0;
        if (!(input >> item >> first >> last >> shape) || item >= candidate.size() || first >= last
            || last > candidate[item].size() || shape < TitleLipSync::closed || shape > TitleLipSync::o) return false;
        auto& frames = candidate[item];
        if (std::any_of(frames.begin() + first, frames.begin() + last,
            [](int cue) { return cue != TitleLipSync::automatic; })) return false;
        std::fill(frames.begin() + first, frames.begin() + last, shape);
    }
    for (size_t i = 0; i < candidate.size(); ++i) voices[i].mouth.overrides.swap(candidate[i]);
    return true;
}

bool TitleAudio::saveLipSync() const
{
    const std::string temporary = std::string(lipSyncPath) + ".tmp";
    std::ofstream output(temporary);
    output << "titleLipSync 1\n";
    for (size_t item = 0; item < externalItem; ++item)
    {
        const auto& frames = voices[item].mouth.overrides;
        for (size_t first = 0; first < frames.size();)
        {
            size_t last = first + 1;
            while (last < frames.size() && frames[last] == frames[first]) ++last;
            if (frames[first] != TitleLipSync::automatic)
                output << item << ' ' << first << ' ' << last << ' ' << frames[first] << '\n';
            first = last;
        }
    }
    output.close();
    if (!output.fail() && MoveFileExA(temporary.c_str(), lipSyncPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileA(temporary.c_str());
    return false;
}

void TitleAudio::setBackgroundGain(float gain, const TitleAudioSettings& settings)
{
    const float fade = std::clamp(gain, 0.0f, 1.0f);
    train.SetVolume(settings.trainVolume * fade);
    bgm.SetVolume(settings.bgmVolume * fade);
}
bool TitleAudio::speaking() const { return current >= 0 && voices[current].sound.Playing(); }
