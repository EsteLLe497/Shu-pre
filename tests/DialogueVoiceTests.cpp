#include "ai/speech/DialogueVoice.h"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <cmath>

namespace fs = std::filesystem;

void sample(const fs::path& file, int bits, int channels, bool floating = false)
{
    std::ofstream f(file, std::ios::binary);
    auto put = [&](int n, int count) { f.write(reinterpret_cast<const char*>(&n), count); };
    const int stride = bits / 8 * channels;
    f << "RIFF"; put(36 + 800 * stride, 4); f << "WAVEfmt ";
    put(16, 4); put(floating ? 3 : 1, 2); put(channels, 2); put(8000, 4); put(8000 * stride, 4);
    put(stride, 2); put(bits, 2); f << "data"; put(800 * stride, 4);
    for (int i = 0; i < 800 * channels; ++i)
        if (floating) { float v = 0.5f; f.write(reinterpret_cast<const char*>(&v), 4); }
        else put(bits == 8 ? 192 : 1 << (bits - 2), bits / 8);
}

int main()
{
    const auto temp = fs::absolute(".codex-build") / ("voice-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(temp);
    fs::current_path(temp);
    using namespace DialogueVoice;
    const auto path = fs::u8path(u8"テスト 声.wav");
    std::string name, status, original;
    for (int bits : { 8, 16, 24, 32, -32 })
    {
        sample(path, std::abs(bits), bits == 16 ? 1 : 2, bits < 0);
        assert(importFile(path, name, status));
        assert(name != original);
        original = name;
        assert(importFile(path, name, status) && original == name);
        Clip clip;
        assert(load(name, clip, status));
        assert(clip.wave.channels == 1 && clip.wave.bits == 16 && clip.wave.data.size() == 1600);
        assert(std::abs(clip.wave.duration() - 0.1f) < 0.001f && clip.wave.data[1] >= 63 && clip.wave.data[1] <= 64);
        const auto a = draftSlot("norika", "event", "hello");
        const auto b = draftSlot("norika", "event", "@recent");
        std::string data;
        assert(saveDraft(name, a, clip.fingerprint, "GM31K1_0_1"));
        assert(saveDraft(name, b, clip.fingerprint, "GM31K1_0_2"));
        assert(readDraft(name, a, clip.fingerprint, data) && data == "GM31K1_0_1");
        assert(readDraft(name, b, clip.fingerprint, data) && data == "GM31K1_0_2");
        assert(!readDraft(name, b, clip.fingerprint+1, data));
        assert(!readDraft(name, draftSlot("norika","other","hello"), clip.fingerprint, data));
        assert(!saveDraft(name, "../", clip.fingerprint, "bad"));
        clip.track.overrides[0] = TitleLipSync::o;
        assert(save(name, clip.fingerprint, clip.track, 0.5f));
        Clip restored;
        assert(load(name, restored, status));
        assert(std::abs(restored.track.sample(0.005f, restored.strength)[4] - 0.425f) < 0.001f);
        assert(restored.track.sample(1, 1)[4] == 0);
        assert(save(name, clip.fingerprint + 1, clip.track, 1));
        assert(load(name, restored, status) && restored.track.overrides[0] == TitleLipSync::automatic);
        std::ofstream(fs::u8path("asset/Audio/Voice/Dialogue/" + name + ".lip")) << "bad";
        assert(load(name, restored, status) && restored.track.overrides[0] == TitleLipSync::automatic);
    }
    Clip clip;
    assert(list().size() == 5);
    assert(!validName("COM1.wav") && !validName("nul.wav") && validName("normal.wav"));
    assert(!load("../escape.wav", clip, status) && !load("missing.wav", clip, status));
    std::ofstream(path) << "invalid";
    assert(!importFile(path, name, status) && name == original);
    std::cout << "Dialogue WAV import, mono conversion, cache, corrections and invalid input passed.\n";
}
