#ifndef WEATHER_CLOUDS_HLSLI
#define WEATHER_CLOUDS_HLSLI

float cloudTurbulence(float3 uv)
{
    if (SkyCloudWind.z <= 0.0) return skyNoise(uv.xz * 7.0 + uv.y * float2(3.7, 1.9));
    const float3 tiled = (0.5 + 79.0 * frac(uv)) / 80.0;
    return SummerCloudDensity.SampleLevel(SummerCloudSampler, tiled, 0).a;
}

float4 weatherCloudLayer(float3 direction, float3 eye, float windStrength,
    float bottom, float top, bool fragments, bool reflection)
{
    const float nearPlane = max(0.0, (bottom - eye.y) / max(direction.y, 0.024));
    const float farPlane = min(4400.0, (top - eye.y) / max(direction.y, 0.024));
    if (nearPlane >= farPlane) return 0.0;

    const int samples = reflection ? 3 : (fragments ? 5 : 9);
    const float stepSize = (farPlane - nearPlane) / samples;
    const float lightness = SkyCycle.x;
    const float storm = SkyWeather.z;
    const float rain = SkyWeather.y;
    const float2 travel = SkyWeatherClouds.xy;
    const float scale = fragments ? 0.0059 : 0.0022;
    const float3 dark = fragments ? float3(0.22, 0.27, 0.33) : float3(0.35, 0.40, 0.46);
    const float3 bright = fragments ? float3(0.48, 0.54, 0.60) : float3(0.78, 0.81, 0.83);
    const float3 night = fragments ? float3(0.024, 0.029, 0.039) : float3(0.060, 0.071, 0.089);
    float4 layer = 0.0;
    [loop]
    for (int i = 0; i < samples; ++i)
    {
        const float distance = nearPlane + (i + 0.5) * stepSize;
        const float3 world = eye + direction * distance;
        const float height = saturate((world.y - bottom) / (top - bottom));
        // A slight velocity gradient within each layer deforms it over time,
        // instead of stretching fixed world coordinates whenever the wind changes.
        const float layerSpeed = fragments ? lerp(1.0, 0.87, height) : lerp(0.54, 0.65, height);
        const float2 local = (world.xz - travel * layerSpeed) * scale;
        const float2 base = local * 0.76 + height * float2(0.48, 0.34);
        const float mass = skyNoise(base);
        const float folds = skyNoise(base * 2.32 + float2(7.1, -9.8) + height * float2(0.43, 0.62));
        const float3 detailUV = float3(local * 0.33, world.y * scale * 0.6);
        const float resolved = 1.0 - smoothstep(650.0, 2900.0, distance);
        const float ragged = (cloudTurbulence(detailUV) - 0.5) * resolved;
        const float field = 0.68 * mass + 0.32 * folds + (fragments ? 0.15 : 0.07) * ragged;
        const float vertical = smoothstep(0.0, fragments ? 0.31 : 0.21, height) * (1.0 - smoothstep(0.72, 1.0, height));
        const float threshold = fragments ? lerp(0.76, 0.55, saturate(rain * 0.65 + storm * 0.27 + windStrength * 0.33))
            : lerp(0.66, 0.35, SkyWeather.x);
        const float density = smoothstep(threshold - 0.062, threshold + 0.18, field) * vertical;
        const float edgeFade = 1.0 - smoothstep(2850.0, 4400.0, distance);
        const float optical = density * edgeFade * min(stepSize, fragments ? 115.0 : 250.0) * (fragments ? 0.018 : 0.012);
        const float alpha = (1.0 - exp2(-optical)) * (1.0 - layer.a);
        const float lightField = saturate(0.37 + 0.29 * height + 0.45 * (mass - folds) - 0.18 * density);
        float3 color = lerp(night, lerp(dark, bright, lightField) * (1.0 - 0.29 * storm - 0.12 * rain), lightness);
        const float facing = saturate(dot(direction.xz, SkyLightning.xy));
        color += float3(0.35, 0.43, 0.56) * SkyWeather.w * (0.13 + 0.62 * pow(facing, 8.0));
        layer.rgb += color * alpha;
        layer.a += alpha;
        if (layer.a > 0.99) break;
    }
    return layer;
}

float3 compositeWeatherClouds(float3 color, float3 direction, float3 eye, bool reflection)
{
    if (SkyWeather.x <= 0.002 || direction.y <= -0.06) return color;
    const float speed = SkyWeatherClouds.z;
    const float windStrength = smoothstep(3.0, 18.0, speed);
    const float cover = SkyWeather.x;
    const float rain = SkyWeather.y;
    const float storm = SkyWeather.z;
    const float horizon = 1.0 - smoothstep(0.015, 0.31, direction.y);
    const float skyFade = smoothstep(-0.06, 0.065, direction.y);

    // Thick, diffuse background behind the layered cloud bodies.
    const float3 daylight = lerp(float3(0.65, 0.70, 0.74), float3(0.40, 0.45, 0.52), saturate(rain + 0.28 * storm));
    float3 backdrop = lerp(float3(0.035, 0.046, 0.064), daylight, SkyCycle.x);
    backdrop += horizon * lerp(float3(0.012, 0.017, 0.024), float3(0.18, 0.17, 0.14), SkyCycle.x);
    backdrop += float3(0.18, 0.25, 0.34) * SkyWeather.w;
    color = lerp(color, backdrop, skyFade * cover * lerp(0.40, 0.97, smoothstep(0.48, 0.94, cover)));
    [branch]
    if (direction.y > 0.024)
    {
        const float upperBase = lerp(475.0, 217.0, saturate(rain + storm * 0.37));
        const float4 upper = weatherCloudLayer(direction, eye, windStrength, upperBase,
            upperBase + lerp(245.0, 510.0, storm), false, reflection);
        color = lerp(color, upper.rgb / max(upper.a, 0.0001), upper.a * cover * skyFade);
        const float visibleFragments = smoothstep(0.48, 0.89, cover) * saturate(0.15 + 0.65 * rain + 0.60 * windStrength);
        [branch]
        if (visibleFragments > 0.03)
        {
            const float lowBase = lerp(164.0, 96.0, saturate(storm * 0.68 + rain * 0.28));
            const float4 low = weatherCloudLayer(direction, eye, windStrength, lowBase,
                lowBase + lerp(94.0, 133.0, storm), true, reflection);
            color = lerp(color, low.rgb / max(low.a, 0.0001), low.a * visibleFragments * skyFade);
        }
    }
    return color;
}

#endif
