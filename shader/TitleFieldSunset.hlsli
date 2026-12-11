#ifndef TITLE_FIELD_SUNSET_HLSLI
#define TITLE_FIELD_SUNSET_HLSLI

// SkyColor.hlsli supplies the filtered value noise and the current sun direction.
float3 fieldSunset(float3 ray, float detail)
{
    const float altitude = max(0.0, ray.y);
    const float sunFacing = saturate(dot(ray, SkySun.xyz));
    const float belt = exp2(-altitude * 9.0);
    const float3 upper = lerp(float3(0.16, 0.19, 0.29), float3(0.09, 0.12, 0.23), saturate(altitude));
    const float3 horizon = lerp(float3(0.47, 0.14, 0.074), float3(0.94, 0.24, 0.033), pow(sunFacing, 5.0));
    float3 sky = lerp(upper, horizon, belt);

    const float sunAngle = length(ray - SkySun.xyz);
    sky += float3(1.03, 0.34, 0.053) * exp2(-19.0 * sunAngle);
    sky += float3(1.62, 0.62, 0.13) * exp2(-113.0 * sunAngle);

    // The direct sky and its paddy reflection use the same cloud coverage.
    const float2 uv = ray.xz / (0.13 + altitude) * float2(6.0, 4.6)
        + SkyCycle.z * float2(0.026, -0.013);
    const float large = skyNoise(uv);
    const float medium = skyNoise(uv * 2.49 + 13.6);
    const float small = lerp(0.5, skyNoise(uv * 6.1 - 5.0), detail);
    const float density = large * 0.54 + medium * 0.31 + small * 0.15;
    const float cloud = smoothstep(0.46, 0.69, density) * smoothstep(0.004, 0.08, altitude);
    const float edge = (smoothstep(0.43, 0.54, density) - smoothstep(0.57, 0.72, density))
        * smoothstep(0.008, 0.075, altitude);
    const float light = pow(sunFacing, 9.0);
    const float3 shade = lerp(float3(0.091, 0.082, 0.128), float3(0.24, 0.081, 0.037), light);
    sky = lerp(sky, shade, cloud * 0.92);
    sky += float3(0.77, 0.20, 0.034) * edge * (0.26 + 0.74 * light);
    return sky;
}

#endif
