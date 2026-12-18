#include "common.hlsl"
#include "LabLighting.hlsli"
#include "StreetLighting.hlsli"

float4 main(float4 position : SV_POSITION, float2 profile : TEXCOORD0, float strength : TEXCOORD1,
    nointerpolation float3 dropPosition : TEXCOORD2, nointerpolation float kind : TEXCOORD3) : SV_TARGET
{
    const bool drip = kind > 1.5;
    const float width = lerp(1.0, drip ? 0.34 : 0.56, smoothstep(0.25, 1.0, profile.y));
    const float side = profile.x / width;
    const float across = 1.0 - smoothstep(0.71, 1.03, abs(side));
    const float taper = smoothstep(0.0, 0.17, profile.y) * (1.0 - smoothstep(0.28, 1.0, profile.y));
    const float opacity = across * taper * strength * (drip ? 0.87 : min(0.49, SkyWeather.y * 0.64));
    clip(opacity - 0.001);
    const float3 shade = lerp(float3(0.096, 0.126, 0.166), float3(0.54, 0.60, 0.65), SkyCycle.x);
    const float rim = exp2(-36.0 * pow(abs(side) - 0.62, 2.0));
    const float upperGlint = exp2(-20.0 * pow(side + 0.28, 2.0) - 12.0 * pow(profile.y - 0.33, 2.0));
    // The thin centre transmits the background through alpha, with a bright curved edge and bead.
    float3 color = shade * (0.52 + 0.60 * rim + (drip ? 1.40 : 0.91) * upperGlint) * (1.0 + 0.62 * SkyWeather.w);
    [branch]
    if (StreetLightOptions.y > 0.0)
        color += (0.52 + 0.41 * rim) * streetIrradiance(dropPosition, float3(0, 1, 0));
    const float transmittance = FogSettings.y > 0.0
        ? rainFogTransmittance(CameraPosition.xyz, dropPosition) : 1.0;
    return float4(weatherMapFog(color, dropPosition), opacity * transmittance);
}
