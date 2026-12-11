// =========================================================
// ファイルの情報[TitleAtmosphereSettings.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include <cmath>

// 光芒は低解像度、ホコリは上限付きのGPU粒子で負荷を制御する。
struct TitleAtmosphereSettings
{
    bool shaftsEnabled = true;
    bool dustEnabled = true;
    bool highQuality = false;
    bool paused = false;
    float shaftStrength = 0.28f;
    float shaftSharpness = 0.5f;
    float airDensity = 0.07f;
    float forwardScattering = 0.45f;
    float maxDistance = 12.0f;
    int dustCount = 900;
    float dustSize = 0.007f;
    float dustBrightness = 2.0f;
    float dustSpeed = 1.0f;
    float dustSoftness = 0.08f;
    float nearBlur = 0.6f;

    bool valid() const
    {
        return std::isfinite(shaftStrength) && shaftStrength >= 0 && shaftStrength <= 4
            && std::isfinite(shaftSharpness) && shaftSharpness >= 0 && shaftSharpness <= 1
            && std::isfinite(airDensity) && airDensity >= 0.01f && airDensity <= 0.3f
            && std::isfinite(forwardScattering) && forwardScattering >= 0 && forwardScattering <= 0.8f
            && std::isfinite(maxDistance) && maxDistance >= 2 && maxDistance <= 20
            && dustCount >= 0 && dustCount <= 1600
            && std::isfinite(dustSize) && dustSize >= 0.002f && dustSize <= 0.03f
            && std::isfinite(dustBrightness) && dustBrightness >= 0 && dustBrightness <= 5
            && std::isfinite(dustSpeed) && dustSpeed >= 0 && dustSpeed <= 3
            && std::isfinite(dustSoftness) && dustSoftness >= 0.02f && dustSoftness <= 0.3f
            && std::isfinite(nearBlur) && nearBlur >= 0 && nearBlur <= 1;
    }
};
