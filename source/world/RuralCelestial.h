#pragma once

#include "world/RuralSolar.h"
#include <cmath>

// Fixed summer-night model. +X east, +Y up, +Z north.
// Catalog directions are J2000 equatorial coordinates; the north celestial
// pole is at the observer latitude, not at the moon.
namespace RuralCelestial
{
    constexpr float pi = RuralSolar::pi;
    constexpr float radiansPerDegree = pi / 180.0f;
    constexpr float referenceHour = 21.0f;
    constexpr float summerSiderealAngle = 283.61f * radiansPerDegree;
    constexpr float siderealRate = 1.0027379f * pi / 12.0f;
    constexpr float moonEastwardRate = (13.1764f / 24.0f) * radiansPerDegree;
    constexpr float lunarHourAngleRate = siderealRate - moonEastwardRate;

    // Retain the current moon position and declination at 21:00.
    constexpr float moonDeclination = 6.0f * radiansPerDegree;
    constexpr float moonReferenceHourAngle = -33.0f * radiansPerDegree;

    inline float hoursFromReference(float hour)
    {
        // Midnight is continuous. Reset the representative summer night only
        // in daylight, around 09:00 (no changing date or lunar phase).
        return std::remainder(hour - referenceHour, 24.0f);
    }

    inline float siderealAngle(float hour)
    {
        return summerSiderealAngle + hoursFromReference(hour) * siderealRate;
    }

    inline RuralSolar::Direction moonDirection(float hour)
    {
        const float angle = moonReferenceHourAngle + lunarHourAngleRate * hoursFromReference(hour);
        return RuralSolar::direction(12.0f + angle * 12.0f / pi, moonDeclination);
    }

    // Equivalent to the shader's skyWorldDirection transform. The pole
    // (declination +90 degrees) stays at altitude RuralSolar::latitude.
    inline RuralSolar::Direction starDirection(float rightAscension, float declination, float hour)
    {
        const float hourAngle = siderealAngle(hour) - rightAscension;
        const float meridian = std::cos(declination) * std::cos(hourAngle);
        return {-std::cos(declination) * std::sin(hourAngle),
            meridian * std::cos(RuralSolar::latitude) + std::sin(declination) * std::sin(RuralSolar::latitude),
            std::sin(declination) * std::cos(RuralSolar::latitude) - meridian * std::sin(RuralSolar::latitude)};
    }
}