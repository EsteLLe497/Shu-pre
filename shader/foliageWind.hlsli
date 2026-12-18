cbuffer FoliageWind : register(b12)
{
    float WindTime;
    float2 WindVelocity;
    float WindPadding;
}

void applyFoliageWind(float3 localPosition, float4x4 model, inout float3 worldPosition, inout float3 worldNormal)
{
    // A negative height describes bark or stems, which keep their solid collider.
    const float4 wind = Material.Specular;
    const float speed = length(WindVelocity);
    [branch]
    if (abs(wind.w) <= 0.0f || speed < 0.01f) return;

    const float height = saturate(localPosition.y / abs(wind.w) + 0.5);
    const float bendHeight = saturate((height - wind.z) / (1.0 - wind.z));
    const float bend = bendHeight * bendHeight;
    const float2 direction = WindVelocity / speed;
    const float2 across = float2(-direction.y, direction.x);
    const float2 anchor = model[3].xz;

    // Flexible grass already has a large amplitude; tall woody plants need a larger
    // multiplier in strong wind. Both use the same moving gust front.
    const float maxResponse = lerp(10.0, 2.7, smoothstep(0.035, 0.09, wind.x));
    const float response = 0.75 * saturate(speed / 4.0)
        + (maxResponse - 0.75) * pow(saturate((speed - 4.0) / 16.0), 1.4);
    const float phase = dot(anchor, direction) * 0.225 - WindTime * 2.15;
    const float gust = 0.65 + 0.25 * sin(phase) + 0.10 * sin(phase * 1.83 + anchor.x * 0.11);
    const float flutter = sin(dot(worldPosition.xz, float2(1.43, -1.12)) + worldPosition.y * 2.6 + WindTime * 6.1);
    const float flutterScale = lerp(0.72, 0.28, smoothstep(3.0, 15.0, speed));
    const float2 deflection = (direction * (wind.x * gust) + across * (wind.y * flutter * flutterScale)) * response;
    const float heightWorld = abs(wind.w) * length(model[1].xyz);
    worldPosition.xz += deflection * (heightWorld * bend);

    // Approximate the normal of the bent surface, so the trunk bends with its lighting.
    const float2 slope = deflection * (2.0 * bendHeight / (1.0 - wind.z));
    worldNormal = normalize(float3(worldNormal.x, worldNormal.y - dot(worldNormal.xz, slope), worldNormal.z));
}
