// =========================================================
// ファイルの情報[ActionFile.cpp]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#include "framework/main.h"
#include "graphics/animation/ActionFile.h"
#include "graphics/animation/ActionSequence.h"
#include "heroine/HeroineAnimationAssets.h"
#include <cmath>
#include <algorithm>
#include <iterator>
#include <fstream>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#pragma comment(lib, "windowsapp.lib")

namespace
{
    using namespace winrt::Windows::Data::Json;

    constexpr char actionDirectory[] = "asset/actions";
    constexpr int formatVersion = 1;
    constexpr std::streamoff maxFileSize = 512 * 1024;

    struct JsonApartment
    {
        JsonApartment() { winrt::init_apartment(); }
        ~JsonApartment() { winrt::uninit_apartment(); }
    };

    // 連続で読み書きするときも、スレッドが終わるまで WinRT を維持する。
    void ensureJsonApartment()
    {
        static thread_local const JsonApartment apartment;
    }

    bool inRange(float value, float minimum, float maximum)
    {
        return std::isfinite(value) && value >= minimum && value <= maximum;
    }

    bool validExtraMorphs(const ActionSequence& action)
    {
        const auto& morphs = action.extraMorphs;
        if (morphs.size() > MorphTarget::maxExtraTargets)
            return false;

        for (auto it = morphs.begin(); it != morphs.end(); ++it)
        {
            if (!it->curve.valid() || it->name.empty() || it->name.size() > 1024 || it->name == action.targetMorph
                || !inRange(it->weight, 0.0f, 1.0f) || !inRange(it->start, 0.0f, it->peak)
                || !inRange(it->peak, it->start, it->end) || !inRange(it->end, it->peak, action.duration))
                return false;

            if (std::any_of(morphs.begin(), it, [&](const MorphTarget& other) { return other.name == it->name; }))
                return false;
        }

        return true;
    }


    bool isValid(const ActionSequence& action)
    {
        if (action.markers.size() > 128)
            return false;
        for (const auto& marker : action.markers)
            if (!inRange(marker.time, 0, action.duration) || marker.comment.size() > 255 ||
                marker.comment.find('\0') != std::string::npos)
                return false;

        return action.faceCurve.valid() && HeroineAnimationAssets::isMotionName(action.clip) && inRange(action.duration, 0.5f, Sequence::limit)
            && Sequence::valid(action.clips) && Sequence::end(action.clips) <= action.duration+0.0001f
            && inRange(action.motionStart, 0, action.duration)
            && inRange(action.audioStart, 0, action.duration) && action.audioClip.size() <= 160
            && inRange(action.faceStart, 0.0f, action.facePeak)
            && inRange(action.facePeak, action.faceStart, action.faceEnd)
            && inRange(action.faceEnd, action.facePeak, action.duration)
            && inRange(action.faceStrength, 0.0f, 1.0f)
            && (!action.faceEnabled || !action.targetMorph.empty())
            && action.baseMorph.size() <= 1024 && action.targetMorph.size() <= 1024
            && inRange(action.speed, 0.1f, 2.0f)
            && validExtraMorphs(action)
            && inRange(action.effectStart, 0.0f, action.duration)
            && inRange(action.effectX, -2.0f, 2.0f) && inRange(action.effectHeight, 0.0f, 2.0f);
    }

    constexpr const wchar_t* curveNames[] = { L"linear", L"smooth", L"easeIn", L"easeOut", L"bezier" };

    JsonObject encodeCurve(const BlendCurve& curve)
    {
        JsonObject result;
        result.SetNamedValue(L"mode", JsonValue::CreateStringValue(curveNames[static_cast<int>(curve.mode)]));
        result.SetNamedValue(L"x1", JsonValue::CreateNumberValue(curve.x1));
        result.SetNamedValue(L"y1", JsonValue::CreateNumberValue(curve.y1));
        result.SetNamedValue(L"x2", JsonValue::CreateNumberValue(curve.x2));
        result.SetNamedValue(L"y2", JsonValue::CreateNumberValue(curve.y2));
        return result;
    }

    BlendCurve readCurve(const JsonObject& item)
    {
        BlendCurve curve;
        if (!item.HasKey(L"curve"))
        {
            if (item.GetNamedBoolean(L"smooth", false))
                curve.mode = BlendCurve::Mode::Smooth;
            return curve;
        }

        const auto data = item.GetNamedObject(L"curve");
        const auto mode = data.GetNamedString(L"mode");
        const auto found = std::find(std::begin(curveNames), std::end(curveNames), mode);
        if (found == std::end(curveNames))
            throw winrt::hresult_invalid_argument();

        curve.mode = static_cast<BlendCurve::Mode>(found - std::begin(curveNames));
        curve.x1 = static_cast<float>(data.GetNamedNumber(L"x1", curve.x1));
        curve.y1 = static_cast<float>(data.GetNamedNumber(L"y1", curve.y1));
        curve.x2 = static_cast<float>(data.GetNamedNumber(L"x2", curve.x2));
        curve.y2 = static_cast<float>(data.GetNamedNumber(L"y2", curve.y2));
        return curve;
    }

    JsonObject encode(const ActionSequence& action)
    {
        JsonObject motion;
        motion.SetNamedValue(L"enabled", JsonValue::CreateBooleanValue(action.motionEnabled));
        motion.SetNamedValue(L"clip", JsonValue::CreateStringValue(winrt::to_hstring(action.clip)));

        motion.SetNamedValue(L"start", JsonValue::CreateNumberValue(action.motionStart));
        JsonObject expression;
        expression.SetNamedValue(L"enabled", JsonValue::CreateBooleanValue(action.faceEnabled));
        expression.SetNamedValue(L"base", JsonValue::CreateStringValue(winrt::to_hstring(action.baseMorph)));
        expression.SetNamedValue(L"target", JsonValue::CreateStringValue(winrt::to_hstring(action.targetMorph)));
        if (!action.extraMorphs.empty())
        {
            JsonArray extraTargets;
            for (const auto& morph : action.extraMorphs)
            {
                JsonObject target;
                target.SetNamedValue(L"name", JsonValue::CreateStringValue(winrt::to_hstring(morph.name)));
                target.SetNamedValue(L"weight", JsonValue::CreateNumberValue(morph.weight));
                target.SetNamedValue(L"start", JsonValue::CreateNumberValue(morph.start));
                target.SetNamedValue(L"peak", JsonValue::CreateNumberValue(morph.peak));
                target.SetNamedValue(L"end", JsonValue::CreateNumberValue(morph.end));
                target.SetNamedValue(L"smooth", JsonValue::CreateBooleanValue(morph.curve.mode != BlendCurve::Mode::Linear));
                target.SetNamedValue(L"curve", encodeCurve(morph.curve));
                extraTargets.Append(target);
            }

            expression.SetNamedValue(L"extraTargets", extraTargets);
        }
        expression.SetNamedValue(L"start", JsonValue::CreateNumberValue(action.faceStart));
        expression.SetNamedValue(L"peak", JsonValue::CreateNumberValue(action.facePeak));
        expression.SetNamedValue(L"end", JsonValue::CreateNumberValue(action.faceEnd));
        expression.SetNamedValue(L"weight", JsonValue::CreateNumberValue(action.faceStrength));
        expression.SetNamedValue(L"smooth", JsonValue::CreateBooleanValue(action.faceCurve.mode != BlendCurve::Mode::Linear));
        expression.SetNamedValue(L"curve", encodeCurve(action.faceCurve));

        JsonObject effect;
        effect.SetNamedValue(L"enabled", JsonValue::CreateBooleanValue(action.effectEnabled));
        effect.SetNamedValue(L"start", JsonValue::CreateNumberValue(action.effectStart));
        effect.SetNamedValue(L"offsetX", JsonValue::CreateNumberValue(action.effectX));
        effect.SetNamedValue(L"height", JsonValue::CreateNumberValue(action.effectHeight));

        JsonObject root;
        root.SetNamedValue(L"version", JsonValue::CreateNumberValue(formatVersion));
        root.SetNamedValue(L"duration", JsonValue::CreateNumberValue(action.duration));
        root.SetNamedValue(L"speed", JsonValue::CreateNumberValue(action.speed));
        root.SetNamedValue(L"motion", motion);
        JsonArray clips;
        for (const auto& c : action.clips)
        {
            JsonObject item;
            item.SetNamedValue(L"name",JsonValue::CreateStringValue(winrt::to_hstring(c.name)));
            item.SetNamedValue(L"voice",JsonValue::CreateBooleanValue(c.voice));
            item.SetNamedValue(L"start",JsonValue::CreateNumberValue(c.start));
            item.SetNamedValue(L"offset",JsonValue::CreateNumberValue(c.offset));
            item.SetNamedValue(L"length",JsonValue::CreateNumberValue(c.length));
            item.SetNamedValue(L"source",JsonValue::CreateNumberValue(c.source));
            item.SetNamedValue(L"curve", encodeCurve(c.fadeIn));
            clips.Append(item);
        }
        root.SetNamedValue(L"clips",clips);
        JsonArray markers;
        for (const auto& marker : action.markers)
        {
            JsonObject item;
            item.SetNamedValue(L"time", JsonValue::CreateNumberValue(marker.time));
            item.SetNamedValue(L"comment", JsonValue::CreateStringValue(winrt::to_hstring(marker.comment)));
            markers.Append(item);
        }
        if (!action.markers.empty())
            root.SetNamedValue(L"markers", markers);
        if (!action.audioClip.empty())
        {
            root.SetNamedValue(L"audioClip", JsonValue::CreateStringValue(winrt::to_hstring(action.audioClip)));
            root.SetNamedValue(L"audioStart", JsonValue::CreateNumberValue(action.audioStart));
        }
        root.SetNamedValue(L"expression", expression);
        root.SetNamedValue(L"effect", effect);
        return root;
    }

    ActionSequence decode(const JsonObject& root)
    {
        const auto motion = root.GetNamedObject(L"motion");
        const auto expression = root.GetNamedObject(L"expression");
        const auto effect = root.GetNamedObject(L"effect");

        ActionSequence action;
        action.duration = static_cast<float>(root.GetNamedNumber(L"duration"));
        action.speed = static_cast<float>(root.GetNamedNumber(L"speed", 1.0));
        if (root.HasKey(L"markers"))
        {
            for (const auto& value : root.GetNamedArray(L"markers"))
            {
                if (action.markers.size() >= 128)
                    throw winrt::hresult_invalid_argument();
                const auto item = value.GetObject();
                action.markers.push_back({static_cast<float>(item.GetNamedNumber(L"time")),
                                          winrt::to_string(item.GetNamedString(L"comment"))});
            }
        }
        action.legacyLayout = !root.HasKey(L"clips");
        if (!action.legacyLayout)
        {
            for (const auto& value : root.GetNamedArray(L"clips"))
            {
                if (action.clips.size() >= 256) throw winrt::hresult_invalid_argument();
                const auto item = value.GetObject();
                action.clips.push_back({winrt::to_string(item.GetNamedString(L"name")),item.GetNamedBoolean(L"voice"),
                    static_cast<float>(item.GetNamedNumber(L"start")),static_cast<float>(item.GetNamedNumber(L"offset")),
                    static_cast<float>(item.GetNamedNumber(L"length")),static_cast<float>(item.GetNamedNumber(L"source")), readCurve(item)});
            }
        }
        action.motionStart = static_cast<float>(motion.GetNamedNumber(L"start", 0.0));
        action.audioStart = static_cast<float>(root.GetNamedNumber(L"audioStart", 0.0));
        action.audioClip = winrt::to_string(root.GetNamedString(L"audioClip", L""));
        action.motionEnabled = motion.GetNamedBoolean(L"enabled");
        action.clip = HeroineAnimationAssets::canonicalMotionName(winrt::to_string(motion.GetNamedString(L"clip")));
        action.faceEnabled = expression.GetNamedBoolean(L"enabled");
        action.baseMorph = winrt::to_string(expression.GetNamedString(L"base"));
        action.targetMorph = winrt::to_string(expression.GetNamedString(L"target"));

        action.faceStart = static_cast<float>(expression.GetNamedNumber(L"start"));
        action.facePeak = static_cast<float>(expression.GetNamedNumber(L"peak"));
        action.faceEnd = static_cast<float>(expression.GetNamedNumber(L"end"));
        action.faceStrength = static_cast<float>(expression.GetNamedNumber(L"weight"));
        action.faceCurve = readCurve(expression);

        if (expression.HasKey(L"extraTargets"))
        {
            const auto targets = expression.GetNamedArray(L"extraTargets");
            if (targets.Size() > MorphTarget::maxExtraTargets)
                throw winrt::hresult_invalid_argument();

            for (const auto& entry : targets)
            {
                const auto target = entry.GetObject();
                MorphTarget morph;
                morph.name = winrt::to_string(target.GetNamedString(L"name"));
                morph.weight = static_cast<float>(target.GetNamedNumber(L"weight"));
                if (!inRange(morph.weight, 0.0f, 1.0f))
                    throw winrt::hresult_invalid_argument();

                if (target.HasKey(L"start") || target.HasKey(L"peak") || target.HasKey(L"end")
                    || target.HasKey(L"smooth"))
                {
                    morph.start = static_cast<float>(target.GetNamedNumber(L"start"));
                    morph.peak = static_cast<float>(target.GetNamedNumber(L"peak"));
                    morph.end = static_cast<float>(target.GetNamedNumber(L"end"));
                    morph.curve = readCurve(target);
                }
                else
                {
                    // 旧データでは、主キーの時刻と強さを追加キーにも掛けていた。
                    morph.start = action.faceStart;
                    morph.peak = action.facePeak;
                    morph.end = action.faceEnd;
                    morph.weight *= action.faceStrength;
                    morph.curve = action.faceCurve;
                }

                action.extraMorphs.push_back(std::move(morph));
            }
        }
        action.effectEnabled = effect.GetNamedBoolean(L"enabled");
        action.effectStart = static_cast<float>(effect.GetNamedNumber(L"start"));
        action.effectX = static_cast<float>(effect.GetNamedNumber(L"offsetX"));
        action.effectHeight = static_cast<float>(effect.GetNamedNumber(L"height"));
        return action;
    }

    bool writeAtomically(const char* path, const std::string& json)
    {
        if (!CreateDirectoryA(actionDirectory, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
            return false;

        char temporary[MAX_PATH];
        if (!GetTempFileNameA(actionDirectory, "act", 0, temporary))
            return false;

        std::ofstream file(temporary, std::ios::binary);
        file << json << '\n';
        file.close();
        const bool saved = file && MoveFileExA(temporary, path,
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!saved)
            DeleteFileA(temporary);

        return saved;
    }

    bool saveAction(const char* path, const ActionSequence& action)
    {
        std::string json;
        return ActionFile::serialize(action, json) && writeAtomically(path, json);
    }
}

// =========================================================
// 検証に通った JSON だけを反映し、保存時は途中のファイルを公開しない
// =========================================================
bool ActionFile::serialize(const ActionSequence& action, std::string& json)
{
    if (!isValid(action))
        return false;
    try
    {
        ensureJsonApartment();
        json = winrt::to_string(encode(action).Stringify());
        return json.size() <= maxFileSize;
    }
    catch (const winrt::hresult_error&)
    {
        return false;
    }
}

bool ActionFile::validate(const ActionSequence& action)
{
    return isValid(action);
}

bool ActionFile::load(const char* path, ActionSequence& action)
{
    if (!path || !*path)
        return false;

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        return false;

    const auto size = file.tellg();
    if (size <= 0 || size > maxFileSize)
        return false;

    std::string json(static_cast<size_t>(size), '\0');
    file.seekg(0);
    if (!file.read(&json[0], static_cast<std::streamsize>(size)))
        return false;

    return deserialize(json, action);
}

bool ActionFile::deserialize(const std::string& json, ActionSequence& action)
{
    if (json.empty() || json.size() > maxFileSize)
        return false;
    try
    {
        ensureJsonApartment();
        const auto root = JsonObject::Parse(winrt::to_hstring(json));
        if (root.GetNamedNumber(L"version") != formatVersion)
            return false;

        auto candidate = decode(root);
        if (!isValid(candidate))
            return false;

        action = std::move(candidate);
        return true;
    }
    catch (const winrt::hresult_error&)
    {
        return false;
    }
}


// =========================================================
// 入力をファイル名として検証し、保存先を asset/actions に限定する
// =========================================================
std::string ActionFile::pathForName(const std::string& name)
{
    std::string stem = name;
    if (stem.size() >= 5 && _stricmp(stem.c_str() + stem.size() - 5, ".json") == 0)
        stem.resize(stem.size() - 5);

    if (stem.empty() || stem.size() > 64 || stem.front() == ' ' || stem.back() == ' ')
        return {};

    const bool validCharacters = std::all_of(stem.begin(), stem.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
            || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' ';
    });
    if (!validCharacters)
        return {};

    constexpr const char* reserved[] = { "CON", "PRN", "AUX", "NUL" };
    for (const auto* device : reserved)
    {
        if (_stricmp(stem.c_str(), device) == 0)
            return {};
    }

    if (stem.size() == 4 && stem[3] >= '0' && stem[3] <= '9' &&
        (_strnicmp(stem.c_str(), "COM", 3) == 0 || _strnicmp(stem.c_str(), "LPT", 3) == 0))
        return {};

    return std::string(actionDirectory) + "/" + stem + ".json";
}

// =========================================================
// 保存フォルダーの JSON を列挙し、読み込める名前だけ一覧にする
// =========================================================
std::vector<std::string> ActionFile::listNames()
{
    std::vector<std::string> names;
    const auto pattern = std::string(actionDirectory) + "/*.json";
    WIN32_FIND_DATAA entry{};
    const HANDLE search = FindFirstFileA(pattern.c_str(), &entry);
    if (search == INVALID_HANDLE_VALUE)
        return names;

    do
    {
        if (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;

        const std::string fileName = entry.cFileName;
        if (fileName.size() <= 5 || _stricmp(fileName.c_str() + fileName.size() - 5, ".json") != 0)
            continue;

        const auto name = fileName.substr(0, fileName.size() - 5);
        if (!pathForName(name).empty())
            names.push_back(name);
    } while (FindNextFileA(search, &entry));

    FindClose(search);
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        return _stricmp(a.c_str(), b.c_str()) < 0;
    });
    return names;
}

bool ActionFile::loadNamed(const std::string& name, ActionSequence& action)
{
    const auto path = pathForName(name);
    return !path.empty() && load(path.c_str(), action);
}

bool ActionFile::saveNamed(const std::string& name, const ActionSequence& action)
{
    const auto path = pathForName(name);
    return !path.empty() && saveAction(path.c_str(), action);
}
