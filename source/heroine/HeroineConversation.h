#pragma once
#include "framework/GameObject.h"
#include "ai/dialogue/DialogueSession.h"
#include "ai/profile/HeroineProfile.h"
#include "ai/events/ConversationEvent.h"
#include <unordered_map>
namespace Speech { class Playback; }

// Main-thread adapter. The AI worker receives values, never pointers into the world.
class HeroineConversation : public GameObject
{
public:
    HeroineConversation();
    ~HeroineConversation() override;
    struct Line { bool heroine; std::string text; };
    void Init() override;
    void Update() override;
    void Draw() override {};
    void Uninit() override;
    bool ask(const std::string& text);
    void cancel();
    void clear();
    bool busy() const { return m_session && m_session->busy(); }
    AI::DialogueConfig& config() { return m_config; }
    bool saveConfig();
    bool loadConfig();
    bool reloadProfiles();
    bool selectProfile(const std::string& id);
    void setAutomaticProfile(bool value);
    bool automaticProfile() const { return m_automaticProfile; }
    const AI::HeroineProfile& profile() const { return m_profile; }
    const std::vector<AI::HeroineProfile>& profiles() const { return m_profiles; }
    const std::string& profileStatus() const { return m_profileStatus; }
    const std::string& promptStatus() const { return m_promptStatus; }
    void showSubtitle();
    void setSubtitleDuration(float seconds);
    float subtitleElapsed() const { return m_subtitleDuration - m_subtitleSeconds; }
    const std::string& subtitle() const { return m_subtitle; }
    bool subtitleVisible() const;
    bool voiceSynchronized() const;
    bool voiceBusy() const;
    float subtitlePageTime(float textDuration) const;
    void skipVoice();
    void pauseVoice(bool paused);
    Speech::Playback* speech() { return m_speech.get(); }
    const std::string& status() const { return m_status; }
    const std::vector<Line>& lines() const { return m_lines; }
    HeroineEmotion emotion() const { return m_emotion; }
    HeroineGestureKind gestureKind() const { return m_gesture; }
    const std::string& gesturePlaybackStatus() const { return m_gesturePlaybackStatus; }
    float lastElapsedSeconds() const { return m_lastElapsed; }
    const std::vector<Dialogue::Event>& events() const { return m_events; }
    const Dialogue::Progress& eventProgress() const { return m_eventProgress; }
    const Dialogue::EventPlayer& eventPlayer() const { return m_eventPlayer; }
    const std::string& eventStatus() const { return m_eventStatus; }
    std::string eventFolder() const;
    bool reloadEvents();
    bool saveEvent(const Dialogue::Event& event);
    bool startEvent(const Dialogue::Event& event, bool preview = false);
    bool triggerEvent(const std::string& trigger);
    void advanceEvent(int choice = -1);
    void cancelEvent();
    bool resetEventRecord(const std::string& id);
    bool setEventFlag(const std::string& id, bool value);
    std::string eventBlocked(const Dialogue::Event& event) const;

private:
    std::unique_ptr<AI::DialogueSession> m_session;
    std::unique_ptr<Speech::Playback> m_speech;
    void beginSubtitlePlayback();
    AI::DialogueConfig m_config;
    std::vector<Line> m_lines;
    std::string m_subtitle;
    std::string m_status;
    float m_subtitleSeconds = 0;
    float m_subtitleDuration = 0;
    float m_lastElapsed = 0;
    HeroineEmotion m_emotion = HeroineEmotion::neutral;
    HeroineGestureKind m_gesture = HeroineGestureKind::none;
    bool m_cancelling = false;
    bool m_waitingReply = false;
    std::string m_gesturePlaybackStatus;
    bool syncProfile(bool force = false);
    bool activateProfile(const AI::HeroineProfile& profile, bool force);
    bool m_automaticProfile = true;
    std::string m_profileModelPath, m_profileStatus, m_promptStatus;
    AI::HeroineProfile m_profile;
    std::vector<AI::HeroineProfile> m_profiles;
    std::unordered_map<std::string, std::vector<AI::DialogueTurn>> m_profileHistories;
    std::unordered_map<std::string, std::vector<Line>> m_profileLines;
    std::vector<Dialogue::Event> m_events;
    Dialogue::Progress m_eventProgress;
    Dialogue::EventPlayer m_eventPlayer;
    std::unordered_map<std::string, bool> m_eventInside;
    std::string m_eventStatus;
    bool m_progressLoaded = false;
    void showEventNode();
    bool saveEventProgress();
    void updateEventTriggers();
};
