// =========================================================
// ファイルの情報[TitleUiAnimation.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#include "title/TitleUiAnimation.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

float TitleUiAnimation::smooth(float value)
{
    value = std::clamp(value,0.0f,1.0f);
    return value*value*(3-2*value);
}

float TitleUiAnimation::progress(double seconds, float start, float duration)
{
    if (!std::isfinite(seconds) || !std::isfinite(start) || !std::isfinite(duration) || duration <= 0) return 0;
    return std::clamp(static_cast<float>((seconds-start)/duration),0.0f,1.0f);
}

float TitleUiAnimation::opacity(float value) { return smooth(value/0.16f); }
float TitleUiAnimation::edge(float value) { return smooth(value)*1.24f-0.12f; }
float TitleUiAnimation::visibility(float x, float value)
{
    return value >= 1 ? 1.0f : std::clamp((edge(value)-x)/0.14f,0.0f,1.0f);
}

float TitleUiAnimation::random(unsigned int seed)
{
    seed ^= seed >> 16; seed *= 0x7feb352du; seed ^= seed >> 15;
    seed *= 0x846ca68bu; seed ^= seed >> 16;
    return static_cast<float>(seed&0xffffu)/65535.0f;
}

size_t TitleUiAnimation::characterBytes(std::string_view text, size_t offset)
{
    if (offset >= text.size()) return 0;
    const auto first = static_cast<unsigned char>(text[offset]);
    const size_t bytes = first < 0x80 ? 1 : (first >= 0xc2 && first <= 0xdf ? 2
        : (first >= 0xe0 && first <= 0xef ? 3 : (first >= 0xf0 && first <= 0xf4 ? 4 : 0)));
    if (!bytes || offset+bytes > text.size()) return 0;
    std::uint32_t code = first & (bytes == 1 ? 0x7f : (0x7f >> bytes));
    for (size_t i=1;i<bytes;++i)
    {
        const auto part = static_cast<unsigned char>(text[offset+i]);
        if ((part&0xc0) != 0x80) return 0;
        code = (code<<6) | (part&0x3f);
    }
    if ((bytes == 2 && code < 0x80) || (bytes == 3 && code < 0x800)
        || (bytes == 4 && code < 0x10000) || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return 0;
    if (code < 0x20 && code != '\n') return 0;
    return bytes;
}

bool TitleUiAnimation::validText(std::string_view text, size_t limit)
{
    if (text.empty() || text.size() > 511) return false;
    size_t count=0;
    for (size_t offset=0;offset<text.size();)
    {
        const auto bytes = characterBytes(text,offset);
        if (!bytes || ++count > limit) return false;
        offset += bytes;
    }
    return true;
}
