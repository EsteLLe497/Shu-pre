#include "ai/speech/SpeechSession.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    unsigned int u32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<unsigned int>(p[3]) << 24); }
    unsigned short u16(const unsigned char* p) { return static_cast<unsigned short>(p[0] | (p[1] << 8)); }
}

float Speech::Wave::duration() const
{
    return rate && channels && bits ? static_cast<float>(data.size()) / (rate * channels * (bits / 8)) : 0;
}

bool Speech::parseWave(const std::vector<unsigned char>& bytes, Wave& output, bool widePcm)
{
    if (bytes.size() < 44 || bytes.size() > 32 * 1024 * 1024 || memcmp(bytes.data(), "RIFF", 4) || memcmp(bytes.data() + 8, "WAVE", 4)) return false;
    const size_t end = static_cast<size_t>(u32(bytes.data() + 4)) + 8;
    if (end > bytes.size() || end < 12) return false;
    Wave wave; bool fmt = false, data = false;
    for (size_t pos = 12; pos + 8 <= end;)
    {
        const size_t size = u32(bytes.data() + pos + 4), start = pos + 8;
        if (size > end - start) return false;
        const auto* p = bytes.data() + start;
        if (!memcmp(bytes.data() + pos, "fmt ", 4))
        {
            if (fmt || size < 16) return false;
            wave.format = u16(p); wave.channels = u16(p + 2); wave.rate = u32(p + 4); wave.bits = u16(p + 14);
            if (wave.format == 0xfffe)
            {
                const unsigned char tail[] = { 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71 };
                if (size < 40 || u16(p + 16) != 22 || memcmp(p + 26, tail, sizeof(tail))) return false;
                wave.format = u16(p + 24);
            }
            if ((wave.format != 1 && wave.format != 3) || wave.channels < 1 || wave.channels > 2 || wave.rate < 8000 || wave.rate > 192000
                || (wave.format == 1 && wave.bits != 16 && !(widePcm && (wave.bits == 8 || wave.bits == 24 || wave.bits == 32))) || (wave.format == 3 && wave.bits != 32)
                || u16(p + 12) != wave.channels * wave.bits / 8 || u32(p + 8) != wave.rate * wave.channels * wave.bits / 8) return false;
            fmt = true;
        }
        if (!memcmp(bytes.data() + pos, "data", 4))
        {
            if (data || !size) return false;
            wave.data.assign(p, p + size); data = true;
        }
        pos = start + size + (size & 1);
    }
    if (!fmt || !data || wave.data.size() % (wave.channels * wave.bits / 8) || wave.duration() > 180) return false;
    if (wave.format == 3) for (size_t i = 0; i < wave.data.size(); i += 4)
    {
        float sample; memcpy(&sample, wave.data.data() + i, 4); if (!std::isfinite(sample)) return false;
    }
    output = std::move(wave); return true;
}
