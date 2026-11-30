#include "common.hlsl"
#include "SkyColor.hlsli"
#include "LabLighting.hlsli"

Texture2D<uint4> SummerStars : register(t19);

uint4 starRecord(uint index)
{
    return SummerStars.Load(int3(index % 256, index / 256, 0));
}

uint2 pointsInTile(float3 direction)
{
    const uint tileSize = 128;
    float3 magnitude = abs(direction);
    uint face;
    float2 coordinates;
    if (magnitude.x >= magnitude.y && magnitude.x >= magnitude.z)
    {
        face = direction.x >= 0.0 ? 0 : 1;
        coordinates = direction.yz / magnitude.x;
    }
    else if (magnitude.y >= magnitude.z)
    {
        face = direction.y >= 0.0 ? 2 : 3;
        coordinates = direction.xz / magnitude.y;
    }
    else
    {
        face = direction.z >= 0.0 ? 4 : 5;
        coordinates = direction.xy / magnitude.z;
    }
    uint2 tile = min(uint2(saturate(coordinates * 0.5 + 0.5) * tileSize), tileSize - 1);
    return starRecord((face * tileSize + tile.y) * tileSize + tile.x).xy;
}

float3 starLight(float2 offset, float3 direction, float intensity, float temperature, float altitude)
{
    float radiusSquared = dot(offset, offset);
    float sigma = lerp(0.55, 0.97, smoothstep(0.12, 0.80, intensity));
    float core = exp2(-0.72135 * radiusSquared / (sigma * sigma));
    float bright = smoothstep(0.34, 0.90, intensity);
    float halo = bright * (0.22 * exp2(-0.19 * radiusSquared) + 0.044 * exp2(-0.033 * radiusSquared));
    // The soft flare is reserved for the very brightest stars.
    float2 distanceInPixels = abs(offset);
    float diffraction = 0.090 * smoothstep(0.80, 0.98, intensity)
        * exp2(-6.9 * min(distanceInPixels.x, distanceInPixels.y) - 0.57 * max(distanceInPixels.x, distanceInPixels.y));
    float falloff = 1.0 - smoothstep(64.0, 110.0, radiusSquared);

    float3 color = lerp(float3(1.0, 0.52, 0.25), float3(1.0, 0.98, 0.97), smoothstep(0.0, 0.52, temperature));
    color = lerp(color, float3(0.49, 0.70, 1.0), smoothstep(0.46, 0.93, temperature));
    float shimmer = 1.0;
    [branch]
    if (intensity > 0.20)
    {
        float strength = lerp(0.17, 0.057, smoothstep(0.08, 0.82, altitude)) * smoothstep(0.20, 0.48, intensity);
        float waveA = sin(SkyCycle.z * 3.5 + dot(direction, float3(103.7, -91.3, 124.1)));
        float waveB = sin(SkyCycle.z * 6.1 + dot(direction, float3(-134.2, 68.5, 211.3)));
        shimmer += strength * (0.67 * waveA + 0.33 * waveB);
    }
    float coreGain = lerp(1.48, 1.12, bright);
    return (lerp(color, 1.0, 0.34 * bright) * core * coreGain + color * (halo + diffraction))
        * intensity * shimmer * falloff;
}

float3 catalogStars(float3 equatorial, float3 dx, float3 dy, float altitude)
{
    uint2 range = pointsInTile(equatorial);
    float xx = dot(dx, dx), xy = dot(dx, dy), yy = dot(dy, dy);
    float inverseDeterminant = rcp(max(1.0e-16, xx * yy - xy * xy));
    float3 light = 0.0;
    [loop]
    for (uint index = 0; index < range.y; ++index)
    {
        uint4 record = starRecord(range.x + index);
        float3 direction = asfloat(record.xyz);
        float3 difference = direction - equatorial;
        float intensity = (record.w & 1023) / 1023.0;
        bool hasHalo = intensity >= 0.34;
        if (dot(difference, difference) > (hasHalo ? 0.000361 : 0.000064)) continue;
        float2 projected = float2(dot(difference, dx), dot(difference, dy));
        // Invert the local direction-to-pixel map so stars stay round at screen edges.
        float2 offset = float2(yy * projected.x - xy * projected.y,
            xx * projected.y - xy * projected.x) * inverseDeterminant;
        if (dot(offset, offset) > (hasHalo ? 110.0 : 7.0)) continue;
        float temperature = ((record.w >> 10) & 255) / 255.0;
        light += starLight(offset, direction, intensity, temperature, altitude);
    }
    return light * lerp(1.0, float3(1.0, 0.88, 0.71), exp2(-max(0.0, altitude) * 8.5));
}

float3 moonSurface(float3 ray, float radius)
{
    float3 right = normalize(float3(SkyMoon.z, 0.0, -SkyMoon.x));
    float3 up = cross(SkyMoon.xyz, right);
    float2 disk = float2(dot(ray, right), dot(ray, up)) / radius;
    float sea = 1.0 - smoothstep(0.67, 1.12, length((disk - float2(-0.29, 0.31)) / float2(0.42, 0.27)));
    sea = max(sea, 0.85 * (1.0 - smoothstep(0.58, 1.12, length((disk - float2(0.32, 0.15)) / float2(0.29, 0.38)))));
    sea = max(sea, 0.57 * (1.0 - smoothstep(0.49, 1.14, length((disk - float2(-0.48, -0.19)) / float2(0.30, 0.43)))));
    float rock = skyNoise(disk * 7.0 + 2.8);
    return float3(0.82, 0.85, 0.88) * (0.91 + 0.09 * rock - 0.26 * sea);
}

void compositeDaytimeAircraft(inout float3 sky, float3 ray, float rayFootprint)
{
    float daylight = smoothstep(0.025, 0.20, SkySun.y);
    [branch]
    if (SkyAircraftRoute.z <= 0.0 || ray.y <= 0.06 || daylight <= 0.0) return;

    // Intersect the flight altitude beyond the terrain camera's far plane.
    float distanceToFlight = (SkyAircraftRoute.z - CameraPosition.y) / ray.y;
    float2 position = CameraPosition.xz + ray.xz * distanceToFlight;
    float2 heading = SkyAircraftRoute.xy;
    float2 right = float2(-heading.y, heading.x);
    float2 offset = position - heading * SkyAircraftFlight.x - right * SkyAircraftRoute.w;
    float2 local = float2(dot(offset, right), dot(offset, heading));
    float footprint = max(1.0, distanceToFlight * rayFootprint * 0.43);

    const float2 drift = float2(7.5, -4.6);
    float trailAge = -local.y / (SkyAircraftFlight.y - dot(drift, heading));
    float emittedAt = SkyAircraftFlight.z - trailAge;
    [branch]
    if (trailAge > 0.10 && trailAge < SkyAircraftFlight.w && emittedAt > 0.0 && emittedAt < SkyAircraftShape.z)
    {
        float spread = 2.1 + trailAge * (1.03 + 0.010 * trailAge);
        float separation = SkyAircraftShape.x * 0.17 + trailAge * 0.13;
        float across = local.x - dot(drift, right) * trailAge;
        float width = sqrt(spread * spread + footprint * footprint);
        [branch]
        if (abs(across) < separation + width * 4.0)
        {
            float2 noiseUV = float2(emittedAt * 0.55, across * 0.031);
            float turbulence = skyNoise(noiseUV);
            float grain = skyNoise(noiseUV * 2.4 + 5.7);
            across += (turbulence - 0.5) * min(48.0, trailAge * 1.23);
            float2 cores = (across + float2(-separation, separation)) / width;
            float2 strands = exp2(-1.62 * cores * cores);
            float cloud = saturate(dot(strands, float2(1.0, 0.89)) * spread / width);
            float visibility = exp2(-trailAge * 0.032) * (1.0 - smoothstep(0.59, 1.0, trailAge / SkyAircraftFlight.w));
            float release = smoothstep(0.10, 0.41, trailAge) * smoothstep(0.0, 4.0, emittedAt)
                * (1.0 - smoothstep(SkyAircraftShape.z - 4.0, SkyAircraftShape.z, emittedAt));
            float variation = lerp(0.64, 1.0, 0.72 * turbulence + 0.28 * grain);
            sky = lerp(sky, float3(0.96, 0.97, 0.99), daylight * cloud * visibility * release * variation);
        }
    }

    float size = SkyAircraftShape.x;
    [branch]
    if (SkyAircraftShape.y > 0.0 && all(abs(local) < size + footprint))
    {
        float2 p = local / size;
        float x = abs(p.x), z = p.y;
        float edge = footprint / size;
        float body = 0.057 - length(float2(x, max(abs(z + 0.014) - 0.436, 0.0)));
        float wingFront = 0.187 - 0.63 * x;
        float wingBack = -0.125 - 0.28 * x;
        float wings = min(0.47 - x, min(wingFront - z, z - wingBack));
        float tail = min(0.19 - x, min(-0.29 - 0.62 * x - z, z + 0.445 + 0.16 * x));
        float engines = 0.043 - length(float2(x - 0.17, max(abs(z - 0.032) - 0.054, 0.0)));
        float shape = max(max(body, wings), max(tail, engines));
        float coverage = smoothstep(-edge, edge, shape);
        float whitePaint = smoothstep(-edge, edge, body);
        float intake = smoothstep(-edge, edge, engines) * smoothstep(0.04, 0.11, z);
        float3 underside = lerp(float3(0.68, 0.73, 0.80), float3(0.98, 0.98, 0.96), whitePaint);
        underside = lerp(underside, float3(0.27, 0.35, 0.45), intake * 0.54);
        sky = lerp(sky, underside, coverage * daylight * SkyAircraftShape.y);
    }
}

float sunStreak(float2 offset, float2 axis, float2 lengthPerSide, float aa)
{
    const float along = dot(offset, axis);
    const float across = dot(offset, float2(-axis.y, axis.x));
    const float lengthLimit = along >= 0.0 ? lengthPerSide.x : lengthPerSide.y;
    const float width = 0.0024 + abs(along) * 0.010 + aa * 0.55;
    const float profile = across / width;
    return exp2(-1.8 * profile * profile) * (1.0 - smoothstep(lengthLimit * 0.32, lengthLimit, abs(along)));
}

float3 sunOptics(float3 ray, float3 right, float angle, float aa, float transmission)
{
    if (angle > 0.36 || SkySummerLighting.z <= 0.0 || transmission <= 0.005)
        return 0.0;
    // カメラの上下を基準に、長さの異なる細い光条と柔らかな白い光輪を重ねる。
    const float3 up = cross(SkySun.xyz, right);
    const float2 offset = float2(dot(ray, right), dot(ray, up));
    const float radius2 = angle * angle;
    const float halo = 1.02 * exp2(-490.0 * radius2) + 0.18 * exp2(-36.0 * radius2);
    const float rays = sunStreak(offset, float2(0.966, 0.259), float2(0.28, 0.21), aa) * 0.17
        + sunStreak(offset, float2(0.707, 0.707), float2(0.18, 0.26), aa) * 0.18
        + sunStreak(offset, float2(0.035, 0.999), float2(0.24, 0.31), aa) * 0.21
        + sunStreak(offset, float2(-0.766, 0.643), float2(0.31, 0.20), aa) * 0.19;
    const float light = halo * sqrt(transmission)
        + rays * smoothstep(0.10, 0.83, transmission) * smoothstep(0.018, 0.052, angle);
    return float3(1.0, 0.975, 0.93) * light * SkySummerLighting.z * (1.0 - smoothstep(0.30, 0.36, angle));
}

float4 main(float4 position : SV_POSITION, float3 viewRay : TEXCOORD0,
    nointerpolation float sunTransmission : TEXCOORD1, nointerpolation float3 sunRight : TEXCOORD2) : SV_Target
{
    float3 ray = normalize(viewRay);
    float3 rayDx = ddx(ray), rayDy = ddy(ray);
    float aa = max(length(abs(rayDx) + abs(rayDy)), 0.0005);
    const bool rural = ruralLabLighting();
    if (rural && FogSettings.w <= 0.5) return float4(0.16, 0.33, 0.58, 1.0);
    float3 color = clearSky(ray);

    float sunAngle = length(ray - SkySun.xyz);
    float disc = 1.0 - smoothstep(0.010 - aa, 0.010 + aa, sunAngle);
    float horizon = smoothstep(-0.012, 0.012, ray.y);
    float3 sun = lerp(float3(1.10, 0.50, 0.24), float3(1.16, 1.07, 0.83), smoothstep(0.0, 0.32, SkySun.y));
    const float sunGain = rural && SkyCycle.x >= 0.35 ? SkySummerLighting.z : 1.0;
    color += sun * disc * horizon * smoothstep(-0.050, -0.003, SkySun.y) * sunGain;
    color += sun * exp2(-sunAngle * 35.0) * 0.28 * smoothstep(-0.09, 0.09, SkySun.y) * sunGain;
    // 高い太陽の周囲に白い散乱光を足す。雲の合成より先に描き、雲の後ろに隠す。担当:ozawa souma        日付:2026/11/29
    const float glare = exp2(-sunAngle * 86.0) * 0.38 + exp2(-sunAngle * 15.0) * 0.11;
    color += float3(1.0, 0.95, 0.83) * glare * SkySummerLighting.x * horizon * sunGain;

    [branch]
    if (SkyCycle.x < 0.28 && ray.y > 0.015)
    {
        float3 equatorial = equatorialDirection(ray);
        float darkness = (1.0 - smoothstep(0.0, 0.28, SkyCycle.x)) * smoothstep(0.015, 0.22, ray.y);
        float transmission = 1.0 - 0.65 * exp2(-ray.y * 6.1);
        float moonGlare = pow(saturate(dot(ray, SkyMoon.xyz)), 70.0) * SkyMoon.w;
        color += (catalogStars(equatorial, equatorialDirection(rayDx), equatorialDirection(rayDy), ray.y)
            + milkyWay(equatorial) * transmission)
            * darkness * transmission * (1.0 - 0.48 * moonGlare);
    }

    const float moonRadius = 0.011;
    float moonAngle = length(ray - SkyMoon.xyz);
    float moonDisc = 1.0 - smoothstep(moonRadius - aa, moonRadius + aa, moonAngle);
    [branch]
    if (moonDisc > 0.0 && SkyMoon.w > 0.0)
        color = lerp(color, moonSurface(ray, moonRadius), moonDisc * horizon * SkyMoon.w);

    compositeDaytimeAircraft(color, ray, aa);
    color = coverWithClouds(color, ray, CameraPosition.xyz, false);
    if (rural)
    {
        // 空の表示色を線形へ戻し、白い部分の強さを HDR のブルームへ渡す。
        const float3 optics = sunOptics(ray, sunRight, sunAngle, aa, sunTransmission) * horizon;
        return float4(srgbToLinear(max(color, 0.0)) * lerp(0.97, 1.25, SkyCycle.x) + optics, 1.0);
    }
    return float4(saturate(color), 1.0);
}
