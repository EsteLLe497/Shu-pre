// =========================================================
// ファイルの情報[TitleSettings.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "title/TitleSettings.h"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>

namespace
{
    constexpr char settingsPath[] = "asset/title-scene.cfg";

    bool validVector(const Vector3& value, float limit)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z)
            && fabsf(value.x) <= limit && fabsf(value.y) <= limit && fabsf(value.z) <= limit;
    }

    bool inRange(float value, float maximum) { return value >= 0 && value <= maximum; }

    bool validTransform(const TitleTransform& value)
    {
        return validVector(value.position, 10000) && validVector(value.rotation, 36000)
            && validVector(value.scale, 1000) && value.scale.x >= 0.001f
            && value.scale.y >= 0.001f && value.scale.z >= 0.001f;
    }

    void readVector(std::istream& input, Vector3& value) { input >> value.x >> value.y >> value.z; }
    void writeVector(std::ostream& output, const Vector3& value)
    {
        output << value.x << ' ' << value.y << ' ' << value.z << '\n';
    }
}

// =========================================================
// 不正な設定で行列や視線を壊さないための範囲確認
// =========================================================
bool TitleSettings::valid() const
{
    return validTransform(train) && validTransform(heroine)
        && validVector(cameraPosition, 10000) && validVector(cameraRotation, 36000)
        && fabsf(cameraRotation.x) <= 89 && fabsf(cameraRotation.z) <= 89
        && std::isfinite(fieldOfView) && fieldOfView >= 15 && fieldOfView <= 100
        && std::isfinite(gazeSpread) && gazeSpread >= 0 && gazeSpread <= 2
        && std::isfinite(eyeResponse) && eyeResponse >= 2 && eyeResponse <= 30
        && std::isfinite(headYawDegrees) && headYawDegrees >= 0 && headYawDegrees <= 35
        && std::isfinite(headPitchDegrees) && headPitchDegrees >= 0 && headPitchDegrees <= 20
        && std::isfinite(headResponse) && headResponse >= 1 && headResponse <= 12
        && std::isfinite(neckWeight) && neckWeight >= 0 && neckWeight <= 0.5f
        && std::isfinite(landscapeSpeed) && fabsf(landscapeSpeed) <= 40
        && std::isfinite(eveningHour) && eveningHour >= 16 && eveningHour <= 19.5f
        && std::isfinite(landscapeHorizonPitch) && landscapeHorizonPitch >= -5 && landscapeHorizonPitch <= 25
        && mountains.valid() && shadows.valid() && atmosphere.valid() && trainMotion.valid() && hairWind.valid()
        && lighting.valid() && validVector(audio.mouthOffset, 1)
        && inRange(audio.voiceVolume, 1) && inRange(audio.trainVolume, 1)
        && inRange(audio.panStrength, 1) && inRange(audio.distanceFalloff, 1)
        && inRange(audio.lipSyncStrength, 2) && inRange(audio.bgmVolume, 1) && route.valid()
        && fabsf(seat.height) <= 20 && fabsf(seat.front) <= 30 && fabsf(seat.side) <= 200
        && seat.thigh >= 3 && seat.thigh <= 16 && seat.shin >= 2 && seat.shin <= 12
        && inRange(seat.gravity,12) && inRange(seat.damping,1) && inRange(seat.softness,1);
}

// =========================================================
// 全項目の検証後に置き換え、読み込み失敗時は現在値を維持
// =========================================================
bool TitleSettings::load()
{
    std::ifstream input(settingsPath);
    input.imbue(std::locale::classic());
    TitleSettings candidate;
    std::string signature;
    int version = 0, look = 0;
    if (!(input >> signature >> version) || signature != "titleScene" || version < 1 || version > 16) return false;
    for (auto* transform : { &candidate.train, &candidate.heroine })
    {
        readVector(input, transform->position);
        readVector(input, transform->rotation);
        readVector(input, transform->scale);
    }
    readVector(input, candidate.cameraPosition);
    readVector(input, candidate.cameraRotation);
    if (!(input >> candidate.fieldOfView >> look >> candidate.gazeSpread >> candidate.eyeResponse)
        || (look != 0 && look != 1)) return false;
    // 旧版の保存済み構図も維持し、首追従だけ初期値で追加する。
    if (version >= 2)
    {
        int head = 0;
        if (!(input >> head >> candidate.headYawDegrees >> candidate.headPitchDegrees
            >> candidate.headResponse >> candidate.neckWeight) || (head != 0 && head != 1)) return false;
        candidate.headFollow = head != 0;
    }
    if (version >= 3)
    {
        int paused = 0;
        if (!(input >> candidate.landscapeSpeed >> candidate.eveningHour >> paused)
            || (paused != 0 && paused != 1)) return false;
        candidate.landscapePaused = paused != 0;
    }
    if (version >= 4 && !(input >> candidate.landscapeHorizonPitch)) return false;
    if (version >= 5)
    {
        auto& mountain = candidate.mountains;
        if (!(input >> mountain.distance >> mountain.height >> mountain.layers >> mountain.spacing
            >> mountain.verticalOffset >> mountain.rotation)) return false;
    }
    if (version >= 6)
    {
        auto& shadow = candidate.shadows;
        int enabled = 0;
        if (!(input >> enabled >> shadow.resolution >> shadow.strength >> shadow.softness >> shadow.bias)
            || (enabled != 0 && enabled != 1)) return false;
        shadow.enabled = enabled != 0;
    }
    if (version >= 7)
    {
        auto& air = candidate.atmosphere;
        int shafts = 0, dust = 0, quality = 0, paused = 0;
        if (!(input >> shafts >> dust >> quality >> paused >> air.shaftStrength >> air.airDensity
            >> air.forwardScattering >> air.maxDistance >> air.dustCount >> air.dustSize
            >> air.dustBrightness >> air.dustSpeed >> air.dustSoftness >> air.nearBlur)) return false;
        for (int flag : { shafts, dust, quality, paused }) if (flag != 0 && flag != 1) return false;
        air.shaftsEnabled = shafts != 0;
        air.dustEnabled = dust != 0;
        air.highQuality = quality != 0;
        air.paused = paused != 0;
    }
    if (version >= 8)
    {
        auto& motion = candidate.trainMotion;
        int enabled = 0, paused = 0;
        if (!(input >> enabled >> paused >> motion.strength >> motion.bodyRoll >> motion.bodyHeave
            >> motion.eyeSway >> motion.eyeJitter >> motion.frequency >> motion.railImpact)
            || (enabled != 0 && enabled != 1) || (paused != 0 && paused != 1)) return false;
        motion.enabled = enabled != 0;
        motion.paused = paused != 0;
    }
    if (version >= 9)
    {
        auto& wind = candidate.hairWind;
        int enabled = 0, paused = 0;
        if (!(input >> enabled >> paused >> wind.strength >> wind.direction >> wind.frequency
            >> wind.gust >> wind.tipMotion >> wind.tipDelay)
            || (enabled != 0 && enabled != 1) || (paused != 0 && paused != 1)) return false;
        wind.enabled = enabled != 0;
        wind.paused = paused != 0;
    }
    if (version >= 10 && !(input >> candidate.lighting.faceFill >> candidate.lighting.faceWarmth
        >> candidate.lighting.faceRadius)) return false;
    if (version >= 11 && !(input >> candidate.lighting.sunsetBloom >> candidate.lighting.sunsetSpread)) return false;
    if (version >= 12 && !(input >> candidate.atmosphere.shaftSharpness)) return false;
    if (version >= 13)
    {
        auto& audio = candidate.audio;
        if (!(input >> audio.voiceVolume >> audio.trainVolume >> audio.panStrength
            >> audio.distanceFalloff >> audio.lipSyncStrength)) return false;
        readVector(input, audio.mouthOffset);
        if (!input) return false;
    }
    if (version >= 14 && !(input >> candidate.audio.bgmVolume)) return false;
    if (version >= 15 && !(input >> candidate.route.fields >> candidate.route.coast
        >> candidate.route.tunnel >> candidate.route.exit)) return false;
    auto& seat = candidate.seat;
    if (version >= 16 && !(input >> seat.enabled >> seat.height >> seat.front >> seat.side
        >> seat.thigh >> seat.shin >> seat.gravity >> seat.damping >> seat.softness)) return false;
    if (!candidate.valid() || !(input >> std::ws).eof()) return false;
    candidate.cursorLook = look != 0;
    *this = candidate;
    return true;
}

// =========================================================
// 調整した構図を次回起動時にも使う
// =========================================================
bool TitleSettings::save() const
{
    if (!valid()) return false;
    const std::string temporaryPath = std::string(settingsPath) + ".tmp";
    std::ofstream output(temporaryPath);
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<float>::max_digits10) << "titleScene 16\n";
    for (const auto* transform : { &train, &heroine })
    {
        writeVector(output, transform->position);
        writeVector(output, transform->rotation);
        writeVector(output, transform->scale);
    }
    writeVector(output, cameraPosition);
    writeVector(output, cameraRotation);
    output << fieldOfView << '\n' << cursorLook << ' ' << gazeSpread << ' ' << eyeResponse << '\n';
    output << headFollow << ' ' << headYawDegrees << ' ' << headPitchDegrees << ' '
        << headResponse << ' ' << neckWeight << '\n';
    output << landscapeSpeed << ' ' << eveningHour << ' ' << landscapePaused << '\n';
    output << landscapeHorizonPitch << '\n';
    output << mountains.distance << ' ' << mountains.height << ' ' << mountains.layers << ' '
        << mountains.spacing << ' ' << mountains.verticalOffset << ' ' << mountains.rotation << '\n';
    output << shadows.enabled << ' ' << shadows.resolution << ' ' << shadows.strength << ' '
        << shadows.softness << ' ' << shadows.bias << '\n';
    const auto& air = atmosphere;
    output << air.shaftsEnabled << ' ' << air.dustEnabled << ' ' << air.highQuality << ' ' << air.paused << ' '
        << air.shaftStrength << ' ' << air.airDensity << ' ' << air.forwardScattering << ' ' << air.maxDistance << ' '
        << air.dustCount << ' ' << air.dustSize << ' ' << air.dustBrightness << ' ' << air.dustSpeed << ' '
        << air.dustSoftness << ' ' << air.nearBlur << '\n';
    output << trainMotion.enabled << ' ' << trainMotion.paused << ' ' << trainMotion.strength << ' '
        << trainMotion.bodyRoll << ' ' << trainMotion.bodyHeave << ' ' << trainMotion.eyeSway << ' '
        << trainMotion.eyeJitter << ' ' << trainMotion.frequency << ' ' << trainMotion.railImpact << '\n';
    output << hairWind.enabled << ' ' << hairWind.paused << ' ' << hairWind.strength << ' '
        << hairWind.direction << ' ' << hairWind.frequency << ' ' << hairWind.gust << ' '
        << hairWind.tipMotion << ' ' << hairWind.tipDelay << '\n';
    output << lighting.faceFill << ' ' << lighting.faceWarmth << ' ' << lighting.faceRadius << '\n';
    output << lighting.sunsetBloom << ' ' << lighting.sunsetSpread << '\n';
    output << atmosphere.shaftSharpness << '\n';
    output << audio.voiceVolume << ' ' << audio.trainVolume << ' ' << audio.panStrength << ' '
        << audio.distanceFalloff << ' ' << audio.lipSyncStrength << '\n';
    writeVector(output, audio.mouthOffset);
    output << audio.bgmVolume << '\n';
    output << route.fields << ' ' << route.coast << ' ' << route.tunnel << ' ' << route.exit << '\n';
    output << seat.enabled << ' ' << seat.height << ' ' << seat.front << ' ' << seat.side << ' '
        << seat.thigh << ' ' << seat.shin << ' ' << seat.gravity << ' ' << seat.damping << ' ' << seat.softness << '\n';
    output.close();
    // 書き込み完了後に置き換え、途中失敗で保存済みの構図を壊さない。
    const bool saved = !output.fail() && MoveFileExA(temporaryPath.c_str(), settingsPath,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!saved) DeleteFileA(temporaryPath.c_str());
    return saved;
}
