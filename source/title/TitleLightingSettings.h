// =========================================================
// ファイルの情報[TitleLightingSettings.h]
// 制作者:Masatora Tanaka        日付：2026/12/10
// =========================================================
#pragma once
#include <cmath>

// 顔に届く反射光と、太陽の周囲にだけ出す光のにじみを調整する。
struct TitleLightingSettings
{
    float faceFill = 0.45f;
    float faceWarmth = 0.25f;
    float faceRadius = 0.30f;
    float sunsetBloom = 1.0f;
    float sunsetSpread = 1.0f;

    bool valid() const
    {
        return std::isfinite(faceFill) && faceFill >= 0 && faceFill <= 1
            && std::isfinite(faceWarmth) && faceWarmth >= 0 && faceWarmth <= 1
            && std::isfinite(faceRadius) && faceRadius >= 0.15f && faceRadius <= 0.50f
            && std::isfinite(sunsetBloom) && sunsetBloom >= 0 && sunsetBloom <= 3
            && std::isfinite(sunsetSpread) && sunsetSpread >= 0.25f && sunsetSpread <= 3;
    }
};
