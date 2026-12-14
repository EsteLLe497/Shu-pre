#pragma once
#include "ai/events/PerformanceLayers.h"
#include "heroine/HeroineExpression.h"
#include "heroine/HeroineGesture.h"
#include "heroine/HeroineLookAt.h"
#include <map>
#include <string>
#include <vector>

namespace Dialogue
{
    struct Choice
    {
        std::string text, next;
        std::map<std::string, bool> flags;
    };
    enum class Track { emotion, gaze, gesture };
    struct Key
    {
        int ms;
        Track track;
        int value;
    };
    struct Performance
    {
        HeroineEmotion emotion;
        Gaze gaze;
        HeroineGestureKind gesture;
        int gestureMs;
    };
    struct Node
    {
        std::string id, text, next;
        HeroineEmotion emotion = HeroineEmotion::neutral;
        HeroineGestureKind gesture = HeroineGestureKind::none;
        std::vector<Choice> choices;
        std::string voice;
        std::vector<Key> keys;
        PerformanceLayers layers;
    };
    Performance sample(const Node& node, int ms);
    bool setKey(Node& node, Key key);
    std::string encodeKeys(const Node& node);
    bool decodeKeys(const std::string& data, Node& node);

    struct Event
    {
        std::string id, title, entry, trigger = "talk", repeat = "once";
        bool enabled = true;
        int priority = 50;
        float radius = 3;
        double cooldown = 60, revisitCooldown = 15, recentSeconds = 300;
        float x = 0, y = 0, z = 0;
        std::map<std::string, bool> requiresFlags, finishFlags;
        std::vector<std::string> requiresCompleted;
        Node revisit, revisitLater;
        std::vector<Node> nodes;
        const Node* find(const std::string& id) const;
    };
    struct Record
    {
        unsigned int started = 0, completed = 0;
        double lastPlayed = 0, lastCompleted = 0;
    };
    struct Progress
    {
        std::map<std::string, Record> events;
        std::map<std::string, bool> flags;
    };
    bool validId(const std::string& id);
    bool validate(const Event& event, std::string& error);
    bool loadEvent(const std::string& path, Event& output, std::string& error);
    bool saveEvent(const std::string& folder, const Event& event, std::string& error);
    std::vector<Event> loadEvents(const std::string& folder, std::string& errors);
    bool loadProgress(const std::string& path, Progress& output, std::string& error);
    bool saveProgress(const std::string& path, const Progress& progress, std::string& error);
    double now();

    // Value-only player. Preview uses a private progress snapshot and never commits it.
    class EventPlayer
    {
    public:
        std::string blocked(const Event& event, const Progress& progress, double time) const;
        bool start(const Event& event, Progress& progress, double time, bool preview = false);
        bool advance(Progress& progress, double time, int choice = -1);
        void cancel();
        bool active() const { return m_active; }
        bool preview() const { return m_preview; }
        bool revisiting() const { return m_revisit; }
        const Node* node() const;
        const Event& event() const { return m_event; }
        const std::vector<std::pair<std::string, std::string>>& turns() const { return m_turns; }
        void resetRecord(Progress& progress, const std::string& id);
    private:
        Event m_event;
        std::string m_node, m_question;
        bool m_active = false, m_preview = false, m_revisit = false, m_later = false;
        std::map<std::string, bool> m_pendingFlags;
        std::vector<std::pair<std::string, std::string>> m_turns;
    };
}
