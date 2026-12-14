#pragma once
#include "ai/speech/SpeechSession.h"
#include "title/TitleLipSync.h"
#include <filesystem>

namespace DialogueVoice
{
    // Event JSON stores only the file name inside the voice library.
    inline bool validName(const std::string& name)
    {
        if (name.size() < 5 || name.size() > 160 || name.compare(name.size()-4, 4, ".wav") != 0
            || name.front() == '.' || name.front() == ' ' || name.find_first_of("\\/:*?\"<>|") != std::string::npos)
            return false;
        for (unsigned char c : name) if (c < 32 || c == 127) return false;
        auto device = name.substr(0, name.find_first_of(" ."));
        for (char& c : device) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (device == "CON" || device == "PRN" || device == "AUX" || device == "NUL"
            || (device.size() == 4 && (device.compare(0, 3, "COM") == 0 || device.compare(0, 3, "LPT") == 0)
                && device[3] >= '0' && device[3] <= '9')) return false;
        return true;
    }

    struct Clip
    {
        Speech::Wave wave;
        TitleLipSync track;
        uint64_t fingerprint = 0;
        float strength = 1;
    };

    std::vector<std::string> list();
    bool importFile(const std::filesystem::path& source, std::string& name, std::string& status);
    bool browse(std::string& name, std::string& status);
    bool load(const std::string& name, Clip& clip, std::string& status);
    bool save(const std::string& name, uint64_t fingerprint, const TitleLipSync& track, float strength);
    std::string draftSlot(const std::string& profile, const std::string& event, const std::string& line);
    bool saveDraft(const std::string& name, const std::string& slot, uint64_t fingerprint, const std::string& keys);
    bool readDraft(const std::string& name, const std::string& slot, uint64_t fingerprint, std::string& keys);
    bool openPreview(const std::string& name, const std::string& keys, const std::string& slot);
    std::string previewArgument(std::string& keys, std::string& slot);
}
