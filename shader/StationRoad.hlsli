// =========================================================
// ファイルの情報[StationRoad.hlsli]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
Texture2D StationRoadAggregate : register(t4);
Texture2D StationRoadRelief : register(t5);

float roadStroke(float distance, float halfWidth, float pixel)
{
    return 1.0 - smoothstep(halfWidth - pixel, halfWidth + pixel, abs(distance));
}

float3 asphaltAlbedo(float grain, float wear)
{
    return lerp(float3(0.265, 0.275, 0.275), float3(0.385, 0.380, 0.354), wear) * (0.67 + 0.74 * grain);
}

void stationRoad(float3 world, float3 normal, out float3 asphalt, out float3 surfaceNormal, out float coverage)
{
    asphalt = 0.0;
    surfaceNormal = normal;
    coverage = 0.0;
    const float2 footprint = max(fwidth(world.xz) * 0.5, 0.008);
    const float startZ = Material.Specular.y;
    const float endZ = Material.Specular.w;
    const float halfWidth = Material.Emission.x;
    const float crossingZ = Material.Emission.y;
    [branch]
    if (halfWidth <= 0.0 || world.z <= startZ || world.z >= endZ)
        return;

    // 踏切の先だけ旧道へ曲げ、路肩と土の道の継ぎ目をなじませる。
    const float center = lerp(Material.Specular.x, Material.Specular.z, smoothstep(startZ, crossingZ - 2.8, world.z));
    const float side = world.x - center;
    if (abs(side) > halfWidth + 0.30 + footprint.x) return;
    const float2 ground = world.xz;
    const float broad = terrainVariation(ground * 0.68);
    const float wear = terrainVariation(ground * 2.3 + float2(13.2, 7.9));
    const float coarse = terrainVariation(ground * 6.7) - 0.5;
    const float shoulder = 1.0 - smoothstep(halfWidth - 0.08, halfWidth + 0.16 + footprint.x, abs(side) + coarse * 0.17);
    const float ends = smoothstep(startZ, startZ + 2.6, world.z) * (1.0 - smoothstep(endZ - 3.0, endZ, world.z));

    const float2 uv = ground * 1.3;
    const float2 gradX = ddx(world.xz) * 1.3, gradY = ddy(world.xz) * 1.3;
    const float3 grain = StationRoadAggregate.SampleGrad(g_SamplerState, uv, gradX, gradY).rgb;
    const float3 weathered = StationRoadAggregate.SampleGrad(g_SamplerState, uv * 0.39 + float2(3.1, 6.7),
        gradX * 0.39, gradY * 0.39).rgb;
    const float grainValue = dot(grain * 0.58 + weathered * 0.42, float3(0.2126, 0.7152, 0.0722));
    // 骨材と古い補修の色を分け、タイヤの通る場所に黒ずみを薄く重ねる。
    const float patch = smoothstep(0.39, 0.65, broad * 0.64 + wear * 0.36 + coarse * 0.14);
    const float tire = 1.0 - smoothstep(0.03, 0.40, abs(abs(side) - 1.10 + 0.12 * broad));
    asphalt = asphaltAlbedo(grainValue, patch) * (1.0 - tire * (0.07 + 0.14 * patch));
    const float fissure = abs(terrainVariation(ground * float2(1.42, 2.8) + coarse * 0.29) - 0.52);
    const float hairline = (1.0 - smoothstep(0.014, 0.041, fissure))
        * smoothstep(0.49, 0.72, wear) * (1.0 - smoothstep(0.035, 0.13, max(footprint.x, footprint.y)));
    asphalt *= 1.0 - hairline * 0.24;
    asphalt = lerp(asphalt, float3(0.38, 0.35, 0.30), 0.34 * smoothstep(halfWidth - 0.36, halfWidth, abs(side)));

    // 踏切手前の停止線と縁の白線。遠くでは画素幅でならし、塗膜は骨材に沿ってかすれさせる。
    const float awayFromRail = abs(world.z - crossingZ);
    const float edgeLine = roadStroke(abs(side) - (halfWidth - 0.23), 0.046, footprint.x)
        * smoothstep(4.0, 5.0, awayFromRail);
    const float lane = (world.z > crossingZ ? side : -side);
    const float stopLine = roadStroke(awayFromRail - 4.35, 0.115, footprint.y)
        * smoothstep(0.04 - footprint.x, 0.04 + footprint.x, lane)
        * (1.0 - smoothstep(halfWidth - 0.30, halfWidth - 0.15, lane));
    const float paint = saturate(max(edgeLine * 0.72, stopLine) * (0.72 + 0.30 * grainValue + 0.11 * wear));
    asphalt = lerp(asphalt, float3(0.72, 0.71, 0.65) * (0.81 + 0.28 * grainValue), paint);

    if (Material.Emission.z > 0.0)
    {
        float3 relief = StationRoadRelief.SampleGrad(g_SamplerState, uv, gradX, gradY).xyz * 2.0 - 1.0;
        relief.xy *= 0.28 * (1.0 - paint * 0.5);
        surfaceNormal = ruralMappedNormal(normal, world, uv, relief);
    }
    coverage = shoulder * ends;
}
