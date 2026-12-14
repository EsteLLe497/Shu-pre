#include "ai/speech/DialogueVoice.h"
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>

#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "shell32.lib")

namespace fs = std::filesystem;
namespace
{
    const fs::path folder = L"asset/Audio/Voice/Dialogue";
    fs::path lipPath(const std::string& name) { return folder / fs::u8path(name + ".lip"); }

    bool readWave(const fs::path& path, Speech::Wave& wave, uint64_t& id)
    {
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        const auto size = input.tellg();
        if (size < 44 || size > 32 * 1024 * 1024) return false;
        std::vector<unsigned char> bytes(static_cast<size_t>(size));
        if (!input.seekg(0).read(reinterpret_cast<char*>(bytes.data()), bytes.size())
            || !Speech::parseWave(bytes, wave, true)
            || wave.data.size() / (wave.channels * (wave.bits / 8)) > 16 * 1024 * 1024) return false;
        id = 14695981039346656037ull;
        for (auto b : bytes) id = (id ^ b) * 1099511628211ull;
        return true;
    }

    // リップシンク解析とゲーム内のモノラル再生に同じPCMを使用する。
    void mono16(Speech::Wave& wave)
    {
        if (wave.channels == 1 && wave.bits == 16) return;
        const size_t step = wave.bits / 8;
        std::vector<unsigned char> pcm;
        pcm.reserve(wave.data.size() * 2 / (step * wave.channels));
        for (size_t offset = 0; offset < wave.data.size();)
        {
            int sum = 0;
            for (int c = 0; c < wave.channels; ++c, offset += step)
            {
                const auto* sample = wave.data.data() + offset;
                if (wave.format == 3)
                {
                    float value;
                    memcpy(&value, sample, sizeof(value));
                    sum += static_cast<int>(std::clamp(value, -1.0f, 1.0f) * 32767);
                }
                else if (step == 1) sum += (int(sample[0]) - 128) * 256;
                else
                {
                    int16_t value;
                    memcpy(&value, sample + step - 2, sizeof(value));
                    sum += value;
                }
            }
            const auto value = static_cast<uint16_t>(sum / wave.channels);
            pcm.push_back(static_cast<unsigned char>(value));
            pcm.push_back(static_cast<unsigned char>(value >> 8));
        }
        wave.data.swap(pcm);
        wave.format = 1; wave.channels = 1; wave.bits = 16;
    }
}

std::vector<std::string> DialogueVoice::list()
{
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
    {
        const auto name = it->path().filename().u8string();
        if (validName(name) && it->is_regular_file(ec) && !it->is_symlink(ec)) names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    return names;
}

bool DialogueVoice::save(const std::string& name, uint64_t fingerprint, const TitleLipSync& track, float strength)
{
    if (!validName(name) || !(strength >= 0 && strength <= 2) || track.duration <= 0) return false;
    const auto target = lipPath(name);
    auto temp = target;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(temp);
    out.imbue(std::locale::classic());
    out << "dialogueLip 1 " << fingerprint << ' ' << std::setprecision(std::numeric_limits<float>::max_digits10)
        << strength << '\n';
    track.writeFrames(out);
    out.close();
    // 会話側が補正ファイルを読み込んでいる間だけ、置き換えを少し待つ。
    for (int attempt = 0; !out.fail() && attempt < 5; ++attempt)
    {
        if (MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        const auto error = GetLastError();
        if (error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) break;
        Sleep(10);
    }
    DeleteFileW(temp.c_str());
    return false;
}

bool DialogueVoice::load(const std::string& name, Clip& clip, std::string& status)
{
    Clip next;
    std::error_code ec;
    if (!validName(name) || fs::is_symlink(folder / fs::u8path(name), ec)
        || !readWave(folder / fs::u8path(name), next.wave, next.fingerprint))
    {
        status = u8"WAVを読み込めません。形式とファイルの場所を確認してください。";
        return false;
    }
    mono16(next.wave);
    std::ifstream in(lipPath(name));
    in.imbue(std::locale::classic());
    std::string tag;
    int version;
    uint64_t id;
    if ((in >> tag >> version >> id >> next.strength) && tag == "dialogueLip" && version == 1
        && id == next.fingerprint && next.strength >= 0 && next.strength <= 2
        && next.track.readFrames(in, next.wave.duration()))
        status = u8"WAVと口形を読み込みました。";
    else
    {
        next.strength = 1;
        next.track.analyze(next.wave.data, next.wave.rate);
        status = in.is_open() ? u8"補正が音声と一致しないため、自動解析を使用します。" : u8"WAVを自動解析しました。";
    }
    clip = std::move(next);
    return true;
}

bool DialogueVoice::importFile(const fs::path& source, std::string& name, std::string& status)
{
    Speech::Wave wave;
    uint64_t id;
    if (!readWave(source, wave, id))
    {
        status = u8"非対応のWAVです。PCM 8/16/24/32bit または float32、1/2ch、8～192kHz、180秒・32MiB以内です。";
        return false;
    }
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec) { status = u8"音声フォルダーを作成できません。"; return false; }
    auto stem = source.stem().u8string();
    if (stem.size() > 120 || !validName(stem + ".wav")) stem = "voice";
    for (int i = 0; i < 1000; ++i)
    {
        const auto candidate = stem + (i ? "_" + std::to_string(i + 1) : "") + ".wav";
        const auto destination = folder / fs::u8path(candidate);
        if (fs::exists(destination, ec))
        {
            Speech::Wave existing;
            uint64_t other;
            if (fs::is_symlink(destination, ec) || !readWave(destination, existing, other) || other != id) continue;
        }
        else if (!fs::copy_file(source, destination, fs::copy_options::none, ec)) break;
        name = candidate;
        status = u8"固定会話用に登録しました。";
        if (!fs::exists(lipPath(name), ec))
        {
            mono16(wave);
            TitleLipSync track;
            track.analyze(wave.data, wave.rate);
            if (!save(name, id, track, 1)) status = u8"WAVを登録しました。口形は未保存です。";
        }
        return true;
    }
    status = u8"WAVをコピーできません。";
    return false;
}

bool DialogueVoice::browse(std::string& name, std::string& status)
{
    wchar_t path[32768]{};
    OPENFILENAMEW dialog{ sizeof(dialog) };
    dialog.hwndOwner = GetActiveWindow();
    dialog.lpstrFile = path;
    dialog.nMaxFile = ARRAYSIZE(path);
    dialog.lpstrFilter = L"WAV (*.wav)\0*.wav\0";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    return GetOpenFileNameW(&dialog) && importFile(path, name, status);
}

namespace
{
    bool validSlot(const std::string& slot)
    {
        return slot.size() <= 20 && slot.find_first_not_of("0123456789") == std::string::npos;
    }

    fs::path draftPath(const std::string& name, const std::string& slot)
    {
        return folder / fs::u8path(name + (slot.empty() ? "" : "." + slot) + ".keys");
    }
}

std::string DialogueVoice::draftSlot(const std::string& profile, const std::string& event, const std::string& line)
{
    uint64_t hash = 14695981039346656037ull;
    for (auto part : { &profile, &event, &line })
    {
        for (unsigned char c : *part) hash = (hash ^ c) * 1099511628211ull;
        hash *= 1099511628211ull;
    }
    return std::to_string(hash);
}

bool DialogueVoice::saveDraft(const std::string& name, const std::string& slot, uint64_t fingerprint, const std::string& keys)
{
    if (!validName(name) || !validSlot(slot) || keys.empty() || keys.size() > 4096) return false;
    const auto file = draftPath(name, slot);
    auto temp = file;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(temp);
    out << fingerprint << ' ' << keys << '\n';
    out.close();
    if (!out.fail() && MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp.c_str());
    return false;
}

bool DialogueVoice::readDraft(const std::string& name, const std::string& slot, uint64_t fingerprint, std::string& keys)
{
    if (!validName(name) || !validSlot(slot)) return false;
    std::ifstream input(draftPath(name, slot));
    uint64_t id;
    std::string data;
    if (!(input >> id) || id != fingerprint || !(input >> std::setw(4097) >> data)
        || data.size() > 4096 || !(input >> std::ws).eof()) return false;
    keys = std::move(data);
    return true;
}

bool DialogueVoice::openPreview(const std::string& name, const std::string& keys, const std::string& slot)
{
    if (!validName(name)) return false;
    wchar_t exe[MAX_PATH]{};
    const auto length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    if (!validSlot(slot) || slot.empty() || keys.size() > 4096 || keys.find_first_not_of("GMK_0123456789") != std::string::npos) return false;
    const auto args = L"--preview --voice \"" + fs::u8path(name).wstring() + L"\" --keys " + std::wstring(keys.begin(), keys.end())
        + L" --slot " + std::wstring(slot.begin(), slot.end());
    return reinterpret_cast<INT_PTR>(ShellExecuteW(GetActiveWindow(), L"open", exe, args.c_str(), nullptr, SW_SHOWNORMAL)) > 32;
}

std::string DialogueVoice::previewArgument(std::string& keys, std::string& slot)
{
    int count = 0;
    auto args = CommandLineToArgvW(GetCommandLineW(), &count);
    std::string name;
    if (!args) return name;
    for (int i = 1; i + 1 < count; ++i)
        if (wcscmp(args[i], L"--voice") == 0) name = fs::path(args[i+1]).u8string();
        else if (wcscmp(args[i], L"--keys") == 0) keys = fs::path(args[i+1]).u8string();
        else if (wcscmp(args[i], L"--slot") == 0) slot = fs::path(args[i+1]).u8string();
    LocalFree(args);
    if (!validSlot(slot)) slot.clear();
    return validName(name) ? name : "";
}
