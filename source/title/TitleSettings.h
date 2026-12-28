// =========================================================
// ファイルの情報[TitleSettings.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "framework/Vector3.h"
#include "title/TitleMountainSettings.h"
#include "title/TitleShadowSettings.h"
#include "title/TitleAtmosphereSettings.h"
#include "title/TitleTrainMotionSettings.h"
#include "heroine/HeroineHairWind.h"
#include "title/TitleLightingSettings.h"
#include "title/TitleRoute.h"

// 回転はインスペクターで扱いやすい度数法で保存する。
struct TitleTransform
{
    Vector3 position{ 0, 0, 0 };
    Vector3 rotation{ 0, 0, 0 };
    Vector3 scale{ 1, 1, 1 };
};

struct TitleAudioSettings
{
    Vector3 mouthOffset{ 0, 0, 0 };
    float voiceVolume = 0.88f;
    float trainVolume = 0.31f;
    float panStrength = 1.0f;
    float distanceFalloff = 0.095f;
    float lipSyncStrength = 1.0f;
    float bgmVolume = 0.24f;
};

struct TitleSeatSettings
{
    bool enabled = true;
    // 車両に対するずれを cm で調整する。
    float height = .5f, front = 0, side = 0;
    float thigh = 8.3f, shin = 5.5f;
    float gravity = 4, damping = .15f, softness = .2f;
};

struct TitleSettings
{
    // 静的モデルは最長辺が1に正規化されるため、車両の全長を指定する。
    TitleTransform train{ { 0, 1.637f, 0 }, { 0, 0, 0 }, { 17.25f, 17.25f, 17.25f } };
    TitleTransform heroine{ { 1.35f, 0, 0 }, { 0, -90, 0 }, { 1, 1, 1 } };
    Vector3 cameraPosition{ -0.9f, 1.05f, 0 };
    Vector3 cameraRotation{ 4, 90, 0 };
    float fieldOfView = 50.0f;
    bool cursorLook = true;
    float gazeSpread = 0.55f;
    float eyeResponse = 18.0f;
    bool headFollow = true;
    float headYawDegrees = 20.0f;
    float headPitchDegrees = 8.0f;
    float headResponse = 4.0f;
    float neckWeight = 0.35f; // 首と頭への回転配分。残りを頭に適用する。
    float landscapeSpeed = 12.0f; // m/s。負数で車窓の流れる向きを反転。
    float eveningHour = 17.25f;
    bool landscapePaused = false;
    float landscapeHorizonPitch = 12.0f; // 車窓だけの地平線調整。車内カメラは維持。
    TitleMountainSettings mountains;
    TitleShadowSettings shadows;
    TitleAtmosphereSettings atmosphere;
    TitleTrainMotionSettings trainMotion;
    HeroineHairWindSettings hairWind;
    TitleLightingSettings lighting;
    TitleAudioSettings audio;
    TitleRouteSettings route;
    TitleSeatSettings seat;

    bool valid() const;
    bool load();
    bool save() const;
};
