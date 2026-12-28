#include "world/RuralCelestial.h"
#include <cassert>
#include <cmath>
#include <cstdio>

namespace
{
    using RuralSolar::Direction;
    using namespace RuralCelestial;
    float dot(Direction a, Direction b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
    float angleDistance(Direction a, Direction b)
    {
        return std::acos(std::clamp(dot(a,b), -1.0f, 1.0f));
    }
    float hourAngle(Direction d)
    {
        return std::atan2(-d.x, d.y * std::cos(RuralSolar::latitude) - d.z * std::sin(RuralSolar::latitude));
    }
    float delta(Direction a, Direction b)
    {
        return std::remainder(hourAngle(b) - hourAngle(a), 2.0f*pi);
    }
}

int main()
{
    using namespace RuralCelestial;
    const auto pole = starDirection(0.0f, pi/2.0f, 21.0f);
    assert(std::abs(pole.x)<0.00001f && std::abs(pole.y-std::sin(RuralSolar::latitude))<0.00001f);
    assert(pole.z>0.8f);
    // Same north axis at every hour and Polaris is within one degree of it.
    for(float h=0;h<24;h+=.25f) {
        const auto north = starDirection(0.0f,pi/2.0f,h);
        const auto polaris=starDirection(37.952917f*radiansPerDegree,89.264167f*radiansPerDegree,h);
        assert(dot(pole,north)>.999999f);
        assert(std::abs(angleDistance(pole,polaris)/radiansPerDegree-.735833f)<.005f);
    }
    const float ra = siderealAngle(21.0f);
    const auto upper = starDirection(ra,70.0f*radiansPerDegree,21.0f);
    const auto after = starDirection(ra,70.0f*radiansPerDegree,22.0f);
    assert(upper.y>pole.y && std::abs(upper.x)<.00001f && after.x<0.0f); // top -> west/left (CCW)
    const auto east = starDirection(ra+pi*.5f,0.0f,21.0f);
    const auto west = starDirection(ra-pi*.5f,0.0f,21.0f);
    assert(east.x>.999f && std::abs(east.y)<.00001f);
    assert(west.x<-.999f && std::abs(west.y)<.00001f);
    assert(starDirection(ra+pi*.5f,0.0f,22.0f).y>0.0f);
    assert(starDirection(ra-pi*.5f,0.0f,22.0f).y<0.0f);
    const auto south = starDirection(ra,0.0f,21.0f);
    assert(south.z<0.0f && starDirection(ra,0.0f,22.0f).x<0.0f);
    // Constellation shapes remain rigid throughout the night.
    auto a = starDirection(ra,0.21f,21.0f);
    auto b = starDirection(ra+.39f,0.65f,21.0f);
    for(float h=21; h<=29; h+=.25f)
        assert(std::abs(dot(a,b)-dot(starDirection(ra,.21f,h),starDirection(ra+.39f,.65f,h)))<.00001f);
    const auto moon21 = moonDirection(21.0f), moon03 = moonDirection(3.0f);
    const auto oldMoon = RuralSolar::direction(21.0f+12.8f,6.0f*radiansPerDegree);
    assert(dot(moon21,oldMoon)>.999999f);
    const float starDegrees = delta(starDirection(ra,0,21.0f),starDirection(ra,0,3.0f))/radiansPerDegree;
    const float moonDegrees = delta(moon21,moon03)/radiansPerDegree;
    assert(std::abs(starDegrees-90.2464f)<.005f);
    assert(std::abs(moonDegrees-86.9523f)<.005f);
    assert(std::abs(starDegrees-moonDegrees-3.2941f)<.005f);
    // Both paths are continuous across midnight and repeat at the same hour.
    assert(angleDistance(moonDirection(23.99f),moonDirection(.01f))<.006f);
    assert(std::abs(siderealAngle(23.99f)-siderealAngle(.01f))<.006f);
    assert(dot(moonDirection(21),moonDirection(45))>.999999f);
    assert(std::abs(siderealAngle(21)-siderealAngle(45))<.00001f);
    assert(RuralSolar::direction(9.0f).y>0.6f); // Any fixed-date wrap is hidden in daylight.
    std::printf("North pole altitude %.1f deg, Polaris circle %.3f deg.\n",
        std::asin(pole.y)/radiansPerDegree,angleDistance(pole,starDirection(37.952917f*radiansPerDegree,89.264167f*radiansPerDegree,21))/radiansPerDegree);
    std::printf("Six-hour star rotation %.3f deg, moon rotation %.3f deg, eastward lunar drift %.3f deg.\n",starDegrees,moonDegrees,starDegrees-moonDegrees);
    std::puts("Celestial direction, rigid star patterns, midnight continuity and fixed-day repeat verified.");
}