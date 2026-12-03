// =========================================================
// ファイルの情報[TitleTrainMotionSettings.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include <cmath>

// 車体と乗客の揺れを分け、構図の値へ加算せず描画時だけ適用する。
struct TitleTrainMotionSettings
{
    bool enabled = true;
    bool paused = false;
    float strength = 1.0f;
    float bodyRoll = 0.28f;       // 度。車窓から見える車体の横揺れ。
    float bodyHeave = 0.012f;     // m。車体の上下動。
    float eyeSway = 0.20f;        // 度。乗客の頭が遅れて動く揺れ。
    float eyeJitter = 0.055f;     // 度。補間したノイズによる細かな振動。
    float frequency = 1.0f;
    float railImpact = 0.65f;     // 25mごとの継ぎ目で発生する短い振動。

    bool valid() const
    {
        return std::isfinite(strength) && strength >= 0 && strength <= 3
            && std::isfinite(bodyRoll) && bodyRoll >= 0 && bodyRoll <= 1.5f
            && std::isfinite(bodyHeave) && bodyHeave >= 0 && bodyHeave <= 0.06f
            && std::isfinite(eyeSway) && eyeSway >= 0 && eyeSway <= 1.5f
            && std::isfinite(eyeJitter) && eyeJitter >= 0 && eyeJitter <= 0.3f
            && std::isfinite(frequency) && frequency >= 0.25f && frequency <= 2
            && std::isfinite(railImpact) && railImpact >= 0 && railImpact <= 2;
    }
};
