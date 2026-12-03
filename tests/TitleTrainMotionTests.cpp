// =========================================================
// ファイルの情報[TitleTrainMotionTests.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "title/TitleTrainMotion.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

namespace
{
    void close(const Vector3& a, const Vector3& b, float tolerance = 0.0001f)
    {
        assert(std::abs(a.x-b.x) < tolerance && std::abs(a.y-b.y) < tolerance && std::abs(a.z-b.z) < tolerance);
    }

    void close(const TitleTrainMotionPose& a, const TitleTrainMotionPose& b)
    {
        close(a.bodyPosition, b.bodyPosition);
        close(a.bodyRotation, b.bodyRotation);
        close(a.eyePosition, b.eyePosition);
        close(a.eyeRotation, b.eyeRotation);
    }

    void bounded(const Vector3& value, float limit)
    {
        assert(std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z));
        assert(std::abs(value.x) <= limit && std::abs(value.y) <= limit && std::abs(value.z) <= limit);
    }
}

int main()
{
    TitleTrainMotionSettings settings;
    TitleTrainMotion at30, at60, reverse;
    for (int i=0; i<30*20; ++i) at30.update(1.0f/30, 19, settings);
    for (int i=0; i<60*20; ++i) at60.update(1.0f/60, 19, settings);
    close(at30.pose(), at60.pose());

    // 固定乱数なので、同じ入力の再生結果が毎回一致する。
    TitleTrainMotion repeat;
    for (int i=0; i<60*20; ++i) repeat.update(1.0f/60, 19, settings);
    close(repeat.pose(), at60.pose());
    const auto frozen = at60.pose();
    settings.paused = true;
    for (int i=0; i<60; ++i) at60.update(1.0f/60, 19, settings);
    close(frozen, at60.pose());
    settings.enabled = false; // Freeze中も無効化は優先し、基準位置へ戻す。
    for (int i=0; i<60*5; ++i) at60.update(1.0f/60, 19, settings);
    close(at60.pose(), TitleTrainMotionPose{});
    settings = {};
    for (int i=0; i<60*5; ++i) at30.update(1.0f/60, 0, settings);
    close(at30.pose(), TitleTrainMotionPose{});

    // 逆走・継ぎ目通過・24時間再生でも座標を積み増さず、有限の範囲に収める。
    for (int i=0; i<864000; ++i)
    {
        reverse.update(0.1f, -40, settings);
        const auto& pose = reverse.pose();
        bounded(pose.bodyPosition, 0.05f);
        bounded(pose.bodyRotation, 0.5f);
        bounded(pose.eyePosition, 0.03f);
        bounded(pose.eyeRotation, 0.5f);
    }
    const auto previous = reverse.pose();
    reverse.update(std::numeric_limits<float>::quiet_NaN(), 19, settings);
    reverse.update(0.1f, std::numeric_limits<float>::infinity(), settings);
    settings.frequency = 0;
    reverse.update(0.1f, 19, settings);
    close(previous, reverse.pose());
    assert(!settings.valid());
    // 揺れの速さを変更しても、継ぎ目の衝撃は実際の走行距離に一致させる。
    TitleTrainMotion jointsSlow, jointsFast;
    settings = {};
    settings.bodyRoll = settings.bodyHeave = settings.eyeSway = settings.eyeJitter = 0;
    for (int i=0; i<600; ++i)
    {
        settings.frequency = 0.5f;
        jointsSlow.update(1.0f/60, 19, settings);
        settings.frequency = 2;
        jointsFast.update(1.0f/60, 19, settings);
        close(jointsSlow.pose(), jointsFast.pose());
    }
    puts("PASS: frame-rate independence, deterministic replay, freeze, disable, stop, reverse, 24h bounds, invalid input");
}
