#include "framework/main.h"
#include "editor/preview/PreviewRecovery.h"
#include "editor/preview/PreviewPanel.h"
#include "editor/preview/timeline/TimelineActions.h"
#include "graphics/animation/ActionFile.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace
{
    constexpr const char* directory = ".preview-local";
    constexpr size_t maxBytes = 1024 * 1024;

    std::string prefix(const std::string& session, bool voice)
    {
        return session + (voice ? ".voice" : ".action");
    }

    // 最新版を置き換える直前まで、読み込み可能なファイルを残す。
    bool publish(const std::string& base, const std::string& data)
    {
        if (data.empty() || data.size() > maxBytes)
            return false;
        const auto temp = base + ".tmp";
        const auto current = base + ".pending";
        const auto previous = base + ".previous";
        std::ofstream out(temp, std::ios::binary);
        out.write(data.data(), data.size());
        out.close();
        if (!out)
            return false;
        if (GetFileAttributesA(current.c_str()) != INVALID_FILE_ATTRIBUTES &&
            !CopyFileA(current.c_str(), previous.c_str(), FALSE))
            return false;
        return MoveFileExA(temp.c_str(), current.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    }

    bool readBackup(const std::string& path, std::string& data)
    {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (!in || in.tellg() <= 0 || in.tellg() > static_cast<std::streamoff>(maxBytes))
            return false;
        data.resize(static_cast<size_t>(in.tellg()));
        in.seekg(0);
        return static_cast<bool>(in.read(&data[0], data.size()));
    }

    std::string backupLabel(const std::string& path)
    {
        std::ifstream file(path, std::ios::binary);
        char header[2048]{};
        file.getline(header, sizeof(header));
        std::istringstream input(header);
        std::string tag, model, type, name;
        input >> tag >> std::quoted(model) >> type;
        if (type == "voice")
        {
            int item = -1;
            input >> item >> std::quoted(name);
            if (name.empty() && item >= 0 && item < TitleAudio::externalItem)
                return PreviewPerformance::audioLabel("ui:" + std::to_string(item));
        }
        else
            input >> std::quoted(name);
        return input && !name.empty() ? name : u8"名称なし";
    }

    std::string displayDate(FILETIME stamp)
    {
        FILETIME local{};
        SYSTEMTIME t{};
        FileTimeToLocalFileTime(&stamp, &local);
        FileTimeToSystemTime(&local, &t);
        char text[32];
        sprintf_s(text, "%04d/%02d/%02d %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        return text;
    }
}

bool PreviewRecovery::start()
{
    if (!CreateDirectoryA(directory, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        return false;
    FILETIME time{};
    GetSystemTimeAsFileTime(&time);
    session = std::string(directory) + "/" + std::to_string(time.dwHighDateTime) + "-" +
              std::to_string(time.dwLowDateTime) + "-" + std::to_string(GetCurrentProcessId());
    // 同時起動中のプレビューは復旧候補に含めない。異常終了時もOSがロックを解放する。
    lock = CreateFileA((session + ".lock").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                       FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    return lock != INVALID_HANDLE_VALUE;
}

bool PreviewRecovery::scan()
{
    entries.clear();
    WIN32_FIND_DATAA file{};
    HANDLE search = FindFirstFileA(".preview-local/*", &file);
    if (search == INVALID_HANDLE_VALUE)
        return false;
    bool interrupted = false;
    do
    {
        if (file.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
            continue;
        const std::string name = file.cFileName;
        const auto dot = name.find('.');
        if (dot == std::string::npos || dot == 0 || name.find_first_not_of("0123456789-") != dot)
            continue;
        const bool voice = name.compare(dot, 6, ".voice") == 0;
        if (!voice && name.compare(dot, 7, ".action") != 0)
            continue;
        const auto suffix = name.substr(dot + (voice ? 6 : 7));
        if (suffix != ".pending" && suffix != ".previous" && suffix != ".saved" && suffix != ".pending.saved")
            continue;
        const auto owner = std::string(directory) + "/" + name.substr(0, dot);
        const bool own = owner == session;
        if (!own && GetFileAttributesA((owner + ".lock").c_str()) != INVALID_FILE_ATTRIBUTES)
            continue;
        const bool pending = !own && suffix == ".pending";
        interrupted |= pending;
        const auto stamp = file.ftLastWriteTime;
        const auto path = std::string(directory) + "/" + name;
        entries.push_back({path, displayDate(stamp), backupLabel(path), voice, pending,
                           (static_cast<unsigned long long>(stamp.dwHighDateTime) << 32) | stamp.dwLowDateTime});
    } while (FindNextFileA(search, &file));
    FindClose(search);
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.stamp > b.stamp; });
    return interrupted;
}

void PreviewRecovery::archive(bool voice)
{
    const auto base = prefix(session, voice);
    MoveFileExA((base + ".pending").c_str(), (base + ".saved").c_str(), MOVEFILE_REPLACE_EXISTING);
}

bool PreviewRecovery::save(bool voice, const PreviewTimeline& timeline, const PreviewControls& controls,
                           const std::vector<std::string>& morphs)
{
    std::ostringstream out;
    out << "Preview1 " << std::quoted(controls.loadedCharacterPath) << ' ';
    if (voice)
        out << "voice " << controls.performance.voiceSnapshot();
    else
    {
        std::string json;
        if (!ActionFile::serialize(TimelineActions::captureAction(timeline, controls, morphs), json))
            return false;
        out << "action " << std::quoted(controls.actionName) << '\n' << json;
    }
    // 終了時に同じ内容で直前の世代を上書きしない。
    const auto base = prefix(session, voice);
    const auto data = out.str();
    std::string current;
    if (readBackup(base + ".pending", current) && current == data)
        return true;
    return publish(base, data);
}

void PreviewRecovery::draw(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs,
                           const std::function<bool(const std::string&)>& selectMotion)
{
    ImGui::SetNextWindowSize({550, 310}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(u8"自動保存・復旧", &controls.showRecovery))
    {
        if (ImGui::Button(u8"更新") || ImGui::IsWindowAppearing())
            scan();
        ImGui::SameLine();
        ImGui::TextDisabled(u8"編集後 2 秒 / 連続編集時 15 秒");
        if (!status.empty())
            ImGui::TextWrapped("%s", status.c_str());
        if (entries.empty())
            ImGui::TextDisabled(u8"復旧用コピーはありません。");

        for (const auto& entry : entries)
        {
            ImGui::PushID(entry.path.c_str());
            const bool dirty = entry.voice ? controls.performance.dirty() : controls.actions.changed();
            ImGui::BeginDisabled(dirty);
            const bool restore = ImGui::SmallButton(u8"復元");
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", dirty ? u8"現在の編集を先に保存してください" : u8"作業中のデータに読み込みます。確定は手動保存です");
            ImGui::SameLine();
            ImGui::Text("%s   %s   %s", entry.date.c_str(), entry.voice ? u8"口パク・演出" : u8"アクション",
                        entry.pending ? u8"前回未終了" : "");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", entry.path.c_str());
            if (entry.pending)
            {
                ImGui::SameLine();
                if (ImGui::SmallButton(u8"確認済みにする"))
                {
                    if (MoveFileA(entry.path.c_str(), (entry.path + ".saved").c_str()))
                        status = u8"確認済みにしました。";
                    ImGui::PopID();
                    scan();
                    break;
                }
            }
            ImGui::TextDisabled("    %s", entry.label.c_str());
            ImGui::Separator();
            ImGui::PopID();
            if (!restore)
                continue;

            std::string data, tag, model, type, name;
            if (!readBackup(entry.path, data))
            {
                status = u8"コピーを読み込めません。";
                break;
            }
            std::istringstream in(data);
            status = u8"データが破損しているか、形式が違います。";
            if (!(in >> tag >> std::quoted(model) >> type) || tag != "Preview1" || type != (entry.voice ? "voice" : "action"))
                break;
            if (model != controls.loadedCharacterPath)
            {
                status = u8"次のモデルを開いてください。 " + model;
                break;
            }
            if (entry.voice)
            {
                if (in.tellg() < 0 || !controls.performance.restoreVoiceSnapshot(data.substr(static_cast<size_t>(in.tellg()))))
                {
                    status = u8"同じ音声・台詞を開いてください。音声の変更やデータ破損時は復元できません。";
                    break;
                }
            }
            else
            {
                ActionSequence action;
                if (!(in >> std::quoted(name)) || name.size() >= sizeof(controls.actionName) || in.tellg() < 0 ||
                    !ActionFile::deserialize(data.substr(static_cast<size_t>(in.tellg())), action))
                    break;
                if (const char* error = TimelineActions::applyAction(action, timeline, controls, morphs, selectMotion))
                {
                    status = error;
                    break;
                }
                strcpy_s(controls.actionName, name.c_str());
                controls.actions.reset(true);
                controls.openMotionTab = true;
                controls.actionStatus.clear();
            }
            status = u8"復元しました。内容を確認して保存してください。";
            break;
        }
    }
    ImGui::End();
}

void PreviewRecovery::update(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs,
                             const std::function<bool(const std::string&)>& selectMotion)
{
    if (!attempted || (!initialized && controls.backupNow))
    {
        attempted = true;
        initialized = start();
        if (!initialized)
        {
            status = u8"自動保存を開始できません。保存先の権限を確認してください。";
            controls.showRecovery = true;
        }
        else if (scan())
        {
            status = u8"終了時に確定されなかったコピーがあります。";
            controls.showRecovery = true;
        }
    }

    const double now = ImGui::GetTime();
    bool failed = false, wrote = false;
    if (initialized)
    {
        for (bool voice : {false, true})
        {
            auto& timer = voice ? voiceTimer : actionTimer;
            const bool dirty = voice ? controls.performance.dirty() : controls.actions.changed();
            const auto revision = voice ? controls.performance.revision() : controls.actions.revision();
            if (!dirty && timer.tracking())
            {
                archive(voice);
                timer = {};
            }
            const bool due = dirty && timer.due(revision, now);
            const bool manual = controls.backupNow && (dirty || voice == controls.performance.lipActive);
            if (!due && !manual)
                continue;
            const bool success = save(voice, timeline, controls, morphs);
            timer.completed(success, now);
            if (success && !dirty)
                archive(voice);
            failed |= !success;
            wrote |= success;
        }
    }
    if (failed || wrote)
    {
        status = failed ? u8"復旧用コピーを保存できません。データと保存先を確認してください。"
                        : u8"復旧用コピーを保存しました。";
        if (failed || controls.backupNow)
        {
            controls.notice = status;
            controls.noticeUntil = now + 4;
        }
        if (controls.showRecovery)
            scan();
    }
    controls.backupNow = false;
    if (controls.showRecovery)
        draw(timeline, controls, morphs, selectMotion);
}

void PreviewRecovery::close(const PreviewTimeline& timeline, const PreviewControls& controls,
                            const std::vector<std::string>& morphs)
{
    if (!initialized)
        return;
    for (bool voice : {false, true})
    {
        const bool dirty = voice ? controls.performance.dirty() : controls.actions.changed();
        if (!dirty || save(voice, timeline, controls, morphs))
            archive(voice);
    }
    CloseHandle(lock);
    initialized = false;
}
