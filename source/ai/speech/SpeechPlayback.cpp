#include "framework/main.h"
#include "audio/audio.h"
#include "ai/speech/DialogueVoice.h"
#include <cmath>
#include "ai/speech/SpeechPlayback.h"

Speech::Playback::Playback(GameObject* owner) : m_audio(new Audio(owner)) {}
Speech::Playback::~Playback() { stop(); }

void Speech::Playback::load(const std::string& profile)
{
    stop(); m_profile = profile; config = {}; m_voices.clear();
    if (!loadConfig("asset/ai/heroines/" + profile + "/voice.json", config, m_status)) config.enabled = false;
    else if (m_status.empty()) m_status = config.enabled ? u8"AivisSpeech音声を使用します。" : u8"音声OFF（字幕のみ）";
}
bool Speech::Playback::save()
{
    if (m_profile.empty()) return false;
    if (!saveConfig("asset/ai/heroines/" + m_profile + "/voice.json",config,m_status)) return false;
    m_status = u8"このヒロインの音声設定を保存しました。"; return true;
}
bool Speech::Playback::speak(const std::string& text)
{
    stop();
    if (!config.enabled) return false;
    if (!config.valid()) { m_status = u8"音声設定が不正です。字幕のみで続けます。"; return false; }
    m_session.submit({ config,text,false }); m_waiting = true; m_status = u8"音声を準備しています。"; return true;
}
bool Speech::Playback::playWave(const Wave& wave)
{
    WAVEFORMATEX format{}; format.wFormatTag = wave.format; format.nChannels = wave.channels; format.nSamplesPerSec = wave.rate;
    format.wBitsPerSample = wave.bits; format.nBlockAlign = format.nChannels * format.wBitsPerSample / 8; format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (m_audio->LoadPcm(format,wave.data))
    {
        m_audio->SetVolume(config.volume);
        if (m_audio->Play()) { m_duration = wave.duration(); m_audio->Pause(m_paused); m_status = u8"音声を再生中"; return true; }
    }
    return false;
}

bool Speech::Playback::playRecording(const std::string& name)
{
    stop();
    if (!config.enabled) { m_status = u8"音声OFF（字幕のみ）"; return false; }
    DialogueVoice::Clip clip;
    if (!DialogueVoice::load(name, clip, m_status)) return false;
    if (!playWave(clip.wave)) { m_status = u8"WAVを再生できません。"; return false; }
    m_track = std::move(clip.track);
    m_strength = clip.strength;
    return true;
}

TitleMouthPose Speech::Playback::mouth(float dt)
{
    if (m_track.duration <= 0 || !playing()) return m_pose = {};
    if (!m_paused)
    {
        const auto target = m_track.sample(elapsed(), m_strength);
        const float blend = 1 - std::exp(-55.0f * std::clamp(dt, 0.0f, 0.1f));
        for (size_t i = 0; i < target.size(); ++i) m_pose[i] += (target[i] - m_pose[i]) * blend;
    }
    return m_pose;
}

Speech::Playback::Tick Speech::Playback::update()
{
    if (synchronized() && !playing() && m_status == u8"音声を再生中") m_status = u8"音声再生終了";
    Result result; if (!m_session.poll(result)) return Tick::none;
    m_status = result.status;
    if (result.list) { if (result.success) m_voices = std::move(result.voices); return Tick::none; }
    if (!m_waiting) return Tick::none;
    m_waiting = false;
    if (result.success)
    {
        if (playWave(result.wave)) return Tick::started;
        m_status = u8"音声を再生できません。字幕のみで続けます。";
    }
    else m_status += u8" 字幕のみで続けます。";
    return Tick::fallback;
}
void Speech::Playback::stop() { m_track = {}; m_pose = {}; m_session.cancel(); m_waiting = false; m_duration = 0; m_skipped = false; if (m_audio) m_audio->Stop(); }
void Speech::Playback::skip() { m_session.cancel(); m_waiting = false; m_skipped = true; m_audio->Stop(); m_status = u8"音声をスキップしました。"; }
bool Speech::Playback::playing() const { return !m_skipped && m_duration > 0 && m_audio->Playing(); }
float Speech::Playback::elapsed() const { return m_skipped || (m_duration > 0 && !m_audio->Playing()) ? m_duration : std::min(m_duration,m_audio->PlaybackSeconds()); }
void Speech::Playback::pause(bool value) { if (value != m_paused) { m_paused = value; m_audio->Pause(value); } }
void Speech::Playback::refreshVoices() { if (!busy()) { m_session.submit({config,"",true}); m_status = u8"話者一覧を取得中"; } }
