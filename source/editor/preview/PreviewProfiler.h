#pragma once
#include "graphics/animation/PoseMetrics.h"
#include <array>
#include <chrono>
#include <d3d11.h>
#include <wrl/client.h>

class PreviewProfiler
{
    using Clock = std::chrono::steady_clock;
    using Query = Microsoft::WRL::ComPtr<ID3D11Query>;
    struct Sample
    {
        unsigned long long frame = 0;
        float interval = 0, cpu = 0, ui = 0, backup = 0, performance = 0, pose = 0, draw = 0;
        float gpu = -1;
        PoseMetrics detail;
    };
    struct Slot
    {
        Query disjoint, begin, end;
        unsigned long long frame = 0;
    };
    static constexpr int limit = 240;
    std::array<Sample, limit> samples{};
    std::array<Slot, 6> slots{};
    Slot* recording = nullptr;
    Clock::time_point start{}, last{};
    Sample current;
    int count = 0;
    bool active = false, paused = false;
    bool available = false, initialized = false;
    const char* message = nullptr;

    bool initQueries();
    void collect(Slot& slot);
    bool exportCsv(const char* path) const;
    int benchmarkFrame = 0;
    void advanceBenchmark();
    float elapsed();

public:
    bool benchmarking() const { return benchmarkFrame > 0; }
    void startBenchmark() { benchmarkFrame = 1; }
    float benchmarkTime() const;
    PoseMetrics* poseMetrics() { return active ? &current.detail : nullptr; }
    void beginFrame(bool visible);
    void finishUi();
    void finishBackup();
    void beginPerformance() { if (active) last = Clock::now(); }
    void finishPerformance();
    void finishPose();
    void finishModel();
    void endFrame(bool& visible);
};
