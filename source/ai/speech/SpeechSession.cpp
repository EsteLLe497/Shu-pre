#include "ai/speech/SpeechSession.h"
#define NOMINMAX
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Filters.h>
#include <winrt/Windows.Web.Http.Headers.h>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#pragma comment(lib, "windowsapp.lib")

namespace
{
    using namespace winrt::Windows::Data::Json;
    using Deadline = std::chrono::steady_clock::time_point;
    template<class T> auto await(const T& op, const std::atomic_bool& cancel, Deadline deadline)
    {
        while (op.Status() == winrt::Windows::Foundation::AsyncStatus::Started)
        {
            if (cancel || std::chrono::steady_clock::now() >= deadline) { op.Cancel(); throw std::runtime_error("音声合成を中止、またはタイムアウトしました。"); }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (cancel || std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("音声合成を中止、またはタイムアウトしました。");
        return op.GetResults();
    }
    std::string escape(const std::string& text)
    {
        const char* hex = "0123456789ABCDEF"; std::string result;
        for (unsigned char c : text)
        { if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') result += c;
          else { result += '%'; result += hex[c >> 4]; result += hex[c & 15]; } }
        return result;
    }
    std::vector<unsigned char> request(unsigned int port, const std::string& path, const std::string& body, bool get, size_t maximum, const std::atomic_bool& cancel, Deadline deadline)
    {
        using namespace winrt::Windows::Web::Http;
        using namespace winrt::Windows::Web::Http::Filters;
        using namespace winrt::Windows::Storage::Streams;
        HttpBaseProtocolFilter filter; filter.AllowAutoRedirect(false); filter.UseProxy(false); filter.AllowUI(false);
        HttpClient client(filter);
        try
        {
            HttpRequestMessage req(get ? HttpMethod::Get() : HttpMethod::Post(), winrt::Windows::Foundation::Uri(winrt::to_hstring("http://127.0.0.1:" + std::to_string(port) + path)));
            if (!get && !body.empty()) req.Content(HttpStringContent(winrt::to_hstring(body), UnicodeEncoding::Utf8, L"application/json"));
            auto response = await(client.SendRequestAsync(req, HttpCompletionOption::ResponseHeadersRead), cancel, deadline);
            if (static_cast<unsigned int>(response.StatusCode()) != 200) throw std::runtime_error("AivisSpeech HTTP " + std::to_string(static_cast<unsigned int>(response.StatusCode())));
            auto length = response.Content().Headers().ContentLength();
            if (length && length.Value() > maximum) throw std::runtime_error("音声応答が大きすぎます。");
            auto stream = await(response.Content().ReadAsInputStreamAsync(), cancel, deadline);
            std::vector<unsigned char> bytes;
            while (true)
            {
                auto chunk = await(stream.ReadAsync(Buffer(8192), 8192, InputStreamOptions::Partial), cancel, deadline);
                if (!chunk.Length()) break;
                if (bytes.size() + chunk.Length() > maximum) throw std::runtime_error("音声応答が大きすぎます。");
                const size_t old = bytes.size(); bytes.resize(old + chunk.Length());
                DataReader::FromBuffer(chunk).ReadBytes(winrt::array_view<unsigned char>(bytes.data() + old, bytes.data() + bytes.size()));
            }
            client.Close(); return bytes;
        }
        catch (...) { client.Close(); throw; }
    }
    bool integer(double v, double maximum) { return std::isfinite(v) && v >= 0 && v <= maximum && std::floor(v) == v; }
}

bool Speech::Config::valid() const { return port > 0 && port <= 65535 && timeoutSeconds >= 5 && timeoutSeconds <= 120 && std::isfinite(speed) && speed >= 0.5f && speed <= 2 && std::isfinite(volume) && volume >= 0 && volume <= 1; }

Speech::Result Speech::generate(const Request& r, const std::atomic_bool& cancelled)
{
    Result result; result.list = r.list;
    try
    {
        if (!r.config.valid() || (!r.list && (r.text.empty() || r.text.size() > 960))) throw std::runtime_error("音声設定・台詞が不正です。");
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(r.config.timeoutSeconds);
        if (r.list)
        {
            auto bytes = request(r.config.port, "/speakers", "", true, 1024 * 1024, cancelled, deadline);
            auto list = JsonArray::Parse(winrt::to_hstring(std::string(bytes.begin(), bytes.end())));
            for (const auto& value : list)
            {
                auto speaker = value.GetObject(); auto name = winrt::to_string(speaker.GetNamedString(L"name"));
                for (const auto& style : speaker.GetNamedArray(L"styles"))
                {
                    auto s = style.GetObject(); const auto id = s.GetNamedNumber(L"id");
                    if (!integer(id, 4294967295.0) || result.voices.size() >= 1024) throw std::runtime_error("話者一覧が不正です。");
                    result.voices.push_back({ name + " / " + winrt::to_string(s.GetNamedString(L"name")), static_cast<unsigned int>(id) });
                }
            }
            result.status = u8"話者一覧を取得しました。";
        }
        else
        {
            const auto id = std::to_string(r.config.style);
            auto bytes = request(r.config.port, "/audio_query?text=" + escape(r.text) + "&speaker=" + id, "", false, 512 * 1024, cancelled, deadline);
            auto query = JsonObject::Parse(winrt::to_hstring(std::string(bytes.begin(), bytes.end())));
            query.SetNamedValue(L"speedScale", JsonValue::CreateNumberValue(r.config.speed));
            auto wav = request(r.config.port, "/synthesis?speaker=" + id, winrt::to_string(query.Stringify()), false, 32 * 1024 * 1024, cancelled, deadline);
            if (!parseWave(wav, result.wave)) throw std::runtime_error("対応していない、または壊れたWAVです。");
            result.status = u8"音声合成完了";
        }
        result.success = true;
    }
    catch (const std::exception& e) { result.status = e.what(); }
    catch (...) { result.status = u8"AivisSpeechに接続できません。起動・ポート・話者IDを確認してください。"; }
    return result;
}

bool Speech::loadConfig(const std::string& path, Config& output, std::string& error)
{
    try
    {
        if (!std::filesystem::exists(std::filesystem::u8path(path))) { output = {}; error = u8"音声設定なし（字幕のみ）"; return true; }
        std::ifstream f(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
        if (!f || f.tellg() <= 0 || f.tellg() > 4096) throw std::runtime_error("音声設定ファイルのサイズが不正です。");
        std::string bytes(static_cast<size_t>(f.tellg()), '\0'); f.seekg(0); f.read(bytes.data(), bytes.size());
        if (bytes.compare(0,3,"\xef\xbb\xbf") == 0) bytes.erase(0,3);
        auto o = JsonObject::Parse(winrt::to_hstring(bytes)); Config c;
        if (o.GetNamedNumber(L"version") != 1) throw std::runtime_error("音声設定のバージョンが不正です。");
        double port = o.GetNamedNumber(L"port"), style = o.GetNamedNumber(L"style_id"), timeout = o.GetNamedNumber(L"timeout_seconds",90);
        if (!integer(port,65535) || !integer(style,4294967295.0) || !integer(timeout,120)) throw std::runtime_error("ポート・話者ID・待ち時間が不正です。");
        c.port = static_cast<unsigned int>(port); c.style = static_cast<unsigned int>(style); c.timeoutSeconds = static_cast<unsigned int>(timeout);
        c.enabled = o.GetNamedBoolean(L"enabled"); c.speed = static_cast<float>(o.GetNamedNumber(L"speed",1)); c.volume = static_cast<float>(o.GetNamedNumber(L"volume",0.8));
        if (!c.valid()) throw std::runtime_error("音声設定の値が範囲外です。");
        output = c; error.clear(); return true;
    }
    catch (const std::exception& e) { error = e.what(); }
    catch (...) { error = u8"音声設定JSONが不正です。"; }
    return false;
}

bool Speech::saveConfig(const std::string& path, const Config& c, std::string& error)
{
    if (!c.valid()) { error = u8"音声設定が不正です。"; return false; }
    wchar_t temporary[MAX_PATH]{};
    try
    {
        auto target = std::filesystem::u8path(path);
        if (!GetTempFileNameW(target.parent_path().c_str(), L"tts", 0, temporary)) throw std::runtime_error("音声設定の保存先を確認してください。");
        JsonObject o;
        for (const auto& value : std::vector<std::pair<const wchar_t*,double>>{{L"version",1},{L"port",c.port},{L"style_id",c.style},{L"speed",c.speed},{L"volume",c.volume},{L"timeout_seconds",c.timeoutSeconds}}) o.SetNamedValue(value.first, JsonValue::CreateNumberValue(value.second));
        o.SetNamedValue(L"enabled", JsonValue::CreateBooleanValue(c.enabled));
        std::ofstream f(temporary, std::ios::binary); auto bytes = winrt::to_string(o.Stringify()); f.write(bytes.data(),bytes.size()); f.close();
        if (!f || !MoveFileExW(temporary,target.c_str(),MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("音声設定を保存できません。");
        error.clear(); return true;
    }
    catch (const std::exception& e) { error = e.what(); }
    catch (...) { error = u8"音声設定を保存できません。"; }
    if (*temporary) DeleteFileW(temporary); return false;
}

Speech::Session::Session(Generator generator) : m_generate(generator ? std::move(generator) : Generator(generate)), m_worker(&Session::run,this) {}
Speech::Session::~Session()
{
    { std::lock_guard<std::mutex> lock(m_mutex); m_stop = true; if (m_cancel) *m_cancel = true; }
    m_wake.notify_one(); m_worker.join();
}
void Speech::Session::submit(Request request)
{
    { std::lock_guard<std::mutex> lock(m_mutex); if (m_cancel) *m_cancel = true; ++m_generation; m_request = std::move(request); m_queued = true; m_ready = false; }
    m_wake.notify_one();
}
void Speech::Session::cancel() { std::lock_guard<std::mutex> lock(m_mutex); if (m_cancel) *m_cancel = true; ++m_generation; m_queued = m_ready = false; }
bool Speech::Session::poll(Result& result) { std::lock_guard<std::mutex> lock(m_mutex); if (!m_ready) return false; result = std::move(m_result); m_ready = false; return true; }
void Speech::Session::run()
{
    bool apartment = false; try { winrt::init_apartment(winrt::apartment_type::multi_threaded); apartment = true; } catch (...) {}
    while (true)
    {
        Request request; uint64_t generation; std::shared_ptr<std::atomic_bool> cancelled;
        { std::unique_lock<std::mutex> lock(m_mutex); m_wake.wait(lock,[&]{return m_stop || m_queued;}); if (m_stop) break;
          request = std::move(m_request); generation = m_generation; m_queued = false; cancelled = m_cancel = std::make_shared<std::atomic_bool>(false); }
        Result result; try { result = m_generate(request,*cancelled); } catch (...) { result.status = u8"音声合成に失敗しました。"; }
        { std::lock_guard<std::mutex> lock(m_mutex); if (!m_stop && generation == m_generation) { m_result = std::move(result); m_ready = true; } }
    }
    if (apartment) winrt::uninit_apartment();
}
