#include "ai/events/ConversationEvent.h"
#define NOMINMAX
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <stdexcept>
#pragma comment(lib, "windowsapp.lib")

namespace
{
    using namespace winrt::Windows::Data::Json;
    void require(bool value, const char* error) { if (!value) throw std::runtime_error(error); }
    bool text(const std::string& value, size_t maximum, bool empty = false)
    {
        if ((!empty && value.empty()) || value.size() > maximum) return false;
        if (!value.empty() && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0) <= 0) return false;
        return std::none_of(value.begin(), value.end(), [](unsigned char c) { return c < 32 && c != '\n' && c != '\r' && c != '\t'; });
    }
    JsonObject read(const std::string& path, size_t maximum)
    {
        std::ifstream input(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
        require(input && input.tellg() > 0 && input.tellg() <= static_cast<std::streamoff>(maximum), "Missing or oversized JSON");
        std::string bytes(static_cast<size_t>(input.tellg()), '\0'); input.seekg(0); input.read(bytes.data(), bytes.size());
        require(static_cast<bool>(input) && text(bytes, maximum), "Invalid UTF-8 JSON");
        if (bytes.compare(0, 3, "\xef\xbb\xbf") == 0) bytes.erase(0, 3);
        auto object = JsonObject::Parse(winrt::to_hstring(bytes));
        require(object.GetNamedNumber(L"version") == 1, "Unsupported event/save version");
        return object;
    }
    bool write(const std::string& path, const JsonObject& value, std::string& error)
    {
        const auto target = std::filesystem::u8path(path);
        wchar_t temporary[MAX_PATH]{};
        try
        {
            std::filesystem::create_directories(target.parent_path());
            require(GetTempFileNameW(target.parent_path().c_str(), L"evt", 0, temporary) != 0, "Cannot create temporary save file");
            std::ofstream output(temporary, std::ios::binary);
            const auto bytes = winrt::to_string(value.Stringify());
            output.write(bytes.data(), bytes.size()); output.close();
            require(static_cast<bool>(output), "Cannot write save file");
            require(MoveFileExW(temporary, target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0, "Cannot replace save file");
            error.clear(); return true;
        }
        catch (const std::exception& e) { error = e.what(); }
        catch (...) { error = "Cannot save JSON"; }
        if (*temporary) DeleteFileW(temporary);
        return false;
    }
    void put(JsonObject& object, const wchar_t* key, const std::string& value) { object.SetNamedValue(key, JsonValue::CreateStringValue(winrt::to_hstring(value))); }
    std::string get(const JsonObject& object, const wchar_t* key, const wchar_t* fallback = L"") { return winrt::to_string(object.GetNamedString(key, fallback)); }
    std::map<std::string, bool> flags(const JsonObject& object, const wchar_t* key)
    {
        std::map<std::string, bool> result;
        if (object.HasKey(key)) for (const auto& field : object.GetNamedObject(key))
            result.emplace(winrt::to_string(field.Key()), field.Value().GetBoolean());
        return result;
    }
    JsonObject flags(const std::map<std::string, bool>& values)
    {
        JsonObject result;
        for (const auto& field : values) result.SetNamedValue(winrt::to_hstring(field.first), JsonValue::CreateBooleanValue(field.second));
        return result;
    }
    bool validFlags(const std::map<std::string, bool>& values)
    {
        return values.size() <= 128 && std::all_of(values.begin(), values.end(), [](const auto& field) { return Dialogue::validId(field.first); });
    }
    Dialogue::Node readNode(const JsonObject& object)
    {
        Dialogue::Node node;
        node.id = get(object, L"id"); node.text = get(object, L"text"); node.next = get(object, L"next");
        require(parseEmotion(get(object, L"emotion", L"neutral"), node.emotion), "Unknown emotion");
        require(parseGesture(get(object, L"gesture", L"none"), node.gesture), "Unknown gesture");
        if (object.HasKey(L"choices")) for (const auto& item : object.GetNamedArray(L"choices"))
        {
            auto c = item.GetObject();
            node.choices.push_back({ get(c, L"text"), get(c, L"next"), flags(c, L"set_flags") });
        }
        return node;
    }
    JsonObject nodeJson(const Dialogue::Node& node)
    {
        JsonObject object; put(object, L"id", node.id); put(object, L"text", node.text); put(object, L"next", node.next);
        put(object, L"emotion", emotionName(node.emotion)); put(object, L"gesture", gestureName(node.gesture));
        JsonArray choices;
        for (const auto& choice : node.choices)
        {
            JsonObject c; put(c, L"text", choice.text); put(c, L"next", choice.next); c.SetNamedValue(L"set_flags", flags(choice.flags)); choices.Append(c);
        }
        object.SetNamedValue(L"choices", choices); return object;
    }
    bool validNode(const Dialogue::Node& node, bool optional = false)
    {
        if (!text(node.text, 960, optional) || node.emotion < HeroineEmotion::neutral || node.emotion >= HeroineEmotion::count
            || node.gesture < HeroineGestureKind::none || node.gesture >= HeroineGestureKind::count || node.choices.size() > 6) return false;
        // At most 240 Unicode code points, matching the free-talk output/history limit.
        size_t count = 0; for (unsigned char c : node.text) if ((c & 0xc0) != 0x80) ++count;
        if (count > 240) return false;
        if (!optional && std::none_of(node.text.begin(), node.text.end(), [](unsigned char c) { return c > 32; })) return false;
        for (const auto& c : node.choices) if (!text(c.text, 320) || !validFlags(c.flags)) return false;
        return node.choices.empty() || node.next.empty();
    }
    bool number(double n, double maximum) { return std::isfinite(n) && n >= 0 && n <= maximum; }
}

bool Dialogue::validId(const std::string& id)
{
    return !id.empty() && id.size() <= 48 && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

const Dialogue::Node* Dialogue::Event::find(const std::string& id) const
{
    for (const auto& node : nodes) if (node.id == id) return &node;
    return nullptr;
}

bool Dialogue::validate(const Event& event, std::string& error)
{
    try
    {
        require(validId(event.id) && text(event.title, 240), "Invalid event ID/title");
        require(event.trigger == "talk" || event.trigger == "enter" || event.trigger == "manual", "Unknown trigger");
        require(event.repeat == "once" || event.repeat == "cooldown" || event.repeat == "always", "Unknown repeat rule");
        require(event.priority >= 0 && event.priority <= 100, "Priority must be 0..100");
        require(number(event.cooldown, 31536000) && number(event.revisitCooldown, 31536000) && event.revisitCooldown >= 1
            && number(event.recentSeconds, 31536000), "Invalid cooldown/recent interval");
        require(std::isfinite(event.radius) && event.radius >= 0.1f && event.radius <= 1000 && std::isfinite(event.x) && std::isfinite(event.y) && std::isfinite(event.z), "Invalid trigger area");
        require(validFlags(event.requiresFlags) && validFlags(event.finishFlags) && event.requiresCompleted.size() <= 128, "Invalid flags/requirements");
        for (const auto& id : event.requiresCompleted) require(validId(id) && id != event.id, "Invalid completed requirement");
        require(!event.nodes.empty() && event.nodes.size() <= 128, "Event needs 1..128 nodes");
        std::set<std::string> ids;
        for (const auto& node : event.nodes) require(validId(node.id) && ids.insert(node.id).second && validNode(node), "Invalid/duplicate node, text or choices");
        require(event.find(event.entry) != nullptr, "Entry node is missing");
        for (const auto& node : event.nodes)
        {
            require(node.next.empty() || event.find(node.next), "Missing next node");
            for (const auto& c : node.choices) require(!c.next.empty() && event.find(c.next), "Every choice needs a reply destination");
        }
        require(validNode(event.revisit, true) && event.revisit.next.empty() && event.revisit.choices.empty()
            && validNode(event.revisitLater, true) && event.revisitLater.next.empty() && event.revisitLater.choices.empty(), "Revisit must be a single line");
        // Every reachable branch must be able to finish; cycles that trap the player are rejected.
        std::set<std::string> visiting, visited;
        std::function<void(const Node&)> visit = [&](const Node& n) {
            require(!visiting.count(n.id), "Conversation contains a cycle");
            if (visited.count(n.id)) return;
            visiting.insert(n.id);
            if (!n.next.empty()) visit(*event.find(n.next));
            for (const auto& c : n.choices) if (!c.next.empty()) visit(*event.find(c.next));
            visiting.erase(n.id); visited.insert(n.id);
        };
        for (const auto& node : event.nodes) visit(node);
        error.clear(); return true;
    }
    catch (const std::exception& e) { error = e.what(); return false; }
}

bool Dialogue::loadEvent(const std::string& path, Event& output, std::string& error)
{
    try
    {
        auto o = read(path, 256 * 1024); Event e;
        e.id = get(o, L"id"); e.title = get(o, L"title"); e.entry = get(o, L"entry");
        e.enabled = o.GetNamedBoolean(L"enabled", true); e.trigger = get(o, L"trigger", L"talk"); e.repeat = get(o, L"repeat", L"once");
        const double priority = o.GetNamedNumber(L"priority", 50);
        require(number(priority, 100) && std::floor(priority) == priority, "Invalid priority"); e.priority = static_cast<int>(priority);
        e.radius = static_cast<float>(o.GetNamedNumber(L"radius", 3));
        e.x = static_cast<float>(o.GetNamedNumber(L"x", 0)); e.y = static_cast<float>(o.GetNamedNumber(L"y", 0)); e.z = static_cast<float>(o.GetNamedNumber(L"z", 0));
        e.cooldown = o.GetNamedNumber(L"cooldown_seconds", 60); e.revisitCooldown = o.GetNamedNumber(L"revisit_cooldown_seconds", 15); e.recentSeconds = o.GetNamedNumber(L"recent_seconds", 300);
        e.requiresFlags = flags(o, L"requires_flags"); e.finishFlags = flags(o, L"finish_flags");
        if (o.HasKey(L"requires_completed")) for (const auto& value : o.GetNamedArray(L"requires_completed")) e.requiresCompleted.push_back(winrt::to_string(value.GetString()));
        for (const auto& value : o.GetNamedArray(L"nodes")) e.nodes.push_back(readNode(value.GetObject()));
        if (o.HasKey(L"revisit")) e.revisit = readNode(o.GetNamedObject(L"revisit"));
        if (o.HasKey(L"revisit_later")) e.revisitLater = readNode(o.GetNamedObject(L"revisit_later"));
        if (!validate(e, error)) return false;
        require(std::filesystem::u8path(path).stem().u8string() == e.id, "Event ID must match filename");
        output = std::move(e); error.clear(); return true;
    }
    catch (const std::exception& e) { error = e.what(); }
    catch (...) { error = "Invalid event JSON or field type"; }
    return false;
}

bool Dialogue::saveEvent(const std::string& folder, const Event& e, std::string& error)
{
    if (!validate(e, error)) return false;
    JsonObject o; o.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
    put(o, L"id", e.id); put(o, L"title", e.title); put(o, L"entry", e.entry); put(o, L"trigger", e.trigger); put(o, L"repeat", e.repeat);
    o.SetNamedValue(L"enabled", JsonValue::CreateBooleanValue(e.enabled)); o.SetNamedValue(L"priority", JsonValue::CreateNumberValue(e.priority));
    for (const auto& p : std::vector<std::pair<const wchar_t*, double>>{ {L"radius",e.radius},{L"x",e.x},{L"y",e.y},{L"z",e.z},{L"cooldown_seconds",e.cooldown},{L"revisit_cooldown_seconds",e.revisitCooldown},{L"recent_seconds",e.recentSeconds} }) o.SetNamedValue(p.first, JsonValue::CreateNumberValue(p.second));
    o.SetNamedValue(L"requires_flags", flags(e.requiresFlags)); o.SetNamedValue(L"finish_flags", flags(e.finishFlags));
    JsonArray requirements; for (const auto& id : e.requiresCompleted) requirements.Append(JsonValue::CreateStringValue(winrt::to_hstring(id))); o.SetNamedValue(L"requires_completed", requirements);
    JsonArray nodes; for (const auto& n : e.nodes) nodes.Append(nodeJson(n)); o.SetNamedValue(L"nodes", nodes);
    o.SetNamedValue(L"revisit", nodeJson(e.revisit)); o.SetNamedValue(L"revisit_later", nodeJson(e.revisitLater));
    if (winrt::to_string(o.Stringify()).size() > 256 * 1024) { error = "Event JSON exceeds 256 KiB"; return false; }
    return write((std::filesystem::u8path(folder) / (e.id + ".json")).u8string(), o, error);
}

std::vector<Dialogue::Event> Dialogue::loadEvents(const std::string& folder, std::string& errors)
{
    std::vector<Event> result; errors.clear();
    std::error_code ec;
    std::filesystem::directory_iterator entry(std::filesystem::u8path(folder), ec), end;
    if (ec && ec != std::errc::no_such_file_or_directory) errors = ec.message();
    while (!ec && entry != end)
    {
        if (entry->is_regular_file(ec) && entry->path().extension() == ".json")
        {
            Event e; std::string error;
            if (result.size() >= 128) { errors += "\nToo many event files (max 128)"; break; }
            if (loadEvent(entry->path().u8string(), e, error)) result.push_back(std::move(e));
            else errors += entry->path().filename().u8string() + ": " + error + "\n";
        }
        entry.increment(ec);
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.priority != b.priority ? a.priority > b.priority : a.id < b.id; });
    return result;
}

bool Dialogue::loadProgress(const std::string& path, Progress& output, std::string& error)
{
    try
    {
        if (!std::filesystem::exists(std::filesystem::u8path(path))) { output = {}; error.clear(); return true; }
        auto o = read(path, 512 * 1024); Progress p; p.flags = flags(o, L"flags");
        require(validFlags(p.flags), "Invalid saved flags");
        for (const auto& field : o.GetNamedObject(L"events"))
        {
            auto id = winrt::to_string(field.Key()); require(validId(id) && p.events.size() < 128, "Invalid saved event ID/count");
            auto r = field.Value().GetObject(); Record record;
            double s = r.GetNamedNumber(L"started"), c = r.GetNamedNumber(L"completed");
            require(number(s, 1000000) && number(c, s) && std::floor(s) == s && std::floor(c) == c, "Invalid saved event counts");
            record.started = static_cast<unsigned int>(s); record.completed = static_cast<unsigned int>(c);
            record.lastPlayed = r.GetNamedNumber(L"last_played"); record.lastCompleted = r.GetNamedNumber(L"last_completed");
            require(number(record.lastPlayed, 1e12) && number(record.lastCompleted, record.lastPlayed), "Invalid saved timestamps");
            p.events.emplace(id, record);
        }
        output = std::move(p); error.clear(); return true;
    }
    catch (const std::exception& e) { error = e.what(); }
    catch (...) { error = "Invalid progress JSON or field type"; }
    return false;
}

bool Dialogue::saveProgress(const std::string& path, const Progress& progress, std::string& error)
{
    if (!validFlags(progress.flags) || progress.events.size() > 128) { error = "Too many progress records/flags"; return false; }
    JsonObject o, records; o.SetNamedValue(L"version", JsonValue::CreateNumberValue(1)); o.SetNamedValue(L"flags", flags(progress.flags));
    for (const auto& field : progress.events)
    {
        const auto& r = field.second;
        if (!validId(field.first) || r.started > 1000000 || r.completed > r.started || !number(r.lastPlayed,1e12) || !number(r.lastCompleted,r.lastPlayed)) { error = "Invalid progress record"; return false; }
        JsonObject record;
        record.SetNamedValue(L"started", JsonValue::CreateNumberValue(r.started)); record.SetNamedValue(L"completed", JsonValue::CreateNumberValue(r.completed));
        record.SetNamedValue(L"last_played", JsonValue::CreateNumberValue(r.lastPlayed)); record.SetNamedValue(L"last_completed", JsonValue::CreateNumberValue(r.lastCompleted));
        records.SetNamedValue(winrt::to_hstring(field.first), record);
    }
    o.SetNamedValue(L"events", records); return write(path, o, error);
}

double Dialogue::now() { return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count(); }

std::string Dialogue::EventPlayer::blocked(const Event& event, const Progress& progress, double time) const
{
    if (m_active) return u8"別のイベントを再生中";
    if (!event.enabled) return u8"イベントが無効";
    for (const auto& f : event.requiresFlags)
    {
        auto found = progress.flags.find(f.first);
        if ((found != progress.flags.end() && found->second) != f.second) return u8"フラグ条件: " + f.first;
    }
    for (const auto& id : event.requiresCompleted)
    {
        auto found = progress.events.find(id);
        if (found == progress.events.end() || !found->second.completed) return u8"未完了の前提イベント: " + id;
    }
    auto it = progress.events.find(event.id);
    if (it == progress.events.end() || !it->second.completed) return {};
    const auto& r = it->second;
    if (event.repeat == "once")
    {
        const bool later = time - r.lastCompleted > event.recentSeconds;
        if ((later && !event.revisitLater.text.empty() ? event.revisitLater : event.revisit).text.empty()) return u8"一度きり・完了済み";
        if (time - r.lastPlayed < event.revisitCooldown) return u8"再訪会話の待ち時間中";
    }
    else if (time - r.lastPlayed < (event.repeat == "cooldown" ? event.cooldown : 1.0)) return u8"再実行の待ち時間中";
    return {};
}

bool Dialogue::EventPlayer::start(const Event& event, Progress& progress, double time, bool preview)
{
    std::string error;
    if (m_active || !number(time, 1e12) || !validate(event, error) || (!preview && !blocked(event, progress, time).empty())) return false;
    if (!preview && !progress.events.count(event.id) && progress.events.size() >= 128) return false;
    m_event = event; m_preview = preview; m_revisit = false; m_later = false;
    m_pendingFlags.clear(); m_turns.clear(); m_question = u8"話しかける";
    auto found = progress.events.find(event.id);
    if (!preview && found != progress.events.end() && found->second.completed && event.repeat == "once")
    {
        m_revisit = true; m_later = time - found->second.lastCompleted > event.recentSeconds && !event.revisitLater.text.empty();
    }
    if (!preview)
    {
        auto& r = progress.events[event.id];
        r.started = std::min(1000000u, r.started + 1); r.lastPlayed = std::max(time, r.lastCompleted);
    }
    m_node = event.entry; m_active = true;
    return true;
}

const Dialogue::Node* Dialogue::EventPlayer::node() const
{
    return !m_active ? nullptr : m_revisit ? (m_later ? &m_event.revisitLater : &m_event.revisit) : m_event.find(m_node);
}

bool Dialogue::EventPlayer::advance(Progress& progress, double time, int choice)
{
    const auto* n = node();
    if (!n || !number(time, 1e12)) return false;
    std::string next = n->next;
    if (!n->choices.empty())
    {
        if (choice < 0 || static_cast<size_t>(choice) >= n->choices.size()) return false;
        const auto& c = n->choices[choice];
        next = c.next;
        for (const auto& f : c.flags) m_pendingFlags[f.first] = f.second;
        m_turns.emplace_back(m_question, n->text); m_question = c.text;
    }
    else
    {
        if (choice != -1) return false;
        m_turns.emplace_back(m_question, n->text); m_question = u8"続きを聞く";
    }
    if (next.empty())
    {
        if (!m_preview && !m_revisit)
        {
            auto candidate = progress;
            for (const auto& f : m_event.finishFlags) candidate.flags[f.first] = f.second;
            for (const auto& f : m_pendingFlags) candidate.flags[f.first] = f.second;
            if (candidate.flags.size() > 128) { m_turns.pop_back(); return false; }
            auto& r = candidate.events[m_event.id]; r.completed = std::min(r.started, r.completed + 1);
            r.lastCompleted = r.lastPlayed = std::max(time, r.lastPlayed);
            progress = std::move(candidate);
        }
        m_active = false;
    }
    else m_node = next;
    return true;
}

void Dialogue::EventPlayer::cancel() { m_active = false; m_pendingFlags.clear(); m_turns.clear(); }
void Dialogue::EventPlayer::resetRecord(Progress& progress, const std::string& id) { if (!m_active) progress.events.erase(id); }
