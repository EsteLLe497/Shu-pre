#ifndef RAIN_AIR_HLSLI
#define RAIN_AIR_HLSLI

#include "SkyFrame.hlsli"

float rainMistStrength()
{
    return saturate(smoothstep(0.52, 0.99, SkyWeather.x) * 0.08
        + smoothstep(0.02, 0.67, SkyWeather.y) * 0.83 + SkyWeather.z * 0.15);
}

// One light source for the far haze, the overcast horizon, and wet surfaces.
float3 rainAirLight(float3 direction)
{
    const float elevation = saturate(direction.y * 1.5);
    const float3 horizon = float3(0.385, 0.428, 0.453);
    const float3 overhead = float3(0.47, 0.49, 0.51);
    const float3 daylight = lerp(horizon, overhead, elevation) * (1.0 - 0.27 * SkyWeather.z);
    const float3 dusk = float3(0.08, 0.099, 0.119);
    const float3 night = float3(0.014, 0.020, 0.029);
    return lerp(lerp(night, dusk, SkyCycle.y * 0.65), daylight, SkyCycle.x)
        + float3(0.20, 0.24, 0.32) * SkyWeather.w;
}

float3 rainSkyHaze(float3 color, float3 ray)
{
    const float horizon = 1.0 - smoothstep(-0.02, 0.48, ray.y);
    return lerp(color, rainAirLight(ray) * 1.19, rainMistStrength() * lerp(0.28, 0.91, horizon));
}

float rainFogTransmittance(float3 eye, float3 position)
{
    const float3 segment = position - eye;
    const float distance = length(segment);
    const float mist = rainMistStrength();
    // Smooth camera clearance, not a hard boundary cutting through nearby crowns.
    // Integrate a broad height layer along the ray; avoid high-frequency noise.
    const float start = max(eye.y - 0.6, 0.0) * 0.050;
    const float end = max(position.y - 0.6, 0.0) * 0.050;
    const float rise = abs(end - start);
    const float average = exp(-min(start, end)) * (rise > 0.001 ? (1.0 - exp(-rise)) / rise : 1.0);
    const float air = max(0.0, distance - 8.0 * (1.0 - exp(-distance / 8.0)));
    const float density = (0.0045 + 0.0085 * average) * lerp(1.0, 1.36, SkyWeather.z);
    return exp(-air * density * mist * lerp(0.62, 1.0, SkyCycle.x));
}

#endif

