// =========================================================
// ファイルの情報[TitleMountainSettings.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include <cmath>

// 山並みは同じモデルを重ね、距離・高さ・稜線の違いで奥行きを出す。
struct TitleMountainSettings
{
    float distance = 240.0f;
    float height = 1.8f;
    int layers = 3;
    float spacing = 100.0f;
    float verticalOffset = 0.0f;
    float rotation = 0.0f;

    bool valid() const
    {
        return std::isfinite(distance) && distance >= 100 && distance <= 600
            && std::isfinite(height) && height >= 0.5f && height <= 4
            && layers >= 1 && layers <= 6
            && std::isfinite(spacing) && spacing >= 30 && spacing <= 200
            && std::isfinite(verticalOffset) && verticalOffset >= -80 && verticalOffset <= 80
            && std::isfinite(rotation) && rotation >= -180 && rotation <= 180;
    }
};
