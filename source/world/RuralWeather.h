#pragma once

#include <random>
#include <array>
#include <cstddef>

class RuralWeather
{
public:
    enum class Mode { automatic, clear, overcast, rain, thunderstorm };

    struct WindSettings
    {
        bool manual = false;
        float speed = 5.0f;
        float headingDegrees = 0.0f; // Direction of travel from +Z toward +X.
    };

    // One persistent cloud cell for each world-space cloud volume in SummerClouds.hlsli.
    static constexpr std::size_t cloudCellCount = 20;
    struct CloudCell
    {
        float width = 0.32f, height = 0.18f, density = 0.0f, development = 0.0f;
    };

    struct Frame
    {
        float cover = 0.0f, rain = 0.0f, storm = 0.0f, flash = 0.0f;
        float windX = 0.0f, windZ = 0.0f;
        float driftX = 0.0f, driftZ = 0.0f, seconds = 0.0f;
        float lowDriftX = 0.0f, lowDriftZ = 0.0f, wetness = 0.0f;
        float cloudWind = 0.0f, puddles = 0.0f;
        float lightningX = 0.0f, lightningZ = 1.0f, lightningShape = 0.0f;
        float humidity = 0.55f, convection = 0.0f, highCloud = 0.0f, lowCloud = 0.0f;
        float cloudDriftX = 0.0f, cloudDriftZ = 0.0f, highDriftX = 0.0f, highDriftZ = 0.0f;
        std::array<CloudCell, cloudCellCount> clouds{};
    };

    RuralWeather();
    explicit RuralWeather(unsigned int seed);

    // Returns true when a previous flash's delayed thunder is due.
    // elapsedHours follows the game clock. When the editor holds the clock,
    // clouds still move and adapt to the selected time without resetting.
    bool advance(float seconds, bool advanceSchedule, float hour = 12.0f, float elapsedHours = -1.0f);
    void initializeClouds(float hour);
    void setMode(Mode mode);
    Mode mode() const { return m_mode; }
    Mode current() const { return m_current; }
    const Frame& frame() const { return m_frame; }
    WindSettings& windSettings() { return m_wind; }

private:
    float range(float low, float high);
    void choose(Mode kind, bool immediate);
    Mode next();
    void updateClouds(float hour, float hours, bool initialize);
    float cloudRange(float low, float high);

    struct CellLife
    {
        float phase, hours, threshold, vigor;
    };
    std::minstd_rand m_random, m_cloudRandom;
    std::array<CellLife, cloudCellCount> m_cells{};
    float m_moisture = 0.60f, m_instability = 0.90f, m_lastHour = 8.75f;
    bool m_cloudsInitialized = false;
    Mode m_mode = Mode::automatic, m_current = Mode::clear;
    WindSettings m_wind;
    Frame m_frame;
    float m_hold = 0.0f;
    float m_speed = 0.0f, m_targetSpeed = 0.0f;
    float m_heading = 0.0f, m_targetHeading = 0.0f;
    float m_flashWait = 0.0f, m_flashAge = 1.0f, m_thunderDelay = -1.0f;
};
