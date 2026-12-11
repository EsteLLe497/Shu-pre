// =========================================================
// ファイルの情報[TitleShadowSettings.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include <cmath>

struct TitleShadowSettings
{
    bool enabled = true;
    int resolution = 1024;
    float strength = 0.94f;
    float softness = 1.4f;
    float bias = 0.00018f; // 深度比較の誤差を吸収し、表面の縞を抑える。

    bool valid() const
    {
        return (resolution == 1024 || resolution == 2048 || resolution == 3072)
            && std::isfinite(strength) && strength >= 0 && strength <= 1
            && std::isfinite(softness) && softness >= 0.5f && softness <= 3
            && std::isfinite(bias) && bias >= 0.00001f && bias <= 0.002f;
    }
};
