#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace Speech
{
    struct Config
    {
        bool enabled = false;
        unsigned int port = 10101, style = 0, timeoutSeconds = 90;
        float speed = 1, volume = 0.8f;
        bool valid() const;
    };
    struct Wave
    {
        unsigned int rate = 0;
        unsigned short channels = 0, bits = 0, format = 0;
        std::vector<unsigned char> data;
        float duration() const;
    };
    bool parseWave(const std::vector<unsigned char>& bytes, Wave& output, bool widePcm = false);
    struct Voice { std::string name; unsigned int id = 0; };
    struct Request { Config config; std::string text; bool list = false; };
    struct Result
    {
        bool success = false, list = false;
        std::string status;
        Wave wave;
        std::vector<Voice> voices;
    };
    Result generate(const Request& request, const std::atomic_bool& cancelled);
    bool loadConfig(const std::string& path, Config& output, std::string& error);
    bool saveConfig(const std::string& path, const Config& config, std::string& error);

    // Worker owns only value snapshots. Cancel invalidates queued and ready results.
    class Session
    {
    public:
        using Generator = std::function<Result(const Request&, const std::atomic_bool&)>;
        explicit Session(Generator generator = {});
        ~Session();
        void submit(Request request);
        void cancel();
        bool poll(Result& result);
    private:
        void run();
        Generator m_generate;
        std::mutex m_mutex;
        std::condition_variable m_wake;
        bool m_stop = false, m_queued = false, m_ready = false;
        uint64_t m_generation = 0;
        Request m_request;
        Result m_result;
        std::shared_ptr<std::atomic_bool> m_cancel;
        std::thread m_worker;
    };
}
