#include "common.hlsl"
#include "SkyFrame.hlsli"

void main(uint vertex : SV_VertexID, float4 source : POSITION0, float4 settings : POSITION1,
    out float4 position : SV_POSITION, out float2 profile : TEXCOORD0,
    out float strength : TEXCOORD1, nointerpolation out float3 dropPosition : TEXCOORD2,
    nointerpolation out float kind : TEXCOORD3)
{
    const bool tail = vertex == 2u || vertex == 3u || vertex == 5u;
    const float side = (vertex == 1u || vertex == 4u || vertex == 5u) ? 1.0 : -1.0;
    const float dropHeight = max(0.10, source.y - settings.x);
    const float distanceTime = sqrt(2.0 * dropHeight / 9.81);
    const float hold = lerp(0.09, 0.21, settings.w);
    const float period = hold + distanceTime + settings.y * lerp(1.0, 0.51, SkyWeather.y);
    const float phase = frac((SkyWeatherMotion.x + source.w) / period) * period;
    const float falling = max(phase - hold, 0.0);
    const float age = saturate(falling / distanceTime);
    const float delayed = max(falling - 0.021, 0.0);
    const float2 wind = SkyWeatherWind.xy * lerp(0.052, 0.092, settings.w);
    const float3 head = source.xyz + float3(wind.x, -4.905, wind.y) * (falling * falling);
    const float3 rear = source.xyz + float3(wind.x, -4.905, wind.y) * (delayed * delayed);
    dropPosition = head;
    kind = 2.0;

    const float3 headView = mul(float4(head, 1.0), View).xyz;
    const float3 rearView = mul(float4(rear, 1.0), View).xyz;
    const float width = settings.z * lerp(0.58, 1.0, smoothstep(0.02, hold, phase));
    const float2 axis = headView.xy - rearView.xy + float2(0.0, -0.0004);
    const float2 down = axis * rsqrt(max(1.0e-8, dot(axis, axis)));
    const float2 across = float2(-down.y, down.x);
    float3 edgePosition = tail ? rearView : headView;
    edgePosition.xy += across * side * width + down * (tail ? -width * 0.92 : width * 1.08);
    position = mul(float4(edgePosition, 1.0), Projection);
    profile = float2(side, tail ? 1.0 : 0.0);
    strength = smoothstep(0.0, 0.035, phase) * (1.0 - smoothstep(0.92, 1.0, age))
        * smoothstep(0.45, 1.3, headView.z) * (1.0 - smoothstep(12.0, 25.0, headView.z))
        * max(SkyWeather.y, SkyWeatherMotion.z * 0.52);
}
