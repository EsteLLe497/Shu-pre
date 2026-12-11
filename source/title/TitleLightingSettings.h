// =========================================================
// ファイルの情報[TitleLightingSettings.h]
// 制作者:Masatora Tanaka        日付：2026/12/10
// =========================================================
#pragma once
#include <cmath>

// 夕景の露出を変えず、顔へ届く柔らかな反射光だけを調整する。
struct TitleLightingSettings
{
    float faceFill = 0.45f;
    float faceWarmth = 0.25f;
    float faceRadius = 0.30f;

    bool valid() const
    {
        return std::isfinite(faceFill) && faceFill >= 0 && faceFill <= 1
            && std::isfinite(faceWarmth) && faceWarmth >= 0 && faceWarmth <= 1
            && std::isfinite(faceRadius) && faceRadius >= 0.15f && faceRadius <= 0.50f;
    }
};
