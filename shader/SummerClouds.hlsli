#ifndef SUMMER_CLOUDS_HLSLI
#define SUMMER_CLOUDS_HLSLI

Texture3D<float4> SummerCloudDensity : register(t8);
SamplerState SummerCloudSampler : register(s4);

struct CloudVolume
{
    float3 center;
    float3 radius;
    int shape;
};

// These distant clouds share one wind direction. The red density channel
// contains the tall anvil cloud, green the rising towers, and blue smaller puffs.
// Alpha stores periodic cellular noise shared by the daylight clouds.
static const CloudVolume cloudVolumes[] =
{
    { float3(-2.6, 4.4, -3.5), float3(1.52, 0.79, 1.39), 2 },
    { float3( 3.6, 4.5,  2.4), float3(1.76, 0.95, 1.44), 2 },
    { float3(-3.1, 2.9, -6.0), float3(1.30, 0.67, 1.14), 2 },
    { float3( 0.7, 3.4, -8.1), float3(3.35, 3.13, 2.12), 0 },
    { float3(-8.2, 3.2,  1.6), float3(2.30, 2.58, 3.17), 1 },
    { float3(-8.8, 2.4, -3.6), float3(0.96, 0.68, 1.48), 2 },
    { float3( 8.5, 2.8, -1.1), float3(2.06, 2.10, 2.78), 1 },
    { float3(-3.5, 2.5,  9.1), float3(3.12, 1.63, 1.91), 2 },
    { float3( 3.6, 2.7, 10.4), float3(3.03, 1.75, 2.13), 1 }
};

// Close cumulus, taller mid-distance towers, and lower clouds along the horizon.
static const CloudVolume daylightVolumes[] =
{
    { float3(-2.8, 3.5, -4.6), float3(1.95, 1.10, 1.66), 2 },
    { float3( 3.5, 3.4,  3.4), float3(1.88, 1.21, 1.66), 2 },
    { float3(-4.3, 3.0, -6.6), float3(1.59, 0.91, 1.58), 2 },
    { float3( 0.6, 3.6,-10.0), float3(3.32, 2.93, 2.45), 0 },
    { float3(-8.8, 3.1,  2.7), float3(2.19, 2.23, 3.05), 1 },
    { float3(-9.9, 2.2, -5.5), float3(1.95, 0.83, 1.83), 2 },
    { float3( 8.9, 2.9, -1.6), float3(2.23, 2.10, 2.88), 1 },
    { float3(-4.3, 2.3, 10.2), float3(3.47, 1.38, 2.14), 2 },
    { float3( 4.6, 3.0, 11.8), float3(3.08, 2.32, 2.50), 1 },
    { float3( -4.4, 1.8, -15.2), float3(3.17, 1.24, 2.60), 2 },
    { float3(  7.2, 2.3, -19.0), float3(4.82, 1.93, 2.70), 1 },
    { float3(-17.2, 1.7,  -4.6), float3(3.37, 1.41, 3.82), 2 },
    { float3(-15.0, 1.9,   8.8), float3(3.52, 1.27, 4.50), 2 },
    { float3( 17.8, 1.7,   6.1), float3(3.12, 1.22, 4.11), 2 },
    { float3( 14.0, 1.6, -11.8), float3(3.46, 1.18, 3.44), 2 },
    { float3( -9.6, 2.1,  19.4), float3(5.37, 1.56, 3.72), 1 },
    { float3(  8.0, 1.8,  24.5), float3(5.11, 1.24, 3.55), 2 }
};

float3 inCloudSpace(float3 direction)
{
    return float3(
        direction.x * SkyCloudWind.x - direction.z * SkyCloudWind.y,
        direction.y,
        direction.x * SkyCloudWind.y + direction.z * SkyCloudWind.x);
}

float cloudDensity(float3 uv, int shape)
{
    return SummerCloudDensity.SampleLevel(SummerCloudSampler, uv, 0)[shape];
}

float cloudDetail(float3 uv, float3 offset, float density)
{
    // The noise volume repeats at its outer texel centers.
    const float3 detailUV = (0.5 + 79.0 * frac(uv * 2.25 + offset)) / 80.0;
    const float detail = SummerCloudDensity.SampleLevel(SummerCloudSampler, detailUV, 0).a;
    const float edge = smoothstep(0.005, 0.16, density) * (1.0 - smoothstep(0.42, 0.91, density));
    return saturate(density + (detail - 0.60) * 0.89 * edge);
}

float4 summerClouds(float3 direction, float3 observer, bool reflection)
{
    float4 cloud = 0.0;
    // On a fair-weather day, the convective clouds thin out around sunset.
    const float convection = smoothstep(-0.15, 0.11, SkySun.y);
    const float day = photographicDaylight();
    const int volumeCount = direction.y > 0.03 && SkyCloudWind.z > 0.0 && convection > 0.0
        ? (day > 0.0 && direction.y < 0.36 ? 17 : 9) : 0;

    float3 ray = inCloudSpace(direction);
    const float parallax = lerp(0.0075 * (1.0 - smoothstep(0.0, 0.45, SkyCycle.x)), 0.0012, day);
    float3 origin = inCloudSpace(observer * parallax);
    float3 inverseRay = (step(0.0, ray) * 2.0 - 1.0) / max(0.0001, abs(ray));
    float3 light = inCloudSpace(SkySun.y >= -0.025 ? SkySun.xyz : SkyMoon.xyz);
    float silver = pow(saturate(dot(direction, SkySun.xyz)), 8.0) * SkySun.w;
    const float backlit = pow(saturate(dot(direction, SkySun.xyz)), 24.0) * SkySummerLighting.z;
    float3 shade = lerp(float3(0.030, 0.043, 0.075), float3(0.43, 0.52, 0.65), SkyCycle.x);
    float3 lit = lerp(float3(0.09, 0.12, 0.18), float3(1.02, 1.01, 0.98), SkyCycle.x);
    shade = lerp(shade, float3(0.55, 0.65, 0.78), SkySummerLighting.w);
    lit = lerp(lit, float3(1.00, 0.58, 0.34), SkyCycle.y * 0.72);
    const float cloudOpacityScale = lerp(0.48, 1.0, SkyCycle.x) * convection * convection;

    [loop]
    for (int i = 0; i < volumeCount; ++i)
    {
        const CloudVolume photo = daylightVolumes[i];
        const CloudVolume original = cloudVolumes[min(i, 8)];
        const bool distant = i >= 9;
        const float3 center = distant ? photo.center : lerp(original.center, photo.center, day);
        const float3 radius = distant ? photo.radius
            : lerp(original.radius * lerp(1.0, 0.72, SkySummerLighting.w), photo.radius, day);
        const int shape = distant ? photo.shape : original.shape;
        float3 centerFromObserver = center - origin;
        float3 a = (centerFromObserver - radius) * inverseRay;
        float3 b = (centerFromObserver + radius) * inverseRay;
        float3 near = min(a, b), far = max(a, b);
        float entry = max(0.0, max(near.x, max(near.y, near.z)));
        float exit = min(far.x, min(far.y, far.z));
        [branch]
        if (exit <= entry) continue;

        const int steps = reflection ? 7 : (day > 0.0 && !distant ? 28 : 18);
        float stepLength = (exit - entry) / steps;
        float3 worldToVolume = 0.5 / radius;
        float3 uv = (ray * (entry + 0.5 * stepLength) - centerFromObserver) * worldToVolume + 0.5;
        float3 delta = ray * worldToVolume * stepLength;
        float3 lightStep = light * worldToVolume * 0.52;
        const float3 detailOffset = float3(0.37, 0.59, 0.27) * i + float3(SkyCycle.z * 0.0003, 0, 0);
        const float aerialPerspective = smoothstep(6.5, 24.0, entry) * day;
        const float detailStrength = day * lerp(1.0, 0.32, aerialPerspective) * (reflection ? 0.34 : 1.0);
        const float horizonCloudFade = 1.0 - smoothstep(0.27, 0.36, direction.y);
        const float opacityScale = cloudOpacityScale * (distant ? day * horizonCloudFade : 1.0);
        [loop]
        for (int j = 0; j < steps; ++j)
        {
            float density = cloudDensity(uv, shape);
            [branch]
            if (density > 0.004)
            {
                if (detailStrength > 0.0) density = lerp(density, cloudDetail(uv, detailOffset, density), detailStrength);
                // Nearby density along the light ray estimates self-shadowing inside the cloud.
                const float3 towardSun = uv + lightStep;
                float towardLight = cloudDensity(towardSun, shape);
                [branch]
                if (detailStrength > 0.45 && towardLight > 0.02)
                    towardLight = lerp(towardLight, cloudDetail(towardSun, detailOffset, towardLight), detailStrength * 0.85);
                if (!reflection)
                    towardLight += cloudDensity(uv + 2.7 * lightStep, shape) * 0.60;
                float visibility = exp2(-towardLight * (reflection ? 2.5 : 2.0));
                float top = smoothstep(0.27, 0.87, uv.y);
                float brightness = saturate(visibility * 0.87 + top * 0.26 + silver * (0.25 - 0.18 * density));
                float3 color = lerp(shade, lit, brightness);
                // 薄く、光源側が開いている雲の縁にだけ逆光を足す。
                const float edge = smoothstep(0.20, 0.85, visibility) * (1.0 - smoothstep(0.18, 0.75, density));
                color += float3(0.19, 0.18, 0.16) * backlit * edge;
                [branch]
                if (day > 0.0)
                {
                    const float fromBase = smoothstep(0.12, 0.69, uv.y);
                    const float opticalDepth = towardLight + 0.16 * density;
                    const float direct = exp2(-3.5 * opticalDepth);
                    const float bounced = exp2(-1.42 * opticalDepth);
                    const float exposed = saturate(direct * lerp(0.66, 0.91, fromBase) + 0.20 * bounced);
                    const float3 shadow = lerp(float3(0.44, 0.49, 0.55), float3(0.62, 0.67, 0.73), fromBase);
                    float3 daylightColor = lerp(shadow, float3(1.05, 1.045, 1.035), exposed);
                    daylightColor += float3(0.14, 0.13, 0.115) * backlit * edge;
                    daylightColor = lerp(daylightColor, float3(0.70, 0.80, 0.92), aerialPerspective * 0.36);
                    color = lerp(color, daylightColor, day);
                }
                float opacity = 1.0 - exp2(-lerp(2.85, 3.35, day) * density * stepLength * opacityScale);
                float contribution = (1.0 - cloud.a) * opacity;
                cloud.rgb += color * contribution;
                cloud.a += contribution;
                if (cloud.a > 0.992) break;
            }
            uv += delta;
        }
        if (cloud.a > 0.992) break;
    }
    return cloud;
}

#endif
