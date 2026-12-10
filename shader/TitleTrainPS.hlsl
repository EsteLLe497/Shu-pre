// =========================================================
// 車内の面材と照明。既存の窓枠シャドウを直射光に適用する。
// =========================================================
#include "common.hlsl"
#include "SkyFrame.hlsli"
#include "RuralLighting.hlsli"

Texture2D Albedo : register(t0);
SamplerState SurfaceSampler : register(s0);

cbuffer CabinSurface : register(b8)
{
    matrix WorldToCabin;
    float4 CabinScaleAndCoastalLight;
    float4 CabinHalfExtents; // xyz: 車内の半寸法、w: 窓の光の強さ
};

static const uint Other = 1, Fabric = 2, Paint = 3, Floor = 4, Metal = 5;
static const uint GreenFabric = 6, SeatArms = 7;

float grainHash(float2 cell)
{
    float3 p = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}

float grain(float2 p)
{
    const float2 cell = floor(p);
    const float2 f = smoothstep(0.0, 1.0, frac(p));
    return lerp(lerp(grainHash(cell), grainHash(cell + float2(1, 0)), f.x),
        lerp(grainHash(cell + float2(0, 1)), grainHash(cell + 1.0), f.x), f.y);
}

float3 paintGrain(float2 p)
{
    // 塗膜の高さと勾配を同じ粒状ノイズから作る。
    const float2 cell = floor(p);
    const float2 f = frac(p);
    const float2 blend = f * f * (3.0 - 2.0 * f);
    const float2 gradient = 6.0 * f * (1.0 - f);
    const float low = grainHash(cell);
    const float right = grainHash(cell + float2(1, 0));
    const float top = grainHash(cell + float2(0, 1));
    const float corner = grainHash(cell + 1);
    const float leftRow = lerp(low, right, blend.x);
    const float rightRow = lerp(top, corner, blend.x);
    return float3(lerp(right - low, corner - top, blend.y) * gradient.x,
        (rightRow - leftRow) * gradient.y, lerp(leftRow, rightRow, blend.y));
}

float windowGap(float along)
{
    // train_inside.fbx の側窓の中心と半幅。車内中央では隣の窓からの光も届く。
    static const float2 openings[] = {
        float2(-7.46, 0.51), float2(-6.18, 0.52), float2(-4.10, 0.29), float2(-3.05, 0.29),
        float2(-1.08, 0.53), float2(0.20, 0.55), float2(1.45, 0.55), float2(3.40, 0.29),
        float2(4.45, 0.29), float2(6.52, 0.55)
    };
    float gap = 20.0;
    [unroll]
    for (int i = 0; i < 10; ++i)
    {
        const float2 opening = openings[i];
        gap = min(gap, abs(along - opening.x) - opening.y);
    }
    return gap;
}

float3 wovenSeat(float2 uv, out float2 slope)
{
    // 縦糸と横糸が交互に表へ出る織り。遠くでは織りの平均色へ戻す。
    const float2 yarn = uv * float2(83.0, 71.0);
    const float2 footprint = fwidth(yarn);
    const float weaveWeight = 1.0 - smoothstep(0.24, 0.77, max(footprint.x, footprint.y));
    const float2 threadWeight = 1.0 - smoothstep(0.25, 0.82, footprint);
    const float2 phase = 6.283185 * yarn;
    const float2 ridge = cos(phase);
    const float interlace = weaveWeight * sin(phase.x * 0.5) * sin(phase.y * 0.5);
    const float warp = 0.5 + 0.5 * interlace;
    slope = -sin(phase) * threadWeight * float2(warp, 1.0 - warp) * 0.29;
    const float grainColor = grain(uv * float2(17.0, 24.0)) - 0.5;
    const float weave = dot(ridge * threadWeight, float2(warp, 1.0 - warp));
    const float shade = 1.0 + 0.14 * weave + 0.065 * interlace + 0.24 * grainColor;
    return shade * lerp(float3(0.86, 0.96, 1.03), float3(1.10, 1.03, 0.91), warp);
}

float3 handrailReflection(float3 position, float3 reflection, float roughness, float grazing)
{
    const float halfWidth = max(0.1, CabinHalfExtents.x);
    const float side = reflection.x >= 0.0 ? 1.0 : -1.0;
    const float distance = clamp((halfWidth - side * position.x) / max(0.055, abs(reflection.x)), 0.0, 13.0);
    const float3 hit = position + distance * reflection;
    // 車内の反射方向を両側の窓面に投影し、窓枠は暗く残す。
    const float gap = windowGap(hit.z * (8.63 / max(0.1, CabinHalfExtents.z)));
    const float y = hit.y / max(0.1, CabinHalfExtents.y);
    const float border = max(gap, max(-0.25 - y, y - 0.42));
    const float blur = min(0.31, 0.022 + 0.105 * roughness + distance * 0.027);
    const float window = (1.0 - smoothstep(-blur, blur, border))
        * smoothstep(0.075, 0.21, abs(reflection.x));
    const float daylight = smoothstep(0.05, 0.68, SkyCycle.x);
    const float coast = CabinScaleAndCoastalLight.w;
    const float3 outside = lerp(float3(0.78, 0.89, 1.01), float3(1.28, 0.79, 0.49), coast);
    const float3 cabin = float3(0.080, 0.086, 0.093) * (0.50 + 0.50 * saturate(reflection.y * 0.5 + 0.5));
    const float strength = CabinHalfExtents.w * (0.16 + 0.84 * daylight);
    return (cabin + outside * window * (0.88 - 0.56 * roughness))
        * strength * (0.71 + 0.29 * grazing);
}

float3 coastalIrradiance(float3 position, float3 normal, float height, float underSeat)
{
    const float halfWidth = max(0.1, CabinHalfExtents.x);
    const float halfLength = max(0.1, CabinHalfExtents.z);
    const float skyHeight = CabinHalfExtents.y * 0.28;
    const float seaHeight = -CabinHalfExtents.y * 0.12;
    const float along = position.z * (8.63 / halfLength);
    const float distanceRight = max(0.14, halfWidth - position.x);
    const float distanceLeft = max(0.14, halfWidth + position.x);
    const float gap = windowGap(along);
    const float spreadRight = 1.0 - smoothstep(-0.12, 0.22 + 0.31 * distanceRight, gap);
    const float spreadLeft = 1.0 - smoothstep(-0.12, 0.22 + 0.31 * distanceLeft, gap);
    const float lightRight = spreadRight / (1.0 + distanceRight * 0.45);
    const float lightLeft = spreadLeft / (1.0 + distanceLeft * 0.45);
    const float rightFacing = saturate(0.18 + dot(normal, normalize(float3(distanceRight, skyHeight - position.y, 0))));
    const float leftFacing = saturate(0.18 + dot(normal, normalize(float3(-distanceLeft, skyHeight - position.y, 0))));
    const float aisle = 1.0 - smoothstep(0.35, 0.78, abs(position.x) / halfWidth);
    const float skyOpening = max(smoothstep(0.04, 0.40, height), 0.48 * aisle * saturate(normal.y));
    const float sky = (rightFacing * lightRight + leftFacing * lightLeft) * skyOpening;
    const float towardSea = saturate(dot(normal, normalize(float3(distanceRight, seaHeight - position.y, 0))));
    const float seaTime = smoothstep(-0.085, 0.07, SkySun.y);
    const float ripple = 0.94 + 0.06 * sin(position.y * 4.2 + position.z * 2.1 + SkyCycle.z * 1.6);
    const float sea = towardSea * lightRight * seaTime * ripple;
    // 照らされた床と反対側の壁からの戻り。座席の下は遮蔽で弱める。
    const float returnLight = (0.18 + 0.32 * saturate(-normal.x) + 0.17 * saturate(-normal.y))
        * (0.42 + 0.58 * spreadLeft) * seaTime;
    return (float3(0.56, 0.75, 1.0) * sky * (0.44 + 0.56 * seaTime) * 0.79
        + float3(1.0, 0.57, 0.30) * (sea * 0.95 + returnLight * 1.28)) * underSeat;
}

float4 main(PS_IN input) : SV_TARGET
{
    float4 base = input.Diffuse;
    if (Material.TextureEnable)
        base *= Albedo.Sample(SurfaceSampler, input.TexCoord);
    clip(base.a - Material.AlphaCutoff);

    uint surface = (uint)Material.Ambient.w;
    const float3 world = input.WorldPosition.xyz;
    const float3 normal = normalize(input.Normal.xyz);
    const float3 cabinUnit = mul(float4(world, 1.0), WorldToCabin).xyz;
    const float3 position = cabinUnit * CabinScaleAndCoastalLight.xyz;
    // 規定スケールの座標で、結合済みメッシュから緑の片側と手すり1本を選ぶ。
    const float3 assetPosition = cabinUnit * 17.25;
    if (surface == GreenFabric && assetPosition.x < 0.0) surface = Other;
    const bool handrail = surface == SeatArms
        && all(assetPosition >= float3(1.29, -1.40, 2.31))
        && all(assetPosition <= float3(2.30, -0.64, 2.41));
    if (surface == SeatArms && !handrail) surface = Other;
    const float3 cabinNormal = normalize(mul(float4(normal, 0.0), WorldToCabin).xyz * CabinScaleAndCoastalLight.xyz);
    const float3 localNormal = abs(cabinNormal);
    float2 uv = localNormal.y > max(localNormal.x, localNormal.z) ? position.xz
        : (localNormal.x > localNormal.z ? position.zy : position.xy);
    const float footprint = max(length(ddx(uv)), length(ddy(uv)));
    const float detailWeight = 1.0 - smoothstep(0.011, 0.085, footprint);
    if (surface == Floor && cabinNormal.y < 0.75) surface = Other;

    float3 albedo = srgbToLinear(saturate(base.rgb));
    float3 mapped = normal;
    float roughness = 0.78;
    float metallic = 0.0;
    [branch]
    if (surface == GreenFabric)
    {
        float2 slope;
        const float3 yarn = wovenSeat(uv, slope);
        albedo = (albedo * 1.43 + float3(0.014, 0.020, 0.013)) * yarn;
        mapped = ruralMappedNormal(normal, world, uv, float3(slope, 1.0));
        roughness = 0.82;
    }
    else if (surface == Fabric)
    {
        const float2 fibers = sin(uv * float2(425.0, 370.0));
        const float weave = (fibers.x * fibers.y) * detailWeight;
        const float threads = grain(uv * 84.0) - 0.5;
        albedo = (albedo * 1.30 + float3(0.012, 0.012, 0.010))
            * (1.0 + 0.18 * weave + 0.18 * threads * detailWeight);
        mapped = ruralMappedNormal(normal, world, uv, float3(fibers * (0.16 * detailWeight), 1.0));
        roughness = 0.88;
    }
    else if (surface == Floor)
    {
        const float across = assetPosition.x;
        const float along = assetPosition.z;
        const float scuffs = grain(uv * float2(9.0, 2.2) + 8.0);
        const float smudges = grain(uv * float2(2.8, 4.4) - 5.8);
        const float drift = 0.11 * sin(along * 1.51) + 0.06 * sin(along * 3.67);
        const float aisle = 1.0 - smoothstep(0.41, 1.12, abs(across + drift));
        // 通路の中央は磨かれ、座席下や車体の縁には細かな埃が残る。
        const float worn = aisle * (0.36 + 0.64 * smoothstep(0.21, 0.76, scuffs));
        const float edge = smoothstep(0.65, 1.94, abs(across));
        const float dust = (0.24 + 0.61 * edge) * smoothstep(0.22, 0.73, smudges);
        const float specks = (grain(uv * float2(63.0, 47.0) + 2.4) - 0.5) * detailWeight;
        albedo = float3(0.104, 0.086, 0.065) * (0.90 + 0.19 * worn - 0.37 * dust + 0.17 * specks);
        roughness = clamp(0.67 - 0.25 * worn + 0.14 * dust + 0.07 * specks, 0.33, 0.88);
    }
    else if (surface == Paint)
    {
        // モデルの色を使った半艶塗装。塗膜の微細な凹凸を法線と粗さにだけ残す。
        const float3 stipple = paintGrain(uv * float2(132.0, 118.0));
        const float resolved = 1.0 - smoothstep(0.0025, 0.012, footprint);
        mapped = ruralMappedNormal(normal, world, uv, float3(stipple.xy * (0.044 * resolved), 1.0));
        roughness = 0.59 + 0.047 * (stipple.z - 0.5) * resolved;
    }
    else if (surface == Metal)
    {
        metallic = 0.34;
        roughness = 0.42 + 0.14 * (grain(uv * float2(28.0, 105.0)) - 0.5) * detailWeight;
    }
    else if (handrail)
    {
        const float brushCoord = assetPosition.z * 260.0;
        const float brushFade = 1.0 - smoothstep(0.21, 0.80, fwidth(brushCoord));
        const float brush = cos(6.283185 * brushCoord) * brushFade;
        const float contact = 1.0 - smoothstep(0.12, 0.40, length(assetPosition.xy - float2(1.73, -0.88)));
        roughness = 0.34 - 0.082 * contact + 0.034 * brush;
        albedo = float3(0.49, 0.47, 0.43) * (1.0 + 0.055 * brush);
        metallic = 0.94;
    }

    const float height = saturate(0.5 + position.y / max(0.1, 2.0 * CabinHalfExtents.y));
    const float side = saturate(abs(position.x) / max(0.1, CabinHalfExtents.x));
    const float toCeiling = 1.0 - 0.61 * smoothstep(0.61, 0.98, height) * saturate(0.4 - normal.y);
    const float underSeat = 1.0 - 0.52 * smoothstep(0.41, 0.80, side) * (1.0 - smoothstep(0.07, 0.31, height));
    const float3 ambient = float3(0.38, 0.49, 0.64) * AmbientColor.a
        * (0.42 + 0.24 * saturate(normal.y)) * toCeiling * underSeat;
    // 床から天井、側壁から座席へ返る弱い拡散光を面の向きで近似する。
    const float floorBounce = saturate(-normal.y) * (0.075 + 0.075 * (1.0 - height));
    const float wallBounce = (1.0 - abs(normal.y)) * (0.065 + 0.11 * side);
    const float3 bounce = (floorBounce * float3(0.56, 0.36, 0.21) + wallBounce * float3(0.61, 0.47, 0.31))
        * (0.32 + 0.31 * saturate(SunColor.a)) * underSeat;
    const float coastalLight = CabinScaleAndCoastalLight.w;
    float3 reflectedLight = ambient + bounce;
    [branch]
    if (coastalLight > 0.0)
        reflectedLight += coastalIrradiance(position, cabinNormal, height, underSeat) * coastalLight;
    float3 color = albedo * reflectedLight * (handrail ? 1.0 - metallic : 1.0);

    const float3 view = normalize(CameraPosition.xyz - world);
    const float glancing = 1.0 - saturate(dot(mapped, view));
    const bool cloth = surface == Fabric || surface == GreenFabric;
    const float sheen = glancing * glancing * (cloth ? 0.017 : 0.029);
    color += surfaceF0(albedo, metallic) * reflectedLight * (0.10 + 2.5 * sheen);
    if (surface == Paint || surface == Floor)
        color += reflectedLight * 0.039 * (1.0 - roughness) * glancing * glancing;
    if (cloth) color += albedo * reflectedLight * (4.0 * sheen);
    if (surface == GreenFabric)
        color += reflectedLight * float3(0.079, 0.118, 0.058) * (0.13 + 0.87 * glancing * glancing) * glancing;
    [branch]
    if (handrail)
    {
        const float3 cabinView = normalize(mul(float4(view, 0.0), WorldToCabin).xyz * CabinScaleAndCoastalLight.xyz);
        const float3 reflection = reflect(-cabinView, cabinNormal);
        color += handrailReflection(position, reflection, roughness, glancing);
    }

    const float3 toSun = SkySun.xyz;
    const float face = saturate(dot(normal, toSun));
    [branch]
    if (face > 0.001 && SunColor.a > 0.0)
    {
        const float visibility = ruralSunVisibility(world, normal);
        const float incidence = saturate(dot(mapped, toSun));
        color += surfaceDirect(albedo, roughness, metallic, mapped, toSun, view, incidence)
            * SunColor.rgb * (SunColor.a * lerp(4.1, 5.0, coastalLight) * incidence * visibility);
    }

    return float4(color, Material.AlphaBlend ? base.a : 1.0);
}
