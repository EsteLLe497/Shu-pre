// =========================================================
// ファイルの情報[TitleUiSettings.h]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#pragma once
#include <array>
#include <string>
#include <cstddef>

constexpr size_t titleUiItemCount = 5;
constexpr size_t titleUiCharacterCount = 96;

struct TitleUiCharacter
{
    float x = 0, y = 0, scale = 1, advance = 0, opacity = 1;
    bool adjusted() const { return x != 0 || y != 0 || scale != 1 || advance != 0 || opacity != 1; }
};

// 座標・文字サイズは1920×1080基準。解像度が変わっても構図を維持する。
struct TitleUiItem
{
    std::string text;
    float x = 0, y = 0, size = 34, tracking = 0, lineHeight = 1.9f;
    float start = 0, duration = 1.8f;
    std::array<float,4> color{ 0.96f,0.96f,0.95f,1 };
    std::array<TitleUiCharacter,titleUiCharacterCount> characters{};
    int font = 0; // 0:日本語明朝、1:英語セリフ、2:標準
    bool visible = true;
    bool valid() const;
};

struct TitleUiSettings
{
    std::array<TitleUiItem,titleUiItemCount> items;
    float logoWidth = 998, logoHeight = 312;
    float particleSize = 1.8f, particleGlow = 0.55f, shade = 0.32f;
    int particleCount = 64;
    bool enabled = true, imageLogo = true;

    TitleUiSettings();
    bool valid() const;
    bool load();
    bool save() const;
};
