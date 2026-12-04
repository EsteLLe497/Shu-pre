// =========================================================
// ファイルの情報[LabLightSettings.h]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#pragma once

#include <DirectXMath.h>

struct LabLightSettings
{
    float yaw = -146.0f, pitch = 43.0f;
    float sun[3] = {1.0f, 0.90f, 0.73f};
    float ambient[3] = {0.52f, 0.70f, 1.0f};
    float fog[3] = {0.47f, 0.60f, 0.74f};
    float sunPower = 3.9f, ambientPower = 0.54f;
    float shadowStrength = 0.86f, shadowSoftness = 1.5f;
    float fogStart = 24.0f, fogDensity = 0.0085f;
    float exposure = -0.69f, saturation = 0.90f, contrast = 1.06f;
    bool ambientOcclusion = true, bloom = true, grading = true;
    float aoStrength = 0.85f, aoRadius = 0.95f, aoDistance = 70.0f;
    float bloomStrength = 0.20f, bloomThreshold = 0.85f;
    float splitTone = 0.65f, vignette = 0.32f, olive = 0.45f;
    bool aerialHaze = true;
    float hazeFalloff = 0.03f, hazeSun = 1.0f, hazeBrightness = 1.0f;
    bool sunEnabled = true, ambientEnabled = true, shadows = true;
    bool atmosphere = true, fogEnabled = true, hdr = true;
    float groveStrength = 0.65f, leafTransmission = 1.0f;
    bool groveRays = true;
    float colorBalance[3] = { 1, 1, 1 }; // 最終画面のRGB倍率。標準は色を変えない。
};

inline LabLightSettings makeRuralSummerLighting()
{
    LabLightSettings settings;
    // 本編の晴天は、駅側にも斜めから直射光が当たるようにする。
    settings.yaw = -62.0f;
    settings.pitch = 49.0f;
    settings.sun[1] = 0.94f;
    settings.sun[2] = 0.84f;
    // Keep clear summer colors while reducing direct-light highlights and sky glare. 担当:ozawa souma  日付:2026/12/01
    settings.sunPower = 4.8f;
    settings.ambientPower = 0.50f;
    settings.shadowStrength = 0.92f;
    settings.shadowSoftness = 1.0f;
    settings.fog[0] = 0.40f;
    settings.fog[1] = 0.56f;
    settings.fog[2] = 0.70f;
    settings.fogStart = 52.0f;
    settings.fogDensity = 0.0028f;
    settings.hazeFalloff = 0.037f;
    settings.hazeSun = 0.46f;
    settings.hazeBrightness = 0.91f;
    settings.exposure = -0.45f;
    settings.saturation = 0.94f;
    settings.contrast = 1.16f;
    settings.bloomStrength = 0.095f;
    settings.bloomThreshold = 1.18f;
    settings.splitTone = 0.44f;
    settings.vignette = 0.14f;
    settings.olive = 0.08f;
    // Keep the live shafts subtle so the canopy retains its contrast against blue sky. 担当:ozawa souma  日付:2026/12/01
    settings.groveStrength = 0.24f;
    return settings;
}

// LabLighting.hlsli と同じ配置で、Lab と本編へ同じ初期値を送る。
struct LabLightingFrame
{
    DirectX::XMFLOAT4 sunDirection, sunColor, ambientColor, fogColor, fog;
    DirectX::XMFLOAT3 shadow;
    float characterMaterialMode;
    DirectX::XMFLOAT4 post;
    DirectX::XMFLOAT4X4 sunViewProjection, inverseViewProjection;
    DirectX::XMFLOAT4 characterDetail, groveLight;
    DirectX::XMFLOAT4X4 viewProjection;
    DirectX::XMFLOAT4 ao, bloom, grade, haze;
    DirectX::XMFLOAT3 colorBalance;
    float nightSkyEnabled;
};
static_assert(sizeof(LabLightingFrame) == 416);

inline LabLightingFrame makeLabLightingFrame(const LabLightSettings& settings)
{
    LabLightingFrame frame{};
    frame.sunColor = {settings.sun[0], settings.sun[1], settings.sun[2], settings.sunEnabled ? settings.sunPower : 0.0f};
    frame.ambientColor = {settings.ambient[0], settings.ambient[1], settings.ambient[2],
        settings.ambientEnabled ? settings.ambientPower : 0.0f};
    frame.fogColor = {settings.fog[0], settings.fog[1], settings.fog[2], 0};
    frame.fog = {settings.fogStart, settings.fogEnabled ? settings.fogDensity : 0.0f, 1,
        settings.atmosphere ? 1.0f : 0.0f};
    frame.groveLight.y = settings.leafTransmission;
    frame.post = {settings.exposure, settings.saturation, settings.contrast, settings.hdr ? 1.0f : 0.0f};
    frame.ao = {settings.aoStrength, settings.aoRadius, settings.aoDistance, settings.ambientOcclusion ? 1.0f : 0.0f};
    frame.bloom = {settings.bloomStrength, settings.bloomThreshold, settings.bloomThreshold * 0.5f,
        settings.bloom && settings.hdr ? 1.0f : 0.0f};
    frame.grade = {settings.splitTone, settings.vignette, settings.olive, settings.grading ? 1.0f : 0.0f};
    frame.haze = {settings.hazeFalloff, settings.hazeSun, settings.hazeBrightness, settings.aerialHaze ? 1.0f : 0.0f};
    frame.colorBalance = { settings.colorBalance[0], settings.colorBalance[1], settings.colorBalance[2] };
    return frame;
}
