#include "common.hlsl"
#include "SkyFrame.hlsli"
#include "LabLighting.hlsli"

float4 main(float4 position : SV_POSITION, noperspective float3 profile : TEXCOORD0, float visibility : TEXCOORD1,
    nointerpolation float marker : TEXCOORD2) : SV_TARGET
{
    float3 blue;
    float opacity;
    [branch]
    if (marker > 0.5)
    {
        const float radius = length(profile.xy);
        const float dotLight = 0.19 * (1.0 - smoothstep(0.50, 1.25, radius));
        const float rim = 0.54 * smoothstep(1.60, 2.55, radius) * (1.0 - smoothstep(3.15, 4.20, radius));
        const float glow = 0.15 * exp2(-0.105 * radius * radius) * (1.0 - smoothstep(4.0, 5.0, radius));
        blue = float3(0.60, 0.82, 0.98);
        opacity = dotLight + rim + glow;
    }
    else
    {
        const float across = profile.x * profile.x;
        const float core = 0.48 * exp2(-2.2 * across);
        const float glow = 0.13 * exp2(-0.62 * across) * (1.0 - smoothstep(1.5, 2.5, abs(profile.x)));
        const float ends = smoothstep(0.0, 2.0, min(profile.y, profile.z));
        blue = float3(0.46, 0.68, 0.90);
        opacity = (core + glow) * ends;
    }
    const float night = SkyWeatherMotion.y > 0.5 ? nightSkyVisibility().x
        : 1.0 - smoothstep(0.025, 0.20, SkyCycle.x);
    const float clearView = 1.0 - smoothstep(0.20, 0.91, SkyWeather.x);
    return float4(ruralLabLighting() ? srgbToLinear(blue) : blue, opacity * visibility * night * clearView);
}
