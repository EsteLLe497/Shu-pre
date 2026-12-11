// =========================================================
// ファイルの情報[TitleUiSettings.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#define NOMINMAX
#include <windows.h>
#include "title/TitleUiSettings.h"
#include "title/TitleUiAnimation.h"
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>

namespace
{
    constexpr char path[] = "asset/ui/title/layout.cfg";
    bool range(float value,float low,float high) { return std::isfinite(value) && value >= low && value <= high; }
    bool flag(int value) { return value == 0 || value == 1; }
}

TitleUiSettings::TitleUiSettings()
{
    items[0].text = u8"サマー\nリコレクション";
    items[0].x=134; items[0].y=119; items[0].size=90; items[0].lineHeight=1.5f;
    items[0].start=0.35f; items[0].color={1,0.96f,0.91f,1};
    items[1].text="To collect the things left behind that summer";
    items[1].x=194; items[1].y=467; items[1].size=24; items[1].tracking=4.2f;
    items[1].font=1; items[1].start=0.90f; items[1].color={0.91f,0.93f,0.93f,1};
    const char* labels[] = {u8"はじめる",u8"つづきから",u8"おわる"};
    for (size_t i=2;i<items.size();++i)
    {
        items[i].text=labels[i-2]; items[i].x=194; items[i].y=590+98.0f*(i-2);
        items[i].size=34; items[i].tracking=5.5f; items[i].start=1.25f+0.18f*(i-2);
        items[i].duration=1.26f;
    }
}

bool TitleUiItem::valid() const
{
    if (!TitleUiAnimation::validText(text,titleUiCharacterCount) || font < 0 || font > 2
        || !range(x,-2048,4096) || !range(y,-1080,2160) || !range(size,8,200)
        || !range(tracking,-30,80) || !range(lineHeight,0.6f,4)
        || !range(start,0,15) || !range(duration,0.1f,8)) return false;
    for (float component:color) if (!range(component,0,1)) return false;
    for (const auto& value:characters)
        if (!range(value.x,-1000,1000) || !range(value.y,-1000,1000) || !range(value.scale,0.25f,3)
            || !range(value.advance,-100,100) || !range(value.opacity,0,1)) return false;
    return true;
}

bool TitleUiSettings::valid() const
{
    if (!range(logoWidth,100,2400) || !range(logoHeight,30,1200) || particleCount < 0 || particleCount > 128
        || !range(particleSize,0.3f,5) || !range(particleGlow,0,1) || !range(shade,0,0.7f)) return false;
    for (const auto& item:items) if (!item.valid()) return false;
    return true;
}

// 全項目が正常な場合だけ反映。壊れたファイルで現在の配置を失わない。
bool TitleUiSettings::load()
{
    std::ifstream input(path);
    input.imbue(std::locale::classic());
    TitleUiSettings candidate;
    std::string signature; int version=0, enabled=0, image=0;
    if (!(input>>signature>>version) || signature != "summerTitleUi" || version != 1) return false;
    if (!(input>>enabled>>image>>candidate.logoWidth>>candidate.logoHeight>>candidate.particleCount
        >>candidate.particleSize>>candidate.particleGlow>>candidate.shade) || !flag(enabled) || !flag(image)) return false;
    candidate.enabled=enabled!=0; candidate.imageLogo=image!=0;
    for (auto& item:candidate.items)
    {
        int visible=0; size_t count=0;
        if (!(input>>visible>>item.font>>item.x>>item.y>>item.size>>item.tracking>>item.lineHeight
            >>item.start>>item.duration) || !flag(visible)) return false;
        item.visible=visible!=0;
        for (auto& component:item.color) if (!(input>>component)) return false;
        if (!(input>>std::quoted(item.text)>>count) || count > titleUiCharacterCount) return false;
        std::array<bool,titleUiCharacterCount> seen{};
        for (size_t i=0;i<count;++i)
        {
            size_t index=0;
            if (!(input>>index) || index >= titleUiCharacterCount || seen[index]) return false;
            seen[index]=true;
            auto& value=item.characters[index];
            if (!(input>>value.x>>value.y>>value.scale>>value.advance>>value.opacity)) return false;
        }
    }
    if (!candidate.valid() || !(input>>std::ws).eof()) return false;
    *this=candidate;
    return true;
}

bool TitleUiSettings::save() const
{
    if (!valid()) return false;
    const std::string temporary=std::string(path)+".tmp";
    std::ofstream output(temporary);
    output.imbue(std::locale::classic());
    output<<std::setprecision(std::numeric_limits<float>::max_digits10)<<"summerTitleUi 1\n"
        <<enabled<<' '<<imageLogo<<' '<<logoWidth<<' '<<logoHeight<<' '<<particleCount<<' '
        <<particleSize<<' '<<particleGlow<<' '<<shade<<'\n';
    for (const auto& item:items)
    {
        output<<item.visible<<' '<<item.font<<' '<<item.x<<' '<<item.y<<' '<<item.size<<' '
            <<item.tracking<<' '<<item.lineHeight<<' '<<item.start<<' '<<item.duration;
        for (float component:item.color) output<<' '<<component;
        size_t count=0;
        for (const auto& value:item.characters) if (value.adjusted()) ++count;
        output<<' '<<std::quoted(item.text)<<' '<<count<<'\n';
        for (size_t i=0;i<item.characters.size();++i)
        {
            const auto& value=item.characters[i];
            if (value.adjusted()) output<<i<<' '<<value.x<<' '<<value.y<<' '<<value.scale<<' '
                <<value.advance<<' '<<value.opacity<<'\n';
        }
    }
    output.close();
    const bool saved=!output.fail() && MoveFileExA(temporary.c_str(),path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if (!saved) DeleteFileA(temporary.c_str());
    return saved;
}
