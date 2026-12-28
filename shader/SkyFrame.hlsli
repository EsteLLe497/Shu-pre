#ifndef SKY_FRAME_HLSLI
#define SKY_FRAME_HLSLI

cbuffer SkyFrame : register(b13)
{
    float4 SkySun;    // xyz: toward the sun, w: direct sunlight strength
    float4 SkyMoon;   // xyz: toward the moon, w: visible moonlight
    float4 SkyCycle;  // daylight, twilight, cloud travel time, active
    float4 SkyCloudWind; // inverse wind rotation cos/sin, density available, title field sunset blend
    float4 SkySidereal;  // sidereal cosine and sine, latitude sine and cosine
    float4 SkyAircraftRoute;   // heading XZ, altitude, cross-track offset
    float4 SkyAircraftFlight;  // along-track position, speed, age, trail lifetime
    float4 SkyAircraftShape;   // length, visibility, flight duration, unused
    float4 SkySummerLighting;  // x: 日差し、y: 田舎町の色調、z: 光輪と光条、w: 夏空の澄み具合
    float4 SkyOrientation; // scene yaw cosine and sine, lunar albedo available, daylight sky style
    float4 SkyMeteorStart; // unit direction, brightness
    float4 SkyMeteorPath; // tangent direction, distance traveled in radians
    float4 SkyViewport; // inverse render size, title solar bloom intensity and spread
    float4 SkyWeather; // cloud cover, rain, storm, lightning intensity
    float4 SkyWeatherWind; // wind velocity XZ, accumulated wind drift XZ
    float4 SkyWeatherMotion; // weather time, system enabled, ground wetness, standing water
    float4 SkyLightning; // strike direction XZ and shape seed
    float4 SkyWeatherClouds; // low cloud drift XZ, wind strength, reserved
    float4 SkyCloudClimate; // humidity, convection, cirrus coverage, stratus coverage
    float4 SkyCloudTracks; // cumulus drift XZ, cirrus drift XZ
    float4 SkyCloudCells[20]; // horizontal scale, vertical scale, density, development
    float4 SkySolarAtmosphere; // dawn, golden hour, twilight glow, direct sun
};

// Local horizon -> fixed equatorial atlas, and its inverse. Share this
// transform between the star catalog, Milky Way, and constellation guides.
float3 skyEquatorialDirection(float3 ray)
{
    ray.xz = float2(SkyOrientation.x * ray.x - SkyOrientation.y * ray.z,
        SkyOrientation.y * ray.x + SkyOrientation.x * ray.z);
    const float meridian = ray.y * SkySidereal.w - ray.z * SkySidereal.z;
    const float polar = ray.y * SkySidereal.z + ray.z * SkySidereal.w;
    return float3(meridian * SkySidereal.x - ray.x * SkySidereal.y,
        polar, meridian * SkySidereal.y + ray.x * SkySidereal.x);
}

float3 skyWorldDirection(float3 equatorial)
{
    const float meridian = equatorial.x * SkySidereal.x + equatorial.z * SkySidereal.y;
    const float east = equatorial.z * SkySidereal.x - equatorial.x * SkySidereal.y;
    const float up = meridian * SkySidereal.w + equatorial.y * SkySidereal.z;
    const float north = equatorial.y * SkySidereal.w - meridian * SkySidereal.z;
    return float3(east * SkyOrientation.x + north * SkyOrientation.y, up,
        north * SkyOrientation.x - east * SkyOrientation.y);
}

// Solar altitude controls twilight visibility. Faint stars, galactic dust,
// and then the brightest stars fade as the sky brightens (and vice versa).
// Keep the existing art-directed daylight fade in non-rural scenes.
// x: faint stars, y: bright stars, z: Milky Way.
float3 nightSkyVisibility()
{
    if (SkyWeatherMotion.y <= 0.5)
    {
        const float night = 1.0 - smoothstep(0.0, 0.28, SkyCycle.x);
        return float3(night, night, night);
    }
    const float altitude = SkySun.y;
    return 1.0 - float3(
        smoothstep(-0.309017, -0.173648, altitude), // -18 to -10 degrees
        smoothstep(-0.207912, -0.087156, altitude), // -12 to -5 degrees
        smoothstep(-0.325568, -0.224951, altitude)); // -19 to -13 degrees
}

float visibleSolarFeatures()
{
    // Precipitation begins rendering at 0.015. Block the disc and its optics before that point.
    return 1.0 - smoothstep(0.0, 0.014, SkyWeather.y);
}

float photographicDaylight()
{
    return SkyOrientation.w * smoothstep(0.38, 0.90, SkyCycle.x);
}

float3 skySceneTint()
{
    float3 tint = lerp(float3(0.34, 0.41, 0.56), 1.0, SkyCycle.x);
    tint += SkyCycle.y * float3(0.18, 0.085, 0.015);
    return lerp(1.0, tint, SkyCycle.w);
}

// 遠景と地平線の霞を同じ色にする。担当:ozawa souma        日付:2026/11/29
float3 summerHorizonTint()
{
    return lerp(float3(0.65, 0.80, 0.91), float3(0.69, 0.73, 0.77), SkySummerLighting.y);
}

void applyRuralAir(inout float3 color, float3 eye, float3 world)
{
    [branch]
    if (SkyCycle.w <= 0.0 || (SkySummerLighting.x <= 0.0 && SkyCycle.x >= 0.35))
        return;

    const float3 offset = world - eye;
    const float distanceInAir = length(offset);
    const float altitude = max(0.0, (world.y + eye.y) * 0.5);
    const float3 ray = offset / max(distanceInAir, 0.001);
    if (SkySummerLighting.x > 0.0)
    {
        const float town = SkySummerLighting.y;
        const float density = exp2(-altitude / lerp(90.0, 66.0, town));
        const float depth = max(0.0, distanceInAir - 38.0) * density * lerp(0.0039, 0.0028, town)
            * SkySummerLighting.x;
        const float sunward = saturate(dot(ray, SkySun.xyz));
        // 山の緑を残し、谷に溜まる霞だけを青灰色にする。
        const float3 air = lerp(summerHorizonTint(), float3(0.42, 0.49, 0.53), town * 0.72);
        const float3 scattering = air + float3(0.15, 0.12, 0.08) * pow(sunward, 6.0);
        color = lerp(color, scattering, 1.0 - exp2(-depth));
        return;
    }

    // 夜は従来どおり、低い場所に月明かりの薄い霞を残す。
    const float density = exp2(-altitude / 55.0);
    const float depth = max(0.0, distanceInAir - 18.0) * 0.0068 * density;
    const float haze = (1.0 - exp2(-depth)) * (1.0 - smoothstep(0.0, 0.35, SkyCycle.x));
    const float moonward = saturate(dot(ray, SkyMoon.xyz));
    const float3 scattering = float3(0.105, 0.151, 0.245)
        + float3(0.042, 0.058, 0.086) * pow(moonward, 5.0) * SkyMoon.w;
    color = lerp(color, scattering, haze);
}

#endif
