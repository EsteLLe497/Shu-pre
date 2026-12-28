#ifndef RAIN_SURFACE_HLSLI
#define RAIN_SURFACE_HLSLI

struct RainRings
{
    float2 slope;
    float crest;
    float impact;
};

float rainHash(float2 cell)
{
    float3 p = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}

RainRings rainRings(float2 surface, float footprint, float spreading)
{
    RainRings result = (RainRings)0;
    // Screen-space filtering lets short capillary waves disappear into the distant surface.
    const float resolved = 1.0 - smoothstep(0.030, 0.128, footprint);
    if (SkyWeather.y <= 0.015 || resolved <= 0.0) return result;

    const float cellSize = 0.44;
    const float2 base = floor(surface / cellSize - 0.5);
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        const float2 cell = base + float2(i & 1, i >> 1);
        const float period = lerp(0.57, 1.07, rainHash(cell + 27.0));
        const float sequence = SkyWeatherMotion.x / period + rainHash(cell - 45.0);
        const float age = frac(sequence) * period;
        const float2 eventId = cell + floor(sequence) * float2(12.53, 3.86);
        if (age > 0.49 || rainHash(eventId + 81.5) > SkyWeather.y) continue;

        const float2 center = (cell + 0.30 + 0.40 * float2(rainHash(eventId), rainHash(eventId + 19.9))) * cellSize;
        const float2 radial = surface - center;
        const float distance = length(radial);
        const float speed = lerp(0.25, 0.39, rainHash(eventId - 17.2)) * spreading;
        const float front = distance - age * speed;
        const float width = max(0.007, footprint * 0.46);
        const float outer = 1.0 - smoothstep(width * 0.19, width * 1.5, abs(front));
        const float inner = 1.0 - smoothstep(width * 0.30, width * 1.7, abs(front + 0.016));
        const float fade = smoothstep(0.01, 0.055, age) * (1.0 - smoothstep(0.17, 0.49, age));
        const float impact = (1.0 - smoothstep(0.006, 0.019 + width, distance)) * (1.0 - smoothstep(0.015, 0.090, age));
        result.slope += radial / max(0.006, distance) * fade * (outer - 0.77 * inner);
        result.crest = max(result.crest, fade * outer + impact * 0.8);
        result.impact = max(result.impact, impact);
    }
    result.slope *= resolved;
    result.crest *= resolved;
    result.impact *= resolved;
    return result;
}

#endif
