#include "ai/profile/HeroineProfile.h"
#define NOMINMAX
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <stdexcept>
#pragma comment(lib, "windowsapp.lib")

namespace
{
    using namespace winrt::Windows::Data::Json;
    std::string lower(std::string text)
    {
        for (auto& c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        return text;
    }
    std::string string(const JsonObject& object, const wchar_t* key, size_t maximum, bool required = true)
    {
        auto text = winrt::to_string(object.GetNamedString(key, L""));
        if ((required && text.empty()) || text.size() > maximum) throw std::runtime_error("Invalid profile text length");
        for (unsigned char c : text) if (c < 32 && c != '\n' && c != '\r' && c != '\t') throw std::runtime_error("Invalid profile control character");
        return text;
    }
    JsonObject readObject(const std::filesystem::path& path, size_t maximum)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        if (!input || input.tellg() <= 0 || input.tellg() > static_cast<std::streamoff>(maximum)) throw std::runtime_error("Missing or oversized JSON file");
        std::string bytes(static_cast<size_t>(input.tellg()), '\0');
        input.seekg(0); input.read(&bytes[0], static_cast<std::streamsize>(bytes.size()));
        if (!input || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0) <= 0)
            throw std::runtime_error("Profile must be UTF-8");
        if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0) bytes.erase(0, 3);
        const auto object = JsonObject::Parse(winrt::to_hstring(bytes));
        if (object.GetNamedNumber(L"version") != 1) throw std::runtime_error("Unsupported profile version");
        return object;
    }
    std::vector<AI::ProfileSection> readSections(const JsonObject& object, const wchar_t* key)
    {
        std::vector<AI::ProfileSection> sections;
        if (!object.HasKey(key)) return sections;
        const auto array = object.GetNamedArray(key);
        if (array.Size() > 96) throw std::runtime_error("Too many profile sections");
        for (const auto& value : array)
        {
            const auto item = value.GetObject();
            AI::ProfileSection section;
            section.id = string(item, L"id", 64);
            section.title = string(item, L"title", 240);
            section.text = string(item, L"text", 24000, false);
            section.enabled = item.GetNamedBoolean(L"enabled", true);
            const double priority = item.GetNamedNumber(L"priority", 50);
            if (!std::isfinite(priority) || priority < 0 || priority > 100 || std::floor(priority) != priority) throw std::runtime_error("Priority must be 0..100");
            section.priority = static_cast<int>(priority);
            if (item.HasKey(L"keywords"))
            {
                const auto keywords = item.GetNamedArray(L"keywords");
                if (keywords.Size() > 32) throw std::runtime_error("Too many keywords");
                for (const auto& keyword : keywords)
                {
                    auto text = winrt::to_string(keyword.GetString());
                    if (text.empty() || text.size() > 160) throw std::runtime_error("Invalid keyword");
                    section.keywords.push_back(lower(text));
                }
            }
            if (std::any_of(sections.begin(), sections.end(), [&](const auto& other) { return other.id == section.id; })) throw std::runtime_error("Duplicate section id");
            sections.push_back(std::move(section));
        }
        return sections;
    }
}

bool AI::HeroineProfiles::validId(const std::string& id)
{
    return !id.empty() && id.size() <= 48 && id.front() != '_' && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}

std::vector<std::string> AI::HeroineProfiles::list(const std::string& root)
{
    std::vector<std::string> ids;
    std::error_code error;
    std::filesystem::directory_iterator entry(root, error), end;
    while (!error && entry != end && ids.size() < 32)
    {
        const auto id = entry->path().filename().string();
        if (validId(id) && entry->is_directory(error) && std::filesystem::is_regular_file(entry->path() / "profile.json", error)) ids.push_back(id);
        entry.increment(error);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

bool AI::HeroineProfiles::load(const std::string& id, HeroineProfile& output, std::string& error, const std::string& root)
{
    try
    {
        if (!validId(id)) throw std::runtime_error("Invalid heroine id");
        const auto folder = std::filesystem::path(root) / id;
        const auto object = readObject(folder / "profile.json", 256 * 1024);
        HeroineProfile candidate;
        candidate.id = string(object, L"id", 48);
        if (candidate.id != id) throw std::runtime_error("Folder name and profile id differ");
        candidate.displayName = string(object, L"display_name", 160);
        const auto models = object.GetNamedArray(L"model_files");
        if (models.Size() > 16) throw std::runtime_error("Too many models");
        for (const auto& value : models)
        {
            auto model = winrt::to_string(value.GetString());
            if (model.empty() || model.size() > 128 || model.find_first_of("/\\:") != std::string::npos) throw std::runtime_error("Use model filenames only");
            candidate.modelFiles.push_back(lower(model));
        }
        candidate.core.clear();
        for (const auto& field : object.GetNamedObject(L"core"))
        {
            const auto value = winrt::to_string(field.Value().GetString());
            for (unsigned char c : value) if (c < 32 && c != '\n' && c != '\r' && c != '\t') throw std::runtime_error("Invalid core control character");
            if (!value.empty()) candidate.core += winrt::to_string(field.Key()) + ": " + value + "\n";
        }
        if (candidate.core.empty() || candidate.core.size() > 3000) throw std::runtime_error("Core must be 1..3000 UTF-8 bytes; move details to sections");
        candidate.sections = readSections(object, L"sections");
        const auto playerPath = folder / "player.local.json";
        if (std::filesystem::exists(playerPath))
        {
            const auto player = readObject(playerPath, 128 * 1024);
            for (const auto* key : { L"player_name", L"preferred_address", L"relationship" })
            {
                const auto value = string(player, key, 240, false);
                if (!value.empty()) candidate.playerCore += winrt::to_string(key) + ": " + value + "\n";
            }
            candidate.playerFacts = readSections(player, L"facts");
            candidate.hasPlayerFile = true;
        }
        output = std::move(candidate);
        error.clear();
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); }
    catch (...) { error = "Invalid profile JSON, field type, or UTF-8"; }
    return false;
}

bool AI::HeroineProfile::matchesModel(const std::string& path) const
{
    const auto slash = path.find_last_of("/\\");
    const auto file = lower(path.substr(slash == std::string::npos ? 0 : slash + 1));
    return std::find(modelFiles.begin(), modelFiles.end(), file) != modelFiles.end();
}

size_t AI::HeroineProfiles::promptBudget(unsigned int contextTokens)
{
    return std::min<size_t>(14000, contextTokens > 2048 ? std::max<size_t>(1200, (contextTokens - 2048) * 2) : 1200);
}

bool AI::HeroineProfile::prompt(const std::string& question, size_t byteBudget, ProfilePrompt& output, std::string& error) const
{
    ProfilePrompt candidate;
    candidate.text = u8"以下はこの人物の設定です。未記載の過去や関係を事実として作らないでください。\n[基本設定]\n" + core;
    if (!playerCore.empty()) candidate.text += u8"[このプレイヤーとの個別設定・呼び方を優先]\n" + playerCore;
    if (candidate.text.size() > byteBudget) { error = u8"基本設定が文脈予算を超えています。coreを短くするか文脈容量を増やしてください。"; return false; }
    struct Ranked { const ProfileSection* section; int score; bool player; };
    std::vector<Ranked> ranked;
    const auto query = lower(question);
    for (bool player : { false, true })
        for (const auto& section : player ? playerFacts : sections)
        {
            if (!section.enabled || section.text.empty()) continue;
            int score = section.priority + (player ? 10 : 0);
            for (const auto& keyword : section.keywords) if (query.find(keyword) != std::string::npos) score += 200;
            ranked.push_back({ &section, score, player });
        }
    std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.score > b.score; });
    for (const auto& item : ranked)
    {
        const auto& section = *item.section;
        const auto block = "\n[" + (item.player ? std::string(u8"プレイヤー個別: ") : std::string{}) + section.title + "]\n" + section.text + "\n";
        if (candidate.text.size() + block.size() > byteBudget) { ++candidate.omitted; continue; }
        candidate.text += block;
        candidate.selected.push_back((item.player ? "player/" : "") + section.id);
    }
    output = std::move(candidate);
    error.clear();
    return true;
}
