#include "animation/rig/RigProfile.h"
#define NOMINMAX
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <filesystem>
#include <fstream>
#include <set>
#pragma comment(lib, "windowsapp.lib")

namespace Rig
{
    namespace
    {
        using namespace winrt::Windows::Data::Json;

        // Bone names and hierarchy identify the rig independently of drive letters and filenames.
        std::string identity(const Skeleton& skeleton)
        {
            uint64_t hash = 14695981039346656037ULL;
            for (const auto& node : skeleton.nodes)
            {
                for (unsigned char c : node.name) hash = (hash ^ c) * 1099511628211ULL;
                hash = (hash ^ static_cast<uint32_t>(node.parent)) * 1099511628211ULL;
            }
            return std::to_string(hash);
        }

        JsonObject encode(const Skeleton& rig)
        {
            JsonObject data;
            data.SetNamedValue(L"rig", JsonValue::CreateStringValue(winrt::to_hstring(identity(rig))));
            for (int i = 0; i < count; ++i)
            {
                const int index = rig.mapping[i];
                const auto name = index < 0 ? std::string{} : rig.nodes[index].name;
                data.SetNamedValue(winrt::to_hstring(slots[i].id), JsonValue::CreateStringValue(winrt::to_hstring(name)));
            }
            return data;
        }

        bool decode(const JsonObject& data, const Skeleton& rig, std::array<int, count>& mapping)
        {
            if (winrt::to_string(data.GetNamedString(L"rig")) != identity(rig)) return false;
            std::set<int> used;
            for (int i = 0; i < count; ++i)
            {
                const auto name = winrt::to_string(data.GetNamedString(winrt::to_hstring(slots[i].id)));
                mapping[i] = name.empty() ? -1 : rig.find(name);
                if (!name.empty() && (mapping[i] < 0 || !used.insert(mapping[i]).second)) return false;
            }
            return true;
        }
    }

    std::string profilePath(const Skeleton& source, const Skeleton& target)
    {
        return ".preview-local/rig-" + identity(source) + "-" + identity(target) + ".json";
    }

    bool save(const std::string& path, const Skeleton& source, const Skeleton& target, const Settings& settings)
    {
        wchar_t temp[MAX_PATH]{};
        try
        {
            JsonObject data;
            data.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
            data.SetNamedValue(L"source", encode(source));
            data.SetNamedValue(L"target", encode(target));
            data.SetNamedValue(L"alignLimbs", JsonValue::CreateBooleanValue(settings.alignLimbs));
            data.SetNamedValue(L"inPlace", JsonValue::CreateBooleanValue(settings.inPlace));
            data.SetNamedValue(L"travel", JsonValue::CreateNumberValue(settings.travel));
            const auto file = std::filesystem::u8path(path);
            std::filesystem::create_directories(file.parent_path());
            if (!GetTempFileNameW(file.parent_path().c_str(), L"rig", 0, temp)) return false;
            std::ofstream output(temp, std::ios::binary);
            output << winrt::to_string(data.Stringify());
            output.close();
            if (output && MoveFileExW(temp, file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        }
        catch (...) { }
        if (*temp) DeleteFileW(temp);
        return false;
    }

    bool load(const std::string& path, Skeleton& source, Skeleton& target, Settings& settings)
    {
        try
        {
            std::ifstream input(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
            if (!input || input.tellg() <= 0 || input.tellg() > std::streamoff(65536)) return false;
            std::string bytes(static_cast<size_t>(input.tellg()), 0);
            input.seekg(0);
            if (!input.read(bytes.data(), bytes.size())) return false;
            const auto data = JsonObject::Parse(winrt::to_hstring(bytes));
            if (data.GetNamedNumber(L"version") != 1) return false;
            std::array<int, count> a, b;
            if (!decode(data.GetNamedObject(L"source"), source, a) ||
                !decode(data.GetNamedObject(L"target"), target, b)) return false;
            Settings next;
            next.alignLimbs = data.GetNamedBoolean(L"alignLimbs");
            next.inPlace = data.GetNamedBoolean(L"inPlace");
            next.travel = static_cast<float>(data.GetNamedNumber(L"travel"));
            if (!(next.travel >= 0 && next.travel <= 2)) return false;
            source.mapping = a;
            target.mapping = b;
            settings = next;
            return true;
        }
        catch (...) { return false; }
    }
}
