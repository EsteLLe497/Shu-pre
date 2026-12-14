#pragma once
#include "ai/events/PerformanceLayers.h"
#include "heroine/HeroineExpression.h"
#include "heroine/HeroineGesture.h"
#include "heroine/HeroineLookAt.h"

namespace Dialogue
{
    inline HeroineGesture::Pose headPose(const LayerPose& layer, const HeroineLookAt& look, const HeroineGesture& gesture)
    {
        constexpr float radians = 0.01745329252f;
        return gesture.compose(look.headYaw() * layer.gaze, look.headPitch() * layer.gaze,
            look.settings.headYawDegrees * radians, look.settings.headPitchDegrees * radians, layer.gesture);
    }

    inline void mixFace(HeroineExpression::Weights& result, const LayerPose& layer,
        const HeroineExpression::Weights& expression, const std::array<std::string, 5>& vowels,
        const std::array<float, 5>& mouth)
    {
        result.clear();
        const auto add = [&](const std::string& name, float weight) {
            if (name.empty() || weight <= 0) return;
            for (auto& item : result)
            {
                if (item.first != name) continue;
                item.second = std::min(1.0f, item.second + weight);
                return;
            }
            result.emplace_back(name, std::min(1.0f, weight));
        };
        for (size_t i = 0; i < vowels.size(); ++i)
            add(vowels[i].empty() ? vowels[0] : vowels[i], mouth[i] * layer.mouth);
        for (const auto& channel : expression) add(channel.first, channel.second * layer.face);
    }
}
