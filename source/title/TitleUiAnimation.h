// =========================================================
// ファイルの情報[TitleUiAnimation.h]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#pragma once
#include <string_view>
#include <cstddef>

namespace TitleUiAnimation
{
    float smooth(float value);
    float progress(double seconds, float start, float duration);
    float opacity(float progress);
    float edge(float progress);
    float visibility(float normalizedX, float progress);
    float random(unsigned int seed);
    // 不正UTF-8は0、正しい文字はバイト数を返す。改行も1文字として扱う。
    size_t characterBytes(std::string_view text, size_t offset);
    bool validText(std::string_view text, size_t limit);
}
