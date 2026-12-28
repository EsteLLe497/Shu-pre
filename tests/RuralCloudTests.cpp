#include "world/RuralWeather.h"
#include "world/RuralSolar.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace
{
    float tallest(const RuralWeather::Frame& frame)
    {
        float result = 0.0f;
        for (const auto& cloud : frame.clouds) result = std::max(result, cloud.height);
        return result;
    }

    void checkContinuous(const RuralWeather::Frame& a, const RuralWeather::Frame& b, float limit)
    {
        for (std::size_t i = 0; i < a.clouds.size(); ++i)
        {
            const auto& old = a.clouds[i]; const auto& now = b.clouds[i];
            assert(std::isfinite(now.width) && std::isfinite(now.height) && std::isfinite(now.density));
            assert(now.width >= 0.30f && now.width <= 1.11f);
            assert(now.height >= 0.129f && now.height <= 1.001f);
            assert(now.density >= 0.0f && now.density <= 1.0f);
            assert(std::abs(old.width - now.width) < limit);
            assert(std::abs(old.height - now.height) < limit);
            assert(std::abs(old.density - now.density) < limit);
            assert(std::abs(old.development - now.development) < limit);
        }
    }
}

int main()
{
    using Mode = RuralWeather::Mode;
    // The sun rises in the east, passes south at solar noon and sets west.
    const float rise = RuralSolar::sunriseHour();
    const float set = RuralSolar::sunsetHour();
    const auto morningSun = RuralSolar::direction(rise);
    const auto middaySun = RuralSolar::direction(12.0f);
    const auto eveningSun = RuralSolar::direction(set);
    assert(std::abs(morningSun.y) < 0.00001f && morningSun.x > 0.8f);
    assert(std::abs(eveningSun.y) < 0.00001f && eveningSun.x < -0.8f);
    assert(middaySun.y > 0.97f && middaySun.z < 0.0f);
    assert(RuralSolar::direction(0).y < -0.5f);
    auto previous = RuralSolar::direction(0.0f);
    auto previousLight = RuralSolar::atmosphere(0.0f, previous.y);
    for (int i = 1; i <= 2400; ++i)
    {
        const float hour = i * 0.01f;
        const auto sun = RuralSolar::direction(hour);
        const auto light = RuralSolar::atmosphere(hour, sun.y);
        assert(std::abs(sun.x * sun.x + sun.y * sun.y + sun.z * sun.z - 1.0f) < 0.00001f);
        assert(std::abs(sun.x - previous.x) < 0.003f && std::abs(sun.y - previous.y) < 0.003f);
        assert(std::abs(light.direct - previousLight.direct) < 0.04f);
        assert(std::abs(light.twilight - previousLight.twilight) < 0.04f);
        previous = sun; previousLight = light;
    }
    assert(std::abs(previous.x - RuralSolar::direction(0).x) < 0.00001f);
    assert(RuralSolar::atmosphere(12.0f, middaySun.y).direct > 0.99f);
    assert(RuralSolar::atmosphere(rise, morningSun.y).twilight > 0.9f);
    assert(RuralSolar::atmosphere(set, eveningSun.y).twilight > 0.9f);
    std::printf("Solar orbit verified: sunrise %.2fh, sunset %.2fh, noon elevation %.1f degrees.\n",
        rise, set, std::asin(middaySun.y) * 180.0f / RuralSolar::pi);
    for (unsigned seed : {1u, 19377u, 12561u, 99721u})
    {
        RuralWeather weather(seed);
        weather.setMode(Mode::clear);
        weather.initializeClouds(4.0f);
        weather.windSettings() = {true, 0.0f, 90.0f};
        float morningMax = 0.0f, afternoonMax = 0.0f, nightMax = 0.0f;
        for (int step = 1; step <= 2400; ++step)
        {
            const float hour = std::fmod(4.0f + step * 0.01f, 24.0f);
            const auto old = weather.frame();
            weather.advance(0.05f, false, hour, 0.01f);
            const auto& frame = weather.frame();
            checkContinuous(old, frame, 0.09f);
            if (hour >= 4.0f && hour < 7.5f) morningMax = std::max(morningMax, tallest(frame));
            if (hour >= 12.0f && hour < 16.0f) afternoonMax = std::max(afternoonMax, tallest(frame));
            if (hour >= 22.0f || hour < 4.0f) nightMax = std::max(nightMax, tallest(frame));
            if (step % 200 == 0)
                std::printf("seed=%u hour=%4.1f convection=%.2f height=%.2f\n",
                    seed, hour, frame.convection, tallest(frame));
        }
        assert(morningMax < 0.23f);
        assert(afternoonMax > 0.65f && afternoonMax > morningMax + 0.4f);
        assert(nightMax < 0.34f);
    }

    // Scrubbing the editor clock from noon to dawn cannot replace cloud shapes.
    RuralWeather edit(4351u);
    edit.setMode(Mode::clear); edit.initializeClouds(14.0f);
    const auto before = edit.frame();
    edit.advance(0.016f, false, 5.6f, 0.0f);
    checkContinuous(before, edit.frame(), 0.006f);

    // Automatic forecasts remain in the same regime for the first two game
    // hours, no matter whether those hours pass slowly or in fast-forward.
    RuralWeather slow(19377u), fast(19377u);
    slow.initializeClouds(6.0f); fast.initializeClouds(6.0f);
    for (int i = 1; i <= 200; ++i)
    {
        slow.advance(1.0f, true, 6.0f + i * 0.01f, 0.01f);
        fast.advance(0.025f, true, 6.0f + i * 0.01f, 0.01f);
        assert(slow.current() == Mode::clear && fast.current() == Mode::clear);
        checkContinuous(slow.frame(), fast.frame(), 0.0001f);
    }

    // A multi-day automatic sequence has smooth cloud/rain transitions, even
    // when the weather regime changes or the clock passes midnight.
    RuralWeather forecast(19377u);
    forecast.initializeClouds(5.0f);
    bool sawRain = false, sawClearAfterRain = false;
    int changes = 0;
    for (int i = 1; i <= 12000; ++i)
    {
        const auto old = forecast.frame();
        const auto previousMode = forecast.current();
        const float hour = std::fmod(5.0f + i * 0.01f, 24.0f);
        forecast.advance(0.05f, true, hour, 0.01f);
        const auto& now = forecast.frame();
        checkContinuous(old, now, 0.09f);
        assert(std::abs(now.cover - old.cover) < 0.03f);
        assert(std::abs(now.rain - old.rain) < 0.03f);
        if (forecast.current() != previousMode) ++changes;
        if (now.rain > 0.45f) sawRain = true;
        if (sawRain && now.rain < 0.01f && now.cover < 0.05f) sawClearAfterRain = true;
    }
    assert(sawRain && sawClearAfterRain && changes > 8);
    std::printf("Automatic weather: %d regime changes across 5 days; rain and clearing verified.\n", changes);

    // Fair weather should occupy about 60% of the long-run summer schedule,
    // while every weather regime still occurs. Use multiple seeded forecasts
    // and a broad tolerance rather than requiring an exact daily quota.
    std::array<int, 5> weatherSamples{};
    constexpr int distributionSeeds = 8, distributionDays = 40, samplesPerHour = 20;
    for (unsigned seed = 1; seed <= distributionSeeds; ++seed)
    {
        RuralWeather summer(seed * 29173u);
        summer.initializeClouds(8.75f);
        for (int i = 1; i <= distributionDays * 24 * samplesPerHour; ++i)
        {
            constexpr float hoursPerSample = 1.0f / samplesPerHour;
            const float hour = std::fmod(8.75f + i * hoursPerSample, 24.0f);
            summer.advance(hoursPerSample * 150.0f, true, hour, hoursPerSample);
            ++weatherSamples[static_cast<int>(summer.current())];
        }
    }
    constexpr float totalSamples = distributionSeeds * distributionDays * 24 * samplesPerHour;
    const float clearShare = weatherSamples[static_cast<int>(Mode::clear)] / totalSamples;
    assert(clearShare >= 0.54f && clearShare <= 0.66f);
    assert(weatherSamples[static_cast<int>(Mode::overcast)] > 0);
    assert(weatherSamples[static_cast<int>(Mode::rain)] > 0);
    assert(weatherSamples[static_cast<int>(Mode::thunderstorm)] > 0);
    std::printf("Summer weather distribution: %.1f%% clear over %d game days.\n",
        clearShare * 100.0f, distributionSeeds * distributionDays);

    // Wind tracks integrate movement rather than rotating or resetting clouds.
    fast.windSettings() = {true, 12.0f, 90.0f};
    for (int i = 0; i < 200; ++i) fast.advance(0.05f, false, 8.0f, 0.0f);
    const auto tracked = fast.frame();
    fast.windSettings() = {true, 12.0f, 270.0f};
    fast.advance(0.05f, false, 8.0f, 0.0f);
    assert(std::abs(fast.frame().cloudDriftX - tracked.cloudDriftX) < 1.0f);
    assert(std::abs(fast.frame().highDriftX - tracked.highDriftX) < 1.1f);
    std::puts("Cloud lifecycle, sunrise continuity, accelerated clock and wind tracks verified.");
}
