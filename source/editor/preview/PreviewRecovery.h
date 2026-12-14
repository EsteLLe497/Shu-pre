#pragma once
#include "editor/preview/PreviewBackup.h"
#include <functional>
#include <string>
#include <vector>

struct PreviewControls;
struct PreviewTimeline;

class PreviewRecovery
{
    struct Entry
    {
        std::string path;
        std::string date;
        std::string label;
        bool voice;
        bool pending;
        unsigned long long stamp;
    };

    std::string session;
    void* lock = nullptr;
    PreviewBackup actionTimer, voiceTimer;
    std::vector<Entry> entries;
    std::string status;
    bool initialized = false;
    bool attempted = false;

    bool start();
    bool scan();
    bool save(bool voice, const PreviewTimeline& timeline, const PreviewControls& controls,
              const std::vector<std::string>& morphs);
    void archive(bool voice);
    void draw(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs,
              const std::function<bool(const std::string&)>& selectMotion);
public:
    void update(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs,
                const std::function<bool(const std::string&)>& selectMotion);
    void close(const PreviewTimeline& timeline, const PreviewControls& controls, const std::vector<std::string>& morphs);
};
