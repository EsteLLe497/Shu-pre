#ifndef SKY_COLOR_HLSLI
#define SKY_COLOR_HLSLI

#include "SkyFrame.hlsli"
#include "LabLighting.hlsli"

Texture2D<float2> SummerMilkyWay : register(t20);
SamplerState SummerStarSampler : register(s6);

float3 milkyWay(float3 equatorial)
{
    // ESO/S. Brunier's panorama is north up, with Galactic longitude zero at the center and increasing left.
    const float3 pole = float3(-0.86766615, 0.45598378, -0.19807637);
    const float3 center = float3(-0.05487564, -0.48383496, -0.87343712);
    const float3 east = float3(0.49410943, 0.74698225, -0.44482961);
    float latitude = asin(clamp(dot(equatorial, pole), -1.0, 1.0));
    float longitude = atan2(dot(equatorial, east), dot(equatorial, center));
    float2 uv = float2(0.5 - longitude * 0.15915494, 0.5 - latitude * 0.31830989);
    float2 dust = SummerMilkyWay.SampleLevel(SummerStarSampler, uv, 0);
    float warmth = smoothstep(0.28, 0.66, dust.y / max(0.002, dust.x));
    const float3 tint = lerp(float3(0.86, 0.91, 1.0), float3(1.0, 0.96, 0.88), warmth);
    const float glow = 0.24 * dust.x / (1.0 + 1.25 * dust.x);
    return glow * tint * (1.0 - 0.30 * SkyMoon.w);
}

float skyHash(float2 coordinate)
{
    float3 p = frac(coordinate.xyx * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}

float skyNoise(float2 coordinate)
{
    float2 cell = floor(coordinate), f = frac(coordinate);
    float2 w = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(skyHash(cell), skyHash(cell + float2(1, 0)), w.x),
        lerp(skyHash(cell + float2(0, 1)), skyHash(cell + 1.0), w.x), w.y);
}

float3 summerDaySky(float3 direction)
{
    const float elevation = saturate(direction.y);
    const float distantAir = 0.72 * exp2(-elevation * 12.0) + 0.28 * exp2(-elevation * 3.6);
    const float clarity = SkySummerLighting.w;
    const float3 blue = lerp(float3(0.060, 0.171, 0.414), float3(0.046, 0.159, 0.385), clarity);
    const float3 horizon = lerp(float3(0.44, 0.61, 0.75), float3(0.36, 0.54, 0.70), clarity);
    const float scatterAngle = dot(direction, SkySun.xyz);
    const float sunward = saturate(scatterAngle);
    const float rayleighPhase = 0.89 + 0.19 * scatterAngle * scatterAngle;
    const float forwardScatter = (0.015 * pow(sunward, 4.0) + 0.077 * pow(sunward, 28.0))
        * SkySummerLighting.z * visibleSolarFeatures();
    return linearToSrgb(lerp(blue * rayleighPhase, horizon, distantAir) + float3(1.0, 0.94, 0.85) * forwardScatter);
}

float3 clearSky(float3 direction)
{
    float height = max(0.0, direction.y);
    float horizon = exp2(-height * 7.2);
    float3 day = lerp(float3(0.045, 0.28, 0.66), float3(0.63, 0.81, 0.91), horizon);
    // 薄い青白さを地平線に残し、天頂の青との違いを出す。担当:ozawa souma        日付:2026/11/29
    const float3 summerDay = lerp(float3(0.045, 0.33, 0.75), summerHorizonTint(), exp2(-height * 8.4));
    day = lerp(day, summerDay, saturate(SkySummerLighting.x));
    const float3 townDay = lerp(float3(0.39, 0.48, 0.60), summerHorizonTint(), exp2(-height * 4.2));
    day = lerp(day, townDay, SkySummerLighting.y);
    float3 night = lerp(float3(0.045, 0.059, 0.091), float3(0.14, 0.19, 0.27), exp2(-height * 4.8));
    float sunFacing = saturate(0.48 + 0.52 * dot(direction, SkySun.xyz));
    float glow = pow(sunFacing, 4.0);
    float3 color = lerp(night, day, SkyCycle.x);
    float3 dusk = horizon * lerp(float3(0.26, 0.21, 0.29), float3(0.99, 0.42, 0.17), glow);
    color = lerp(color, dusk + float3(0.055, 0.07, 0.095), SkyCycle.y * horizon * 0.82);
    color += float3(0.30, 0.23, 0.14) * pow(sunFacing, 11.0) * SkySun.w * visibleSolarFeatures();
    // 日中の空の色も Lab の大気と揃え、太陽の周辺が黄灰色だけになるのを抑える。
    if (ruralLabLighting())
        color = lerp(color, linearToSrgb(skyGradient(direction)), smoothstep(0.35, 0.86, SkyCycle.x));
    // 晴れた夏空では、白さを地平線付近に残し、見上げると深い青が出る。
    const float3 clearSummer = lerp(float3(0.052, 0.224, 0.535), float3(0.46, 0.66, 0.79),
        exp2(-height * 12.0));
    const float3 sunScatter = float3(0.10, 0.092, 0.074) * pow(saturate(dot(direction, SkySun.xyz)), 18.0)
        * SkySummerLighting.z * visibleSolarFeatures();
    color = lerp(color, linearToSrgb(clearSummer + sunScatter), SkySummerLighting.w);
    const float photographicDay = photographicDaylight();
    [branch]
    if (photographicDay > 0.0) color = lerp(color, summerDaySky(direction), photographicDay);
    // Horizon-directed scattering at dawn and dusk. The day palette is
    // retained near noon; dawn and dusk never tint the entire sky uniformly.
    if (SkyWeatherMotion.y > 0.5 && SkySolarAtmosphere.z > 0.001)
    {
        const float morning = SkySolarAtmosphere.x;
        const float twilightGlow = SkySolarAtmosphere.z * (1.0 - 0.86 * SkyWeather.x);
        const float facing = saturate(0.5 + 0.5 * dot(direction, SkySun.xyz));
        const float sunward = pow(facing, 3.6);
        const float lowerSky = exp2(-height * 2.9);
        const float horizonGlow = exp2(-height * 5.4);
        const float3 zenith = lerp(float3(0.19, 0.26, 0.46), float3(0.22, 0.35, 0.56), morning);
        const float3 antiSolar = lerp(float3(0.62, 0.35, 0.46), float3(0.60, 0.49, 0.57), morning);
        const float3 warm = lerp(float3(1.0, 0.46, 0.20), float3(1.0, 0.71, 0.43), morning);
        const float3 upperWarm = lerp(float3(1.0, 0.49, 0.30), float3(1.0, 0.73, 0.57), morning);
        float3 band = lerp(antiSolar, lerp(upperWarm, warm, horizonGlow), sunward);
        float3 twilightSky = lerp(zenith, band, lowerSky);
        twilightSky += float3(0.14, 0.065, 0.012) * sunward * horizonGlow;
        const float nightFade = smoothstep(-0.23, -0.105, SkySun.y);
        const float tint = twilightGlow * nightFade * lerp(0.56, 0.98, lowerSky);
        color = lerp(color, twilightSky, tint);
    }
    const float moonFacing = saturate(dot(direction, SkyMoon.xyz));
    const float moonHalo = 0.032 * pow(moonFacing, 180.0) + 0.045 * pow(moonFacing, 1800.0);
    color += float3(0.92, 0.96, 1.0) * moonHalo * SkyMoon.w;
    float below = smoothstep(-0.48, 0.0, direction.y);
    return lerp(lerp(float3(0.016, 0.024, 0.033), float3(0.31, 0.40, 0.45), SkyCycle.x), color, below);
}

float3 ruralSolarDisc(float3 direction, float aa)
{
    // The solar disc remains a single direction-dependent object throughout
    // the whole day. Render it before clouds so they really occlude it.
    const float angle = length(direction - SkySun.xyz);
    const float golden = SkySolarAtmosphere.y;
    const float radius = lerp(0.0090, 0.0106, golden);
    const float disc = 1.0 - smoothstep(radius - aa, radius + aa, angle);
    const float clipHorizon = smoothstep(-0.0025, 0.0015, direction.y);
    const float visibility = smoothstep(-radius, 0.005, SkySun.y)
        * visibleSolarFeatures() * (1.0 - smoothstep(0.25, 0.94, SkyWeather.x));
    const float3 gold = lerp(float3(2.20, 0.78, 0.23), float3(2.35, 1.48, 0.57), SkySolarAtmosphere.x);
    const float3 core = lerp(float3(1.75, 1.68, 1.50), gold, golden);
    const float aura = 0.29 * exp2(-angle * 43.0) + 0.105 * exp2(-angle * 12.0);
    const float3 scatter = lerp(float3(1.0, 0.94, 0.82), float3(1.0, 0.57, 0.25), golden);
    return (core * disc + scatter * aura) * clipHorizon * visibility;
}
#include "SummerClouds.hlsli"
#include "WeatherClouds.hlsli"

float cirrusOpacity(float3 direction, float3 observer)
{
    // Project onto a high cloud layer. The crosswind scale stretches the ice streaks.
    const float layerHeight = 2200.0;
    const float travel = max(0.0, layerHeight - observer.y) / max(0.07, direction.y);
    const float3 cloudPoint = inCloudSpace(observer + direction * travel);
    const float2 cloudWind = inCloudSpace(float3(SkyCloudTracks.z, 0.0, SkyCloudTracks.w)).xz;
    const float2 drift = SkyWeatherMotion.y > 0.5
        ? -cloudWind * float2(0.00115, 0.00195) : SkyCycle.z * float2(-0.0021, 0.0006);
    float2 uv = cloudPoint.xz * float2(0.00115, 0.00195) + drift;
    const float2 warp = float2(skyNoise(uv * 0.55 + float2(7.5, 2.6)), skyNoise(uv * 0.67 + 19.3));
    uv += (warp - 0.5) * float2(0.85, 1.48);
    const float groups = skyNoise(uv * float2(0.38, 0.31) + float2(1.7, 5.1));
    const float threads = 0.53 * skyNoise(uv) + 0.30 * skyNoise(uv * float2(2.2, 2.8) + 12.1)
        + 0.17 * skyNoise(uv * 5.3 - 4.6);
    return smoothstep(0.46, 0.76, groups) * smoothstep(0.44, 0.77, threads)
        * smoothstep(0.08, 0.33, direction.y) * 0.16;
}

float3 coverWithClouds(float3 color, float3 direction, float3 observer, bool reflection)
{
    const float day = photographicDaylight();
    const bool persistent = SkyWeatherMotion.y > 0.5;
    if (!persistent && SkySummerLighting.y > 0.0 && direction.y > 0.0 && day < 1.0)
    {
        // 積雲の奥にも薄い雲を重ね、町から見上げた空の明るさに幅を持たせる。
        const float2 drift = SkyWeatherMotion.y > 0.5 ? -SkyWeatherWind.zw * 0.0024 : SkyCycle.z * float2(0.0012, -0.0008);
        const float2 uv = direction.xz / (direction.y + 0.34) * 2.4 + drift;
        const float veil = skyNoise(uv) * 0.72 + skyNoise(uv * 2.25 + 7.3) * 0.28;
        const float strength = lerp(0.58, 0.10, SkySummerLighting.w);
        color = lerp(color, float3(0.79, 0.79, 0.77),
            smoothstep(0.24, 0.77, veil) * smoothstep(0.0, 0.14, direction.y) * strength * SkySummerLighting.y * (1.0 - day));
    }
    [branch]
    if ((persistent || day > 0.0) && direction.y > 0.055)
    {
        const float cirrus = persistent ? SkyCloudClimate.z * (1.0 - 0.78 * SkyWeather.x) : day;
        const float opacity = cirrusOpacity(direction, observer) * cirrus;
        const float3 nightCirrus = float3(0.053, 0.071, 0.102);
        const float3 dayCirrus = lerp(float3(0.96, 0.65, 0.45), float3(0.91, 0.94, 0.97),
            smoothstep(0.02, 0.30, SkySun.y));
        float3 cirrusColor = persistent ? lerp(nightCirrus, dayCirrus, SkyCycle.x) : float3(0.91, 0.94, 0.97);
        if (persistent)
        {
            const float sunward = pow(saturate(0.45 + 0.55 * dot(direction, SkySun.xyz)), 3.0);
            const float3 pink = lerp(float3(0.94, 0.45, 0.38), float3(1.0, 0.69, 0.55), SkySolarAtmosphere.x);
            cirrusColor = lerp(cirrusColor, pink, SkySolarAtmosphere.z * (0.28 + 0.70 * sunward) * (1.0 - SkyWeather.x));
        }
        color = lerp(color, cirrusColor, opacity * (persistent ? 1.0 : visibleSolarFeatures()));
    }
    const float fairWeather = fairCumulusWeight();
    float4 cloud = 0.0;
    [branch]
    if (fairWeather > 0.001)
    {
        cloud = fairWeatherCumulus(direction, observer, reflection) * fairWeather;
        cloud.rgb = linearToSrgb(cloud.rgb / max(cloud.a, 0.0001)) * cloud.a;
    }
    [branch]
    if (fairWeather < 0.999 && SkyWeather.x < 0.985)
        cloud += summerClouds(direction, observer, reflection)
            * (1.0 - fairWeather) * (1.0 - smoothstep(0.65, 0.985, SkyWeather.x));
    const float3 composite = color * (1.0 - cloud.a) + cloud.rgb;
    [branch]
    if ((persistent || day > 0.0) && cloud.a > 0.001)
    {
        const float3 cloudColor = cloud.rgb / cloud.a;
        const float3 linearComposite = lerp(srgbToLinear(color), srgbToLinear(cloudColor), cloud.a);
        color = lerp(composite, linearToSrgb(linearComposite), persistent ? 1.0 : day);
    }
    else color = composite;

    // Low, thin clouds have their own height and wind, in front of the larger volumes.
    const float layerHeight = 132.0;
    [branch]
    if ((persistent ? SkyCloudClimate.w > 0.003 : SkyCycle.x < 0.35) && direction.y > 0.06 && observer.y < layerHeight)
    {
        float distanceToLayer = (layerHeight - observer.y) / direction.y;
        float2 drift = persistent ? -SkyWeatherClouds.xy * float2(0.011, 0.015)
            : float2(-0.025, 0.014) * SkyCycle.z;
        float2 uv = (observer.xz + direction.xz * distanceToLayer) * float2(0.011, 0.015) + drift;
        float wisps = 0.68 * skyNoise(uv) + 0.23 * skyNoise(uv * 2.4 + 12.8)
            + 0.09 * skyNoise(uv * 5.0 - 9.1);
        const float lowCloud = persistent ? SkyCloudClimate.w : (1.0 - smoothstep(0.0, 0.35, SkyCycle.x));
        float opacity = smoothstep(0.51, 0.82, wisps) * smoothstep(0.06, 0.30, direction.y) * lowCloud * 0.60;
        float moonward = pow(saturate(dot(direction, SkyMoon.xyz)), 8.0) * SkyMoon.w;
        float3 scattering = float3(0.029, 0.046, 0.087) + float3(0.17, 0.19, 0.23) * moonward;
        if (persistent)
        {
            const float3 morning = lerp(float3(0.86, 0.71, 0.62), float3(0.78, 0.82, 0.86),
                smoothstep(0.03, 0.35, SkySun.y));
            scattering = lerp(scattering, morning, SkyCycle.x);
        }
        color = lerp(color, scattering, opacity);
    }
    return compositeWeatherClouds(color, direction, observer, reflection);
}

float3 reflectedSkyColor(float3 direction, float3 observer)
{
    float3 color = lerp(float3(0.41, 0.48, 0.51), float3(0.10, 0.26, 0.49), saturate(direction.y));
    [branch]
    if (SkyCycle.w > 0.0)
    {
        color = clearSky(direction);
        if (SkyWeatherMotion.y > 0.5) color += ruralSolarDisc(direction, 0.002);
        [branch]
        if (nightSkyVisibility().z > 0.001 && direction.y > 0.02)
        {
            float visibility = nightSkyVisibility().z * smoothstep(0.02, 0.32, direction.y);
            color += milkyWay(skyEquatorialDirection(direction)) * visibility * 0.45;
        }
        color = coverWithClouds(color, direction, observer, true);
    }
    return color;
}

#endif
