// =========================================================
// ファイルの情報[TitleTrainMotion.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "title/TitleTrainMotion.h"
#include <algorithm>
#include <cstdint>

namespace
{
    constexpr double twoPi = 6.283185307179586;
    constexpr double railLength = 25.0;

    float hash(std::uint32_t value)
    {
        value ^= value >> 16;
        value *= 0x7feb352du;
        value ^= value >> 15;
        value *= 0x846ca68bu;
        value ^= value >> 16;
        return static_cast<float>(value & 0xffffu) / 32767.5f - 1.0f;
    }

    // 隣の乱数へ滑らかにつなぎ、フレームごとの視線の飛びを防ぐ。
    float smoothNoise(double time, std::uint32_t seed)
    {
        const double cell = std::floor(time);
        const auto index = static_cast<std::uint32_t>(static_cast<std::int64_t>(cell));
        const float fraction = static_cast<float>(time - cell);
        const float blend = fraction * fraction * (3 - 2 * fraction);
        const float a = hash(index + seed), b = hash(index + 1u + seed);
        return a + (b - a) * blend;
    }

    float wave(double time, double frequency, double phase = 0)
    {
        return static_cast<float>(std::sin(twoPi * frequency * time + phase));
    }
}

// =========================================================
// 車速に応じて強弱を補間。停止・有効切替でも基準の構図へ滑らかに戻る
// =========================================================
void TitleTrainMotion::update(float seconds, float speed, const TitleTrainMotionSettings& settings)
{
    if (!settings.valid() || !std::isfinite(seconds) || !std::isfinite(speed) || seconds <= 0) return;
    if (settings.enabled && settings.paused) return;
    const double dt = std::min(seconds, 0.1f);
    const double target = settings.enabled ? std::min(std::abs(speed) / 19.0, 1.6) * settings.strength : 0;
    envelope += (target - envelope) * -std::expm1(-4.0 * dt);
    if (envelope < 0.000001 && target == 0) envelope = 0;
    elapsed += dt * settings.frequency;
    // 距離は有限区間で循環し、長時間再生で精度を失わない。
    railDistance = std::remainder(railDistance + speed * dt, railLength);
    const double phase = railDistance * twoPi / railLength;
    const float impact = static_cast<float>(std::pow(std::max(0.0, std::cos(phase)), 16)
        * std::sin(phase * 6)) * settings.railImpact;
    const float gain = static_cast<float>(envelope);
    const float roll = 0.7f * wave(elapsed, 0.63) + 0.3f * wave(elapsed, 0.91, 1.1);
    const float heave = 0.65f * wave(elapsed, 1.27, 0.8) + 0.35f * wave(elapsed, 1.83);
    current.bodyPosition = { roll * settings.bodyHeave * 0.6f * gain,
        settings.bodyHeave * (heave + impact * 0.4f) * gain, 0 };
    current.bodyRotation = { settings.bodyRoll * wave(elapsed, 0.47, 1.7) * 0.22f * gain,
        0, settings.bodyRoll * roll * gain };
    const float fineX = smoothNoise(elapsed * 10, 17), fineY = smoothNoise(elapsed * 13, 193);
    current.eyePosition = { (settings.eyeSway * wave(elapsed, 0.63, -0.55) * 0.025f
            + settings.eyeJitter * fineX * 0.027f) * gain,
        (settings.eyeSway * wave(elapsed, 1.27, -0.4) * 0.015f
            + settings.eyeJitter * fineY * 0.018f + impact * 0.003f) * gain, 0 };
    current.eyeRotation = {
        (settings.eyeSway * wave(elapsed, 0.83, 0.6) * 0.4f + settings.eyeJitter * (fineY + impact)) * gain,
        settings.eyeJitter * fineX * 0.5f * gain,
        (-settings.eyeSway * wave(elapsed, 0.63, -0.55) + settings.eyeJitter * fineX * 0.3f) * gain };
}
