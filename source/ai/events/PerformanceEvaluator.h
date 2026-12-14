#pragma once
#include "ai/events/ConversationEvent.h"
#include <algorithm>
#include <cmath>

namespace Dialogue
{
    // Evaluate from authored transitions only. Neither a game tick nor a seek
    // depends on the previous frame. Live player tracking remains in LookAt.
    inline Performance evaluatePerformance(const Node& line, int ms, HeroineExpression& face, HeroineGesture& body)
    {
        ms = std::max(0, ms);
        Performance pose{ line.emotion, Gaze::player, line.gesture, -1 };
        std::array<float, HeroineExpression::emotionCount> weights{};
        int faceStart = 0, gestureStart = 0;
        const auto advanceFace = [&](int end) {
            const float blend = 1.0f - std::exp(-8.0f * ((end - faceStart) * 0.001f));
            for (size_t i = 1; i < weights.size(); ++i)
                weights[i] += ((i == static_cast<size_t>(pose.emotion) ? 1.0f : 0.0f) - weights[i]) * blend;
            faceStart = end;
        };
        const bool direct = !body.previewing() && body.enabled;
        if (direct)
        {
            body.reset();
            body.playDialogue(line.gesture);
        }
        for (const auto& key : line.keys)
        {
            if (key.ms > ms) break;
            if (key.track == Track::emotion)
            {
                advanceFace(key.ms);
                pose.emotion = static_cast<HeroineEmotion>(key.value);
            }
            else if (key.track == Track::gaze) pose.gaze = static_cast<Gaze>(key.value);
            else if (key.track == Track::gesture)
            {
                pose.gesture = static_cast<HeroineGestureKind>(key.value);
                pose.gestureMs = key.ms;
                if (direct)
                {
                    body.sampleAt((key.ms - gestureStart) * 0.001f);
                    body.playDialogue(pose.gesture);
                    gestureStart = key.ms;
                }
            }
        }
        if (direct)
        {
            body.sampleAt((ms - gestureStart) * 0.001f);
            body.setTimelineDriven(true);
        }
        advanceFace(ms);
        face.setConversation(HeroineExpression::Phase::speaking, pose.emotion);
        face.sampleTimeline(weights);
        return pose;
    }
}
