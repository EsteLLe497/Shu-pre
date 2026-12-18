#include "world/RuralWeather.h"

#include <algorithm>
#include <cmath>

namespace
{
    using Mode = RuralWeather::Mode;
    constexpr float pi = 3.14159265f;

    struct Conditions
    {
        float cover, rain, storm;
        float minWind, maxWind;
        float minHold, maxHold;
    };

    constexpr Conditions profiles[] = {
        // Weather regimes persist for game hours, not a handful of real seconds.
        {0.00f, 0.00f, 0.0f, 1.5f,  4.5f, 3.4f,  7.5f}, // Clear
        {0.72f, 0.00f, 0.0f, 2.5f,  7.0f, 1.4f,  4.2f}, // Overcast
        {0.96f, 0.64f, 0.0f, 4.0f, 10.0f, 1.0f,  3.6f}, // Rain
        {1.00f, 0.98f, 1.0f, 8.0f, 16.0f, 0.45f, 1.3f}, // Thunderstorm
    };

    const Conditions& conditions(Mode kind)
    {
        return profiles[static_cast<unsigned int>(kind) - 1u];
    }

    float smooth(float low, float high, float value)
    {
        const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // Heating starts well after sunrise and remains after the afternoon sun peaks.
    // Night is explicitly cold; the state itself cools down gradually.
    float thermalForcing(float hour)
    {
        return smooth(7.1f, 12.2f, hour) * (1.0f - smooth(15.4f, 20.2f, hour));
    }

    float approach(float value, float target, float hours, float rise, float fall)
    {
        return value + (target - value) * (1.0f - std::exp(-hours / (target > value ? rise : fall)));
    }
}

RuralWeather::RuralWeather() : RuralWeather(std::random_device{}()) {}

RuralWeather::RuralWeather(unsigned int seed) : m_random(seed), m_cloudRandom(seed ^ 0x5a71e39du)
{
    m_heading = m_targetHeading = range(-pi, pi);
    choose(Mode::clear, true);
    m_hold = range(2.5f, 5.0f);
    m_moisture = cloudRange(0.52f, 0.76f);
    m_instability = cloudRange(0.76f, 1.08f);
    for (auto& cell : m_cells)
        cell = {cloudRange(0.0f, 1.0f), cloudRange(3.4f, 6.2f), cloudRange(0.30f, 0.77f), cloudRange(0.78f, 1.30f)};
}

float RuralWeather::range(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(m_random);
}

float RuralWeather::cloudRange(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(m_cloudRandom);
}

void RuralWeather::initializeClouds(float hour)
{
    m_lastHour = hour;
    m_cloudsInitialized = true;
    // Initialize only once per scene (not every sunrise or editor clock change).
    m_frame.humidity = std::clamp(m_moisture + m_frame.cover * 0.22f, 0.0f, 1.0f);
    m_frame.convection = std::clamp(thermalForcing(hour - 0.9f) * m_instability
        * (1.0f - 0.70f * m_frame.cover), 0.0f, 1.0f);
    updateClouds(hour, 0.0f, true);
}

void RuralWeather::updateClouds(float hour, float hours, bool initialize)
{
    const float heating = thermalForcing(hour);
    const float moistureTarget = std::clamp(m_moisture + m_frame.cover * 0.27f
        + m_frame.rain * 0.10f - heating * 0.065f, 0.0f, 1.0f);
    const float thermalTarget = std::clamp(heating * m_instability
        * (1.0f - 0.78f * m_frame.cover) + m_frame.storm * 0.24f, 0.0f, 1.0f);
    if (!initialize)
    {
        m_frame.humidity = approach(m_frame.humidity, moistureTarget, hours, 1.0f, 1.8f);
        m_frame.convection = approach(m_frame.convection, thermalTarget, hours, 1.10f, 0.85f);
    }
    const float highTarget = std::clamp(0.12f + m_frame.humidity * 0.62f
        + m_frame.cover * 0.17f, 0.0f, 1.0f);
    const float cool = (1.0f - smooth(6.8f, 10.0f, hour)) + smooth(17.5f, 22.5f, hour);
    const float lowTarget = std::clamp(smooth(0.50f, 0.88f, m_frame.humidity)
        * (0.10f + 0.48f * cool) + m_frame.cover * 0.17f, 0.0f, 1.0f);
    m_frame.highCloud = initialize ? highTarget : approach(m_frame.highCloud, highTarget, hours, 1.6f, 2.1f);
    m_frame.lowCloud = initialize ? lowTarget : approach(m_frame.lowCloud, lowTarget, hours, 0.8f, 1.5f);

    // Each cell has an independent formation, growth, and dissipation envelope.
    // The phase wraps only while the cloud has already thinned to almost nothing.
    for (std::size_t i = 0; i < m_cells.size(); ++i)
    {
        auto& cell = m_cells[i];
        if (!initialize)
        {
            cell.phase += hours / cell.hours;
            if (cell.phase >= 1.0f)
            {
                cell.phase = std::fmod(cell.phase, 1.0f);
                // Renew a dissipating cloud with a new lifetime and local moisture
                // requirement. Its rendered state is never reset at this boundary.
                cell.hours = cloudRange(3.4f, 6.2f);
                cell.threshold = cloudRange(0.30f, 0.77f);
                cell.vigor = cloudRange(0.78f, 1.30f);
            }
        }
        const float envelope = smooth(0.03f, 0.28f, cell.phase)
            * (1.0f - smooth(0.65f, 0.99f, cell.phase));
        const float localMoisture = smooth(cell.threshold - 0.17f, cell.threshold + 0.17f,
            m_frame.humidity + m_frame.convection * 0.25f);
        const float potential = std::clamp(m_frame.convection * cell.vigor, 0.0f, 1.0f);
        const float mature = smooth(0.16f, 0.49f, cell.phase) * (1.0f - smooth(0.67f, 1.0f, cell.phase));
        // Even on a humid morning there may be small cumulus, but not towering anvils.
        const float development = mature * potential * localMoisture;
        const float presence = envelope * localMoisture * (0.31f + 0.69f * potential)
            * (1.0f - 0.80f * smooth(0.66f, 0.98f, m_frame.cover));
        CloudCell target;
        target.width = 0.30f + 0.80f * std::sqrt(std::max(0.0f, presence));
        target.height = 0.13f + 0.87f * development;
        target.density = std::clamp(presence * 1.35f, 0.0f, 1.0f);
        target.development = development;
        auto& shape = m_frame.clouds[i];
        if (initialize) shape = target;
        else
        {
            shape.width = approach(shape.width, target.width, hours, 0.20f, 0.33f);
            shape.height = approach(shape.height, target.height, hours, 0.36f, 0.43f);
            shape.density = approach(shape.density, target.density, hours, 0.24f, 0.36f);
            shape.development = approach(shape.development, target.development, hours, 0.30f, 0.43f);
        }
    }
}

void RuralWeather::choose(Mode kind, bool immediate)
{
    const auto& target = conditions(kind);
    if (kind == Mode::thunderstorm && m_current != kind)
        m_flashWait = range(1.8f, 4.5f);
    m_current = kind;
    m_targetSpeed = range(target.minWind, target.maxWind);
    m_targetHeading = std::remainder(m_heading + range(-1.0f, 1.0f), 2.0f * pi);
    m_hold = range(target.minHold, target.maxHold);
    if (immediate)
    {
        m_frame.cover = target.cover;
        m_frame.rain = target.rain;
        m_frame.storm = target.storm;
        if (target.rain > 0.0f)
        {
            m_frame.wetness = std::min(1.0f, target.rain * 1.45f);
            m_frame.puddles = std::max(m_frame.puddles, target.rain * 0.76f);
        }
        m_speed = m_targetSpeed;
    }
}

void RuralWeather::setMode(Mode mode)
{
    if (mode == m_mode) return;
    m_mode = mode;
    if (mode != Mode::automatic) choose(mode, true);
}

RuralWeather::Mode RuralWeather::next()
{
    switch (m_current)
    {
    case Mode::clear:
        // Favor longer fair-weather spells for the summer walking map.
        // Humidity and convection still raise the chance of developing clouds.
        return range(0.0f, 1.0f) < (0.09f + m_frame.humidity * 0.31f + m_frame.convection * 0.16f)
            ? Mode::overcast : Mode::clear;
    case Mode::overcast:
        return range(0.0f, 1.0f) < (0.12f + m_frame.humidity * 0.55f + m_frame.convection * 0.18f)
            ? Mode::rain : Mode::clear;
    case Mode::rain:
        return range(0.0f, 1.0f) < (0.07f + m_frame.convection * 0.54f)
            ? Mode::thunderstorm : Mode::overcast;
    case Mode::thunderstorm: return Mode::rain;
    default: return Mode::clear;
    }
}

bool RuralWeather::advance(float seconds, bool advanceSchedule, float hour, float elapsedHours)
{
    if (!(seconds > 0.0f)) return false;
    if (elapsedHours < 0.0f) elapsedHours = seconds / 150.0f;
    if (!m_cloudsInitialized) initializeClouds(hour);
    if (advanceSchedule && elapsedHours > 0.0f && m_lastHour > 23.0f && hour < 1.0f)
    {
        m_moisture = cloudRange(0.52f, 0.76f);
        m_instability = cloudRange(0.76f, 1.08f);
    }
    m_lastHour = hour;
    if (m_mode == Mode::automatic && advanceSchedule && (m_hold -= elapsedHours) <= 0.0f)
        choose(next(), false);

    const auto& target = conditions(m_current);
    const float simulationHours = elapsedHours > 0.0f ? elapsedHours : seconds / 150.0f;
    const float blend = 1.0f - std::exp(-simulationHours / 0.36f);
    m_frame.cover += (target.cover - m_frame.cover) * blend;
    m_frame.rain += (target.rain - m_frame.rain) * blend;
    m_frame.storm += (target.storm - m_frame.storm) * blend;
    const float windBlend = 1.0f - std::exp(-seconds * 0.16f);
    m_speed += (m_targetSpeed - m_speed) * windBlend;
    m_heading = std::remainder(m_heading + std::remainder(m_targetHeading - m_heading, 2.0f * pi) * windBlend, 2.0f * pi);
    m_frame.seconds += seconds;
    const float heading = m_wind.manual ? m_wind.headingDegrees * pi / 180.0f : m_heading;
    const float gust = 1.0f + (0.08f + 0.16f * m_frame.storm) * std::sin(m_frame.seconds * 0.73f)
        + 0.045f * std::sin(m_frame.seconds * 1.67f);
    const float speed = m_wind.manual ? m_wind.speed : m_speed * gust;
    m_frame.windX = std::sin(heading) * speed;
    m_frame.windZ = std::cos(heading) * speed;
    m_frame.driftX += m_frame.windX * seconds;
    m_frame.driftZ += m_frame.windZ * seconds;
    // Advect the cloud layers along continuous tracks. Surface gusts bend the
    // rain immediately, but they do not rescale or rotate the whole cloud field.
    const float prevailingSpeed = m_wind.manual ? m_wind.speed : m_speed;
    // Transport and development must use the same simulation clock. Scaling
    // only the life cycle makes time-lapse clouds grow in place. The cloud
    // field uses a compressed world scale, so 420 transport seconds per
    // simulated hour give readable movement across the sky over a cell's life.
    // While the clock is paused, keep the clouds moving at the normal rate.
    constexpr float transportSecondsPerHour = 420.0f;
    constexpr float pausedTransportRate = transportSecondsPerHour / 150.0f;
    const float transportSeconds = elapsedHours > 0.0f
        ? elapsedHours * transportSecondsPerHour : seconds * pausedTransportRate;
    const float cloudBlend = 1.0f - std::exp(-transportSeconds * 0.24f);
    const float transportDistance = prevailingSpeed * transportSeconds
        + (m_frame.cloudWind - prevailingSpeed) * cloudBlend / 0.24f;
    m_frame.cloudWind += (prevailingSpeed - m_frame.cloudWind) * cloudBlend;
    const float cloudX = std::sin(heading) * transportDistance;
    const float cloudZ = std::cos(heading) * transportDistance;
    m_frame.lowDriftX += (cloudX * 0.84f + cloudZ * 0.09f);
    m_frame.lowDriftZ += (cloudZ * 0.84f - cloudX * 0.09f);
    m_frame.cloudDriftX += (cloudX * 1.05f + cloudZ * 0.12f);
    m_frame.cloudDriftZ += (cloudZ * 1.05f - cloudX * 0.12f);
    m_frame.highDriftX += (cloudX * 1.60f - cloudZ * 0.24f);
    m_frame.highDriftZ += (cloudZ * 1.60f + cloudX * 0.24f);
    updateClouds(hour, simulationHours, false);
    const float targetWetness = std::min(1.0f, m_frame.rain * 1.45f);
    const float wetnessRate = targetWetness > m_frame.wetness ? 0.23f : 0.020f + 0.012f * (1.0f - m_frame.cover);
    m_frame.wetness += (targetWetness - m_frame.wetness) * (1.0f - std::exp(-seconds * wetnessRate));
    const float filling = smooth(0.36f, 0.85f, m_frame.wetness) * smooth(0.07f, 0.62f, m_frame.rain);
    const float drainage = m_frame.rain > 0.08f ? 0.11f : 0.026f;
    m_frame.puddles += (filling - m_frame.puddles) * (1.0f - std::exp(-seconds * drainage));

    m_flashAge += seconds;
    bool thunder = false;
    if (m_thunderDelay >= 0.0f)
    {
        m_thunderDelay -= seconds;
        thunder = m_thunderDelay < 0.0f;
    }
    if (m_current == Mode::thunderstorm && m_frame.storm > 0.42f && (m_flashWait -= seconds) <= 0.0f)
    {
        const float direction = range(-pi, pi);
        m_frame.lightningX = std::sin(direction);
        m_frame.lightningZ = std::cos(direction);
        m_frame.lightningShape = range(0.0f, 1.0f);
        m_flashAge = 0.0f;
        m_flashWait = range(7.0f, 17.0f);
        m_thunderDelay = range(0.85f, 2.9f);
    }
    // One short peak and a soft decay, with ample time between strikes.
    m_frame.flash = smooth(0.0f, 0.035f, m_flashAge) * (1.0f - smooth(0.055f, 0.34f, m_flashAge));
    return thunder;
}
