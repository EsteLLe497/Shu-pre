#include "framework/main.h"
#include "heroine/HeroineHairWind.h"
#include "graphics/animation/animationModel.h"
#include <cmath>
#include <cstdio>

namespace
{
    bool inRange(float value, float low, float high)
    {
        return std::isfinite(value) && value >= low && value <= high;
    }
}

bool HeroineHairWindSettings::valid() const
{
    return inRange(strength, 0, 24) && inRange(direction, -180, 180)
        && inRange(frequency, 0.10f, 3.0f) && inRange(gust, 0, 1)
        && inRange(tipMotion, 0, 1) && inRange(tipDelay, 0, 0.55f);
}

void HeroineHairWind::bind(const AnimationModel& model)
{
    strands = {};
    available = 0;
    cycles = 0;
    strength = 0;
    for (unsigned int i = 0; i < strands.size(); ++i)
    {
        auto& strand = strands[i];
        // 07・10・11・12の長い房だけ、3節目以降にも頂点のウェイトがある。
        const unsigned int joints = i == 6 || i >= 9 ? 4 : 2;
        for (unsigned int j = 0; j < joints; ++j)
        {
            char name[32];
            std::snprintf(name, sizeof(name), "J_Sec_Hair%u_%02u", j + 1, i + 1);
            aiMatrix4x4 pose;
            if (!model.boneModelTransform(name, pose)) break;
            strand.bones[strand.count++] = name;
            ++available;
        }
    }
}

void HeroineHairWind::update(float seconds)
{
    if (available == 0 || !settings.valid() || !std::isfinite(seconds) || seconds <= 0) return;
    const float dt = std::min(seconds, 0.1f);
    const float target = settings.enabled ? settings.strength : 0;
    strength += (target - strength) * -std::expm1(-9.0f * dt);
    if (strength < 0.001f && target == 0) strength = 0;
    if (settings.enabled && !settings.paused) cycles += dt * settings.frequency;
}

void HeroineHairWind::apply(AnimationModel& model) const
{
    if (strength <= 0 || !settings.valid()) return;
    const double phase = cycles * XM_2PI;
    const float direction = XMConvertToRadians(directionReference + settings.direction);
    const float amplitude = XMConvertToRadians(strength);
    for (size_t i = 0; i < strands.size(); ++i)
    {
        const auto& strand = strands[i];
        const double strandPhase = phase + static_cast<double>(i) * 0.51;
        for (unsigned int j = 0; j < strand.count; ++j)
        {
            const float tip = static_cast<float>(j) / std::max(1u, strand.count - 1);
            const double wave = strandPhase - XM_2PI * settings.tipDelay * tip;
            const float gust = static_cast<float>(0.70 * std::sin(wave) + 0.30 * std::sin(wave * 0.61 + 1.7));
            const float rootBend = strand.count < 3 ? 0.15f : 0.46f;
            const float tipBend = strand.count < 3 ? 0.23f : 0.39f;
            const float bend = amplitude * (rootBend + tipBend * settings.tipMotion * tip)
                * (0.68f + 0.31f * settings.gust * gust);
            const float heading = direction + static_cast<float>(std::sin(wave * 0.73)) * settings.gust * 0.34f;
            const aiVector3D axis(-std::sin(heading), 0, std::cos(heading));
            aiMatrix4x4 rotation;
            aiMatrix4x4::Rotation(bend, axis, rotation);
            model.rotateBoneModelSpace(strand.bones[j].c_str(), rotation);
        }
    }
}
