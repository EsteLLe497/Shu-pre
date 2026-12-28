#include "common.hlsl"
#include "SkyColor.hlsli"
#include "LabLighting.hlsli"
#include "TitleFieldSunset.hlsli"

Texture2D<uint4> SummerStars : register(t19);
Texture2D<float4> LunarAlbedo : register(t21);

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
    // Second-magnitude stars start around 0.45 in the packed catalog.
    const float prominence = smoothstep(0.40, 0.56, intensity);
    float sigma = lerp(0.63, 0.99, smoothstep(0.12, 0.80, intensity)) * (1.0 + 0.16 * prominence);
    float core = exp2(-0.72135 * radiusSquared / (sigma * sigma));
    float bright = smoothstep(0.34, 0.90, intensity);
    float halo = bright * (0.15 * exp2(-0.19 * radiusSquared) + 0.030 * exp2(-0.033 * radiusSquared));
    // The soft flare is reserved for the very brightest stars.
    float2 distanceInPixels = abs(offset);
    float diffraction = 0.055 * smoothstep(0.80, 0.98, intensity)
        * exp2(-6.9 * min(distanceInPixels.x, distanceInPixels.y) - 0.57 * max(distanceInPixels.x, distanceInPixels.y));
    float falloff = 1.0 - smoothstep(64.0, 110.0, radiusSquared);

    // The packed catalog temperature runs from cool red-orange to hot blue-white.
    float3 color = lerp(float3(1.0, 0.61, 0.40), float3(1.0, 0.98, 0.95), smoothstep(0.02, 0.51, temperature));
    color = lerp(color, float3(0.70, 0.84, 1.0), smoothstep(0.49, 0.72, temperature));
    float shimmer = 1.0;
    [branch]
    if (intensity > 0.20)
    {
        float strength = lerp(0.17, 0.057, smoothstep(0.08, 0.82, altitude)) * smoothstep(0.20, 0.48, intensity);
        float waveA = sin(SkyCycle.z * 3.5 + dot(direction, float3(103.7, -91.3, 124.1)));
        float waveB = sin(SkyCycle.z * 6.1 + dot(direction, float3(-134.2, 68.5, 211.3)));
        shimmer += strength * (0.67 * waveA + 0.33 * waveB);
    }
    // Bring faint points above the background while keeping the brightest cores below clipping.
    const float peak = 0.82 * intensity / (0.30 + 0.70 * intensity);
    const float coreGain = 1.0 + prominence * lerp(0.08, 0.02, bright);
    return color * (core * peak * coreGain + (halo + diffraction) * intensity) * shimmer * falloff;
}

float3 catalogStars(float3 equatorial, float3 dx, float3 dy, float altitude, float2 twilightVisibility)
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
        const float visible = lerp(twilightVisibility.x, twilightVisibility.y, smoothstep(0.30, 0.85, intensity));
        light += starLight(offset, direction, intensity, temperature, altitude) * visible;
    }
    return light * lerp(1.0, float3(1.0, 0.88, 0.71), exp2(-max(0.0, altitude) * 8.5));
}

float3 moonSurface(float3 ray, float radius, float footprint)
{
    const float3 celestialNorth = float3(SkyOrientation.y * SkySidereal.w, SkySidereal.z, SkyOrientation.x * SkySidereal.w);
    const float3 right = normalize(cross(celestialNorth, SkyMoon.xyz));
    const float3 up = cross(SkyMoon.xyz, right);
    const float2 disk = float2(dot(ray, right), dot(ray, up)) / radius;
    const float3 normal = normalize(float3(disk, sqrt(saturate(1.0 - dot(disk, disk)))));

    float3 albedo = 0.63;
    [branch]
    if (SkyOrientation.z > 0.5)
    {
        const float2 uv = float2(0.5 + atan2(normal.x, max(normal.z, 1e-5)) / (2.0 * 3.14159265),
            0.5 - asin(clamp(normal.y, -1.0, 1.0)) / 3.14159265);
        // Filter the near-side map at the apparent size of the lunar disc.
        const float mip = max(0.0, log2(footprint * (1024.0 / (2.0 * 3.14159265)) / radius));
        albedo = LunarAlbedo.SampleLevel(SummerStarSampler, uv, mip).rgb;
    }
    const float limb = lerp(0.86, 1.0, smoothstep(0.0, 0.75, normal.z));
    const float lighting = 0.92 + 0.08 * saturate(dot(normal, float3(-0.14, 0.12, 0.98)));
    const float3 atmosphere = lerp(float3(1.0, 0.82, 0.65), float3(1.0, 0.985, 0.965),
        smoothstep(0.015, 0.36, SkyMoon.y));
    return lerp(0.16, 1.05, albedo) * atmosphere * limb * lighting;
}

float3 shootingStar(float3 ray, float footprint)
{
    const float3 start = SkyMeteorStart.xyz;
    const float3 forward = SkyMeteorPath.xyz;
    const float head = SkyMeteorPath.w;
    const float behind = head - atan2(dot(ray, forward), dot(ray, start));
    const float trailLength = min(head, 0.090);
    float intensity = 0.0;
    [branch]
    if (behind >= -3.0 * footprint && behind <= trailLength + footprint)
    {
        const float width = max(0.00038, 0.50 * footprint);
        const float offset = dot(ray, cross(start, forward)) / width;
        const float profile = exp2(-1.9 * offset * offset);
        const float tail = smoothstep(-footprint, footprint, behind) * (1.0 - smoothstep(0.0, trailLength, behind));
        const float spark = exp2(-1.25 * (behind / width) * (behind / width));
        intensity = profile * SkyMeteorStart.w * (0.72 * spark + 0.45 * tail * tail);
    }
    return float3(1.0, 0.93, 0.84) * intensity;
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
        + rays * smoothstep(0.10, 0.83, transmission) * smoothstep(0.018, 0.052, angle)
            * lerp(1.0, 0.19, photographicDaylight());
    const float3 tint = SkyWeatherMotion.y > 0.5
        ? lerp(float3(1.0, 0.975, 0.93), float3(1.0, 0.59, 0.27), SkySolarAtmosphere.y)
        : float3(1.0, 0.975, 0.93);
    return tint * light * SkySummerLighting.z * (1.0 - smoothstep(0.30, 0.36, angle));
}

float lightningBolt(float3 ray, float aa)
{
    const float2 axis = SkyLightning.xy;
    if (dot(ray.xz, axis) < 0.87 || ray.y < 0.055 || ray.y > 0.53) return 0.0;
    const float y = saturate((ray.y - 0.055) / 0.475);
    const float seed = SkyLightning.z * 71.0;
    const float bend = (skyNoise(float2(y * 8.0, seed)) - 0.5) * 0.12;
    const float zigzag = (skyNoise(float2(y * 23.0, seed + 12.0)) - 0.5) * 0.032;
    const float lateral = dot(ray.xz, float2(axis.y, -axis.x));
    const float center = bend + zigzag;
    const float width = 0.00095 + aa * 0.54;
    const float core = 1.0 - smoothstep(width * 0.35, width * 1.7, abs(lateral - center));
    const float branch = 1.0 - smoothstep(width * 0.13, width, abs(lateral - center - max(0.0, 0.60 - y) * 0.22));
    const float branchFade = smoothstep(0.12, 0.26, y) * (1.0 - smoothstep(0.49, 0.60, y));
    const float ends = smoothstep(0.0, 0.17, y) * (1.0 - smoothstep(0.72, 1.0, y));
    return max(core, branch * branchFade * 0.55) * ends * SkyWeather.w;
}

float4 main(float4 position : SV_POSITION, float3 viewRay : TEXCOORD0,
    nointerpolation float sunTransmission : TEXCOORD1, nointerpolation float3 sunRight : TEXCOORD2) : SV_Target
{
    float3 ray = normalize(viewRay);
    float3 rayDx = ddx(ray), rayDy = ddy(ray);
    float aa = max(length(abs(rayDx) + abs(rayDy)), 0.0005);
    [branch]
    if (SkyCloudWind.w >= 0.999)
    {
        const float angle = length(ray - SkySun.xyz);
        const float disc = 1.0 - smoothstep(0.008 - aa, 0.008 + aa, angle);
        // Feed the existing HDR bloom around the solar disc without raising the whole sky.
        const float visibility = smoothstep(-0.02, 0.025, SkySun.y);
        const float radius = angle / max(0.25, SkyViewport.w);
        const float aureole = exp2(-2400.0 * radius * radius);
        const float3 sun = (lerp(float3(1.0, 0.72, 0.31), float3(15.0, 9.6, 3.1), SkyViewport.z) * disc
            + SkyViewport.z * float3(2.8, 1.42, 0.38) * aureole) * visibility;
        return float4(fieldSunset(ray, 1.0) + sun, 1.0);
    }
    const bool rural = ruralLabLighting();
    if (rural && FogSettings.w <= 0.5) return float4(0.16, 0.33, 0.58, 1.0);
    float3 color = clearSky(ray);

    float sunAngle = length(ray - SkySun.xyz);
    float disc = 1.0 - smoothstep(0.010 - aa, 0.010 + aa, sunAngle);
    float horizon = smoothstep(-0.012, 0.012, ray.y);
    float3 sun = lerp(float3(1.10, 0.50, 0.24), float3(1.16, 1.07, 0.83), smoothstep(0.0, 0.32, SkySun.y));
    const float solarVisibility = visibleSolarFeatures();
    const float sunGain = (rural && SkyCycle.x >= 0.35 ? SkySummerLighting.z : 1.0) * solarVisibility;
    if (SkyWeatherMotion.y > 0.5)
        color += ruralSolarDisc(ray, aa * 0.72);
    else
    {
        color += sun * disc * horizon * smoothstep(-0.050, -0.003, SkySun.y) * sunGain;
        color += sun * exp2(-sunAngle * 35.0) * 0.28 * smoothstep(-0.09, 0.09, SkySun.y) * sunGain;
        // 高い太陽の周囲に白い散乱光を足す。雲の合成より先に描き、雲の後ろに隠す。担当:ozawa souma        日付:2026/11/29
        const float glare = exp2(-sunAngle * 86.0) * 0.38 + exp2(-sunAngle * 15.0) * 0.11;
        color += float3(1.0, 0.95, 0.83) * glare * SkySummerLighting.x * horizon * sunGain;
    }

    const float3 nightVisibility = nightSkyVisibility();
    [branch]
    if (nightVisibility.y > 0.001 && ray.y > 0.015)
    {
        float3 equatorial = skyEquatorialDirection(ray);
        float horizonVisibility = smoothstep(0.015, 0.22, ray.y);
        float transmission = 1.0 - 0.65 * exp2(-ray.y * 6.1);
        float moonGlare = pow(saturate(dot(ray, SkyMoon.xyz)), 70.0) * SkyMoon.w;
        const float visibility = horizonVisibility * transmission * (1.0 - 0.48 * moonGlare);
        color += catalogStars(equatorial, skyEquatorialDirection(rayDx), skyEquatorialDirection(rayDy), ray.y, nightVisibility.xy) * visibility;
        color += milkyWay(equatorial) * transmission * visibility * nightVisibility.z;
        [branch]
        if (SkyMeteorStart.w > 0.0 && dot(SkyMeteorStart.xyz, ray) >= 0.94)
            color += shootingStar(ray, aa) * visibility * nightVisibility.x;
    }

    const float moonRadius = 0.0075;
    float moonAngle = length(ray - SkyMoon.xyz);
    float moonDisc = 1.0 - smoothstep(moonRadius - aa, moonRadius + aa, moonAngle);
    [branch]
    if (moonDisc > 0.0 && SkyMoon.w > 0.0)
        color = lerp(color, moonSurface(ray, moonRadius, aa), moonDisc * horizon * SkyMoon.w);

    compositeDaytimeAircraft(color, ray, aa);
    color = coverWithClouds(color, ray, CameraPosition.xyz, false);
    if (rural && FogSettings.y > 0.0 && rainMistStrength() > 0.001)
        color = linearToSrgb(rainSkyHaze(srgbToLinear(color), ray));
    [branch]
    if (SkyWeather.w > 0.015)
        color += lightningBolt(ray, aa) * float3(0.89, 0.94, 1.0);
    if (rural)
    {
        // 空の表示色を線形へ戻し、白い部分の強さを HDR のブルームへ渡す。
        const float3 optics = solarVisibility > 0.0
            ? sunOptics(ray, sunRight, sunAngle, aa, sunTransmission) * (horizon * solarVisibility) : 0.0;
        return float4(srgbToLinear(max(color, 0.0)) * lerp(0.97, 1.25, SkyCycle.x) + optics, 1.0);
    }
    return float4(saturate(color), 1.0);
}
