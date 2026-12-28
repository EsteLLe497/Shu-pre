#pragma once

#include <algorithm>
#include <cmath>

// The countryside repeats a representative Japanese summer day. Coordinates
// match the sky atlas: +X east, +Y up, +Z north; hours are local solar time.
namespace RuralSolar
{
    constexpr float pi = 3.14159265358979323846f;
    constexpr float latitude = 35.0f * pi / 180.0f;
    constexpr float declination = 22.5f * pi / 180.0f;

    struct Direction { float x, y, z; };

    inline Direction direction(float hour, float dec = declination)
    {
        const float angle = (hour - 12.0f) * pi / 12.0f;
        return {-std::cos(dec) * std::sin(angle),
            std::sin(latitude) * std::sin(dec) + std::cos(latitude) * std::cos(dec) * std::cos(angle),
            std::cos(latitude) * std::sin(dec) - std::sin(latitude) * std::cos(dec) * std::cos(angle)};
    }

    inline float smooth(float low, float high, float value)
    {
        const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    inline float sunriseHour(float altitude = 0.0f)
    {
        const float cosHour = (std::sin(altitude) - std::sin(latitude) * std::sin(declination))
            / (std::cos(latitude) * std::cos(declination));
        return 12.0f - std::acos(std::clamp(cosHour, -1.0f, 1.0f)) * 12.0f / pi;
    }

    inline float sunsetHour(float altitude = 0.0f) { return 24.0f - sunriseHour(altitude); }

    struct Atmosphere { float dawn, golden, twilight, direct; };

    inline Atmosphere atmosphere(float hour, float height)
    {
        // Direct light fades at the horizon; high clouds and twilight retain
        // warm scattered light while the solar disc is already below it.
        return {1.0f - smooth(11.0f, 13.0f, hour),
            smooth(-0.105f, 0.025f, height) * (1.0f - smooth(0.21f, 0.54f, height)),
            smooth(-0.24f, -0.075f, height) * (1.0f - smooth(0.20f, 0.53f, height)),
            smooth(-0.012f, 0.055f, height) * (0.31f + 0.69f * smooth(0.035f, 0.42f, height))};
    }
}
