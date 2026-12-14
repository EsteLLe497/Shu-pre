#pragma once
#include "ai/speech/SpeechSession.h"
#include "title/TitleLipSync.h"
#include <memory>
class Audio;
class GameObject;
namespace Speech
{
    class Playback
    {
    public:
        enum class Tick { none, started, fallback };
        explicit Playback(GameObject* owner);
        ~Playback();
        void load(const std::string& profile);
        bool save();
        bool speak(const std::string& text);
        bool playRecording(const std::string& name);
        TitleMouthPose mouth(float dt);
        Tick update();
        void stop();
        void skip();
        void pause(bool value);
        void refreshVoices();
        bool waiting() const { return m_waiting; }
        bool playing() const;
        bool busy() const { return waiting() || playing(); }
        bool synchronized() const { return m_duration > 0; }
        float duration() const { return m_duration; }
        float elapsed() const;
        const std::string& status() const { return m_status; }
        const std::vector<Voice>& voices() const { return m_voices; }
        Config config;
    private:
        bool playWave(const Wave& wave);
        TitleLipSync m_track;
        TitleMouthPose m_pose{};
        float m_strength = 1;
        Session m_session;
        std::unique_ptr<Audio> m_audio;
        std::string m_profile, m_status;
        std::vector<Voice> m_voices;
        bool m_waiting = false, m_skipped = false, m_paused = false;
        float m_duration = 0;
    };
}
