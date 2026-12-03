// =========================================================
// ファイルの情報[TitleSettings.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "main.h"
#include "TitleSettings.h"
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
        && std::isfinite(neckWeight) && neckWeight >= 0 && neckWeight <= 0.5f;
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
    if (!(input >> signature >> version) || signature != "titleScene" || (version != 1 && version != 2)) return false;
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
    if (version == 2)
    {
        int head = 0;
        if (!(input >> head >> candidate.headYawDegrees >> candidate.headPitchDegrees
            >> candidate.headResponse >> candidate.neckWeight) || (head != 0 && head != 1)) return false;
        candidate.headFollow = head != 0;
    }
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
    output << std::setprecision(std::numeric_limits<float>::max_digits10) << "titleScene 2\n";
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
    output.close();
    // 書き込み完了後に置き換え、途中失敗で保存済みの構図を壊さない。
    const bool saved = !output.fail() && MoveFileExA(temporaryPath.c_str(), settingsPath,
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!saved) DeleteFileA(temporaryPath.c_str());
    return saved;
}
