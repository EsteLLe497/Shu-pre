#include "common.hlsl"
#include "SkyColor.hlsli"
#include "TitleFieldSunset.hlsli"

Texture2DArray<float4> CoastDetail : register(t7);
SamplerState CoastDetailSampler : register(s3);

struct CoastPixel
{
    float4 position : SV_POSITION;
    float3 ray : TEXCOORD0;
};

CoastPixel coastVS(uint vertexId : SV_VertexID)
{
    CoastPixel pixel;
    const float2 corner = float2((vertexId << 1) & 2, vertexId & 2);
    const float2 clip = corner * float2(2, -2) + float2(-1, 1);
    pixel.position = float4(clip, 1, 1);
    pixel.ray = mul((float3x3)View, float3(clip / float2(Projection[0][0], Projection[1][1]), 1));
    return pixel;
}

float hash(float2 cell)
{
    float3 p = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}

float noise(float2 position)
{
    const float2 cell = floor(position);
    const float2 f = frac(position);
    const float2 u = f * f * (3 - 2 * f);
    return lerp(lerp(hash(cell), hash(cell + float2(1, 0)), u.x),
        lerp(hash(cell + float2(0, 1)), hash(cell + 1), u.x), u.y);
}

float3 skyTint(float elevation, float sunward)
{
    const float y = max(0.0, elevation);
    const float dusk = 1.0 - smoothstep(0.10, 0.38, SkySun.y);
    const float3 horizon = lerp(float3(0.55, 0.20, 0.145), float3(0.69, 0.28, 0.13), sunward);
    const float3 orange = lerp(float3(0.70, 0.39, 0.28), float3(0.98, 0.53, 0.17), sunward);
    const float3 upper = float3(0.30, 0.37, 0.50);
    const float3 evening = lerp(lerp(horizon, orange, smoothstep(0.0, 0.125, y)),
        upper, smoothstep(0.09, 0.57, y));
    const float3 day = lerp(float3(0.70, 0.63, 0.49), float3(0.20, 0.40, 0.72), saturate(y * 1.8));
    return lerp(float3(0.030, 0.038, 0.074), lerp(day, evening, dusk),
        smoothstep(-0.16, -0.005, SkySun.y));
}

float3 coastSky(float3 ray, float angle, float sunward)
{
    float3 color = skyTint(ray.y, sunward);
    const float visibility = smoothstep(-0.028, 0.018, SkySun.y);
    const float glow = exp2(-angle * angle * 112.0);
    const float radius = angle / max(0.25, SkyViewport.w);
    const float aureole = exp2(-radius * radius * 920.0);
    const float aa = max(fwidth(angle), 0.0007);
    const float disk = 1.0 - smoothstep(0.010 - aa, 0.010 + aa, angle);
    color += float3(1.55, 0.53, 0.075) * (glow * 0.34 + aureole * 0.93 * SkyViewport.z) * visibility;

    // 上空の雲を薄く重ね、低い部分の縁だけに夕日を残す。
    const float2 uv = float2(ray.z * 7 + SkyCycle.z * 0.004, ray.y * 23);
    const float shape = noise(uv) * 0.61 + noise(uv * 2.38 + 13) * 0.29 + noise(uv * 6.1) * 0.10;
    const float cloud = smoothstep(0.56, 0.74, shape) * smoothstep(0.020, 0.11, ray.y);
    const float3 litEdge = float3(0.77, 0.42, 0.30) + float3(0.78, 0.35, 0.13) * glow;
    color = lerp(color, lerp(litEdge, float3(0.27, 0.20, 0.23), smoothstep(0.58, 0.79, shape)),
        cloud * 0.68);
    const float twilight = smoothstep(-0.035, 0.02, SkySun.y) * (1.0 - smoothstep(0.19, 0.42, SkySun.y));
    color = lerp(color, fieldSunset(ray, 0.8), twilight * 0.48);
    const float3 diskLight = lerp(float3(1.0, 0.72, 0.31), float3(11.0, 7.0, 2.9), SkyViewport.z);
    return color + diskLight * disk * visibility * (1.0 - cloud * 0.44);
}

float3 waveDetail(float2 position, float2 dx, float2 dy)
{
    // うねりと風でできる細波を別々に流す。斜めから見る遠景はミップで平均化する。
    const float2x2 rotation = float2x2(0.77, -0.638, 0.638, 0.77);
    const float2 broadScale = float2(0.14, 0.097);
    const float2 fineScale = float2(0.47, 0.29);
    const float t = SkyCycle.z;
    const float2 broadUV = position * broadScale + t * float2(0.028, -0.013);
    const float3 broad = CoastDetail.SampleGrad(CoastDetailSampler, float3(broadUV, 0),
        dx * broadScale, dy * broadScale).rgb;
    const float2 fineUV = mul(rotation, position) * fineScale + t * float2(-0.055, -0.022)
        + (broad.rg - 0.5) * 0.20;
    const float3 fine = CoastDetail.SampleGrad(CoastDetailSampler, float3(fineUV, 1),
        mul(rotation, dx) * fineScale, mul(rotation, dy) * fineScale).rgb;
    const float2 slopes = (broad.rg - 0.5) * float2(0.59, 0.37)
        + mul((fine.rg - 0.5) * float2(0.35, 0.27), rotation);
    return float3(slopes, 0.72 * broad.b + 0.28 * fine.b);
}

float3 coastWater(float3 ray, float2 position, float2 dx, float2 dy, float foam)
{
    const float resolved = smoothstep(0.001, 0.008, -ray.y);
    const float3 detail = lerp(float3(0.0, 0.0, 0.5), waveDetail(position, dx, dy), resolved);
    // 長いうねりの上に異なる方向の細波を重ね、反射の帯を波頭で分断する。
    const float t = SkyCycle.z;
    const float2 swell = float2(dot(position, float2(0.83, 0.24)) - 1.17 * t,
        dot(position, float2(0.37, -1.23)) + 1.48 * t);
    const float rippleFade = 1.0 - smoothstep(0.25, 2.8, max(length(dx), length(dy)));
    const float2 slopes = detail.xy + rippleFade * (cos(swell.x) * float2(0.049, 0.014)
        + cos(swell.y) * float2(0.009, -0.029));
    const float3 normal = normalize(float3(-slopes.x, 1, -slopes.y));
    const float3 reflected = reflect(ray, normal);
    const float facing = saturate(dot(normal, -ray));
    const float grazing = 1.0 - facing;
    const float grazing2 = grazing * grazing;
    const float fresnel = 0.020 + 0.98 * grazing2 * grazing2 * grazing;
    const float reflectedHeight = max(0.0, reflected.y);
    const float skyExposure = smoothstep(-0.06, 0.055, reflected.y);
    const float upperSky = smoothstep(0.025, 0.33, reflectedHeight);
    const float sunward = saturate(dot(reflected, SkySun.xyz));
    const float daytime = smoothstep(-0.16, 0.045, SkySun.y);
    const float3 horizon = skyTint(reflectedHeight, sunward) * float3(0.33, 0.54, 0.66);
    const float3 skyReflection = lerp(horizon, lerp(float3(0.023, 0.037, 0.076), float3(0.079, 0.27, 0.43), daytime),
        upperSky);
    const float3 body = float3(0.010, 0.049, 0.079) * (0.38 + 0.62 * daytime)
        * (0.49 + 0.90 * detail.z);
    float3 water = lerp(body, skyReflection, fresnel * skyExposure * 0.87);

    // 波の法線が太陽光を視線に返す箇所だけを強く光らせる。
    const float2 acrossSun = normalize(float2(-SkySun.z, SkySun.x));
    const float across = dot(reflected.xz, acrossSun);
    const float elevation = reflected.y - max(0.006, SkySun.y);
    const float footprint = max(length(dx), length(dy));
    const float distant = max(1.0 - resolved, smoothstep(0.25, 3.4, footprint));
    const float lobe = exp2(-lerp(850.0, 250.0, distant) * across * across
        - lerp(370.0, 74.0, distant) * elevation * elevation);
    const float horizonGlow = exp2(-115.0 * across * across - 30.0 * elevation * elevation);
    const float alignment = 1.0 - smoothstep(0.055, 0.22, abs(dot(ray.xz, acrossSun)));
    const float visibleSun = smoothstep(-0.025, 0.027, SkySun.y)
        * smoothstep(0.54, 0.94, dot(reflected.xz, SkySun.xz));
    const float glint = exp2(-4800.0 * across * across - 1740.0 * elevation * elevation);
    const float intensity = lobe * lerp(2.75, 0.78, distant) + horizonGlow * 0.15
        + glint * 5.4 * (1.0 - distant);
    const float3 sunlight = lerp(float3(1.73, 0.71, 0.16), float3(1.54, 1.24, 0.74),
        smoothstep(0.08, 0.29, SkySun.y));
    water += sunlight * visibleSun * alignment * intensity;
    return lerp(water, float3(0.52, 0.54, 0.52), foam * 0.7);
}

[earlydepthstencil]
float4 coastPS(CoastPixel pixel) : SV_TARGET
{
    const float3 ray = normalize(pixel.ray);
    const float angle = length(ray - SkySun.xyz);
    const float sunward = saturate(dot(ray, SkySun.xyz));
    const float3 rayDx = ddx(ray), rayDy = ddy(ray);
    const float horizonAA = max(0.0002, (abs(rayDx.y) + abs(rayDy.y)) * 0.60);
    if (ray.y >= horizonAA) return float4(coastSky(ray, angle, sunward), 1);
    const float down = max(0.0001, -ray.y);
    const float distance = (CameraPosition.y + 0.72) / down;
    const float2 position = CameraPosition.xz + ray.xz * distance + float2(0, Material.Emission.x);
    // 平面との交点の勾配を解析的に求め、水平線をまたぐ画素でも反射のミップを安定させる。
    const float2 dx = distance * (rayDx.xz + ray.xz * (rayDx.y / down));
    const float2 dy = distance * (rayDy.xz + ray.xz * (rayDy.y / down));
    const float coast = abs(position.x) - (15.6 + 1.25 * sin(position.y * 0.052));
    const float waveEdge = coast - (0.54 + 0.32 * sin(position.y * 0.63 + SkyCycle.z * 1.45));
    const float aa = clamp(fwidth(coast), 0.05, 0.42);
    if (coast < -aa)
    {
        const float roadEdge = abs(position.x) - 11.4;
        const float patch = noise(position * 2.8);
        const float3 sand = lerp(float3(0.23, 0.16, 0.105), float3(0.106, 0.077, 0.060),
            smoothstep(-3.0, 0.0, coast)) * (0.72 + patch * 0.45);
        const float mark = 1.0 - smoothstep(0.075, 0.075 + aa, abs(abs(position.x) - 10.9));
        const float3 asphalt = lerp(float3(0.067, 0.063, 0.061) * (0.80 + 0.36 * patch),
            float3(0.49, 0.43, 0.31), mark * 0.82);
        return float4(lerp(asphalt, sand, smoothstep(-aa, aa, roadEdge)), 1);
    }
    float foam = 0.0;
    if (abs(waveEdge) < 0.34 + aa)
        foam = (1.0 - smoothstep(0.19, 0.34 + aa, abs(waveEdge)))
            * (0.31 + 0.61 * noise(position * 1.6));
    float3 water = coastWater(ray, position, dx, dy, foam);
    if (ray.y > -horizonAA)
        water = lerp(water, coastSky(ray, angle, sunward), smoothstep(-horizonAA, horizonAA, ray.y));
    return float4(water, 1);
}
