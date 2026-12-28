#include "common.hlsl"
#include "SkyFrame.hlsli"

void main(uint vertex : SV_VertexID, float4 hit : POSITION0, float4 settings : POSITION1,
    out float4 position : SV_POSITION, out float2 profile : TEXCOORD0,
    out float strength : TEXCOORD1, nointerpolation out float3 dropPosition : TEXCOORD2,
    nointerpolation out float kind : TEXCOORD3)
{
    const uint droplet = vertex / 6u;
    const uint corner = vertex % 6u;
    const float age = saturate((SkyWeatherMotion.x - hit.w) / settings.x);
    const float angle = settings.y + float(droplet) * 2.39996;
    const float2 radial = float2(cos(angle), sin(angle));
    const float size = settings.z * (0.71 + 0.13 * float(droplet));
    const float water = settings.w;
    const float speed = size * lerp(1.13, 0.61, water);
    const float height = 4.0 * size * lerp(0.43, 0.82, water);
    const float rearAge = saturate(age - 0.13);
    const float3 head = hit.xyz + float3(radial.x * age * speed, height * age * (1.0 - age), radial.y * age * speed);
    const float3 tail = hit.xyz + float3(radial.x * rearAge * speed, height * rearAge * (1.0 - rearAge), radial.y * rearAge * speed);
    const float4 a = mul(mul(float4(head, 1.0), View), Projection);
    const float4 b = mul(mul(float4(tail, 1.0), View), Projection);
    const float2 motion = (a.xy / max(a.w, 0.1) - b.xy / max(b.w, 0.1)) / SkyViewport.xy;
    const float2 side = float2(-motion.y, motion.x) * rsqrt(max(dot(motion, motion), 0.01));
    const float strip = (corner == 1u || corner == 4u || corner == 5u) ? 1.0 : -1.0;
    const bool rear = corner == 2u || corner == 3u || corner == 5u;
    position = rear ? b : a;
    position.xy += side * SkyViewport.xy * strip * position.w * lerp(1.45, 2.35, water);
    profile = float2(strip, rear ? 1.0 : 0.0);
    dropPosition = head;
    kind = 1.0;
    strength = smoothstep(0.0, 0.12, age) * (1.0 - smoothstep(0.35, 1.0, age))
        * smoothstep(0.8, 2.1, a.w) * (1.0 - smoothstep(9.0, 15.0, a.w)) * lerp(1.25, 1.66, water);
}
