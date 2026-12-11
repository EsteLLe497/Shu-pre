// =========================================================
// ファイルの情報[TitleShafts.hlsl]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "TitleAtmosphereCommon.hlsli"

float4 shaftsPS(AirScreenVertex input) : SV_TARGET
{
    int2 pixel = min(int2(input.uv * airScreen.xy), int2(airScreen.xy)-1);
    float depth = airSceneDepth.Load(int3(pixel,0));
    float4 reconstructed = mul(float4(input.uv * float2(2,-2) + float2(-1,1), depth, 1), airInverseViewProjection);
    float3 delta = reconstructed.xyz / reconstructed.w - airEyeTime.xyz;
    float sceneDistance = length(delta);
    float3 ray = delta / max(sceneDistance, 0.0001);

    // 車内の箱と視線の交差区間だけを積算。壁・人物の深度で必ず止める。
    float3 origin = mul(float4(airEyeTime.xyz,1), airWorldToTrain).xyz - airVolumeCenter.xyz;
    float3 direction = mul(float4(ray,0), airWorldToTrain).xyz;
    float3 inverse = rcp(lerp(-1.0,1.0,step(0.0,direction)) * max(abs(direction),0.000001));
    float3 a = (-airVolumeHalfExtents.xyz-origin) * inverse;
    float3 b = (airVolumeHalfExtents.xyz-origin) * inverse;
    float3 nearBox = min(a,b), farBox = max(a,b);
    float start = max(0,max(nearBox.x,max(nearBox.y,nearBox.z)));
    float stop = min(min(sceneDistance,airSampling.z), min(farBox.x,min(farBox.y,farBox.z)));
    if (stop <= start || airSunDirection.w < 0.5) return float4(0,0,0,airViewDepth(depth));

    int samples = (int)airShafts.w;
    float stepSize = (stop-start)/samples;
    float jitter = frac(52.9829189 * frac(dot(floor(input.position.xy),float2(0.06711056,0.00583715))));
    float distance = start + stepSize * (0.25 + jitter * 0.5);
    float litAir = 0;
    [loop] for (int i=0; i<samples; ++i)
    {
        float3 p = airEyeTime.xyz + ray * distance;
        float pattern = 1-abs(frac(dot(p,float3(0.19,0.31,0.13)) + airEyeTime.w/4096.0)*2-1);
        float density = airShafts.y * lerp(0.82,1.0,pattern*pattern*(3-2*pattern));
        // 実際の窓枠の遮蔽で光を分け、窓全体を通った光を積算する。
        litAir += density * airVisibility(p) * exp(-airShafts.y * distance) * stepSize;
        distance += stepSize;
    }
    float g = airShafts.z;
    float phase = (1-g*g)/pow(max(0.04,1+g*g-2*g*dot(ray,airSunDirection.xyz)),1.5);
    float3 light = airSunColor.rgb * airSunColor.w * (litAir * phase * 0.12 * airShafts.x);
    return float4(light,airViewDepth(depth));
}

float4 composeShaftsPS(AirScreenVertex input) : SV_TARGET
{
    int2 fullPixel = min(int2(input.position.xy),int2(airScreen.xy)-1);
    float sceneDistance = airViewDepth(airSceneDepth.Load(int3(fullPixel,0)));
    float2 texel = input.uv * airSampling.xy - 0.5;
    int2 base = int2(floor(texel));
    float2 fraction = frac(texel);
    float3 light = 0;
    float total = 0;
    const float depthTolerance = max(0.08, sceneDistance * 0.02);
    const int2 limit = int2(airSampling.xy) - 1;
    // 深度が違う隣の画素を混ぜず、窓枠や髪の輪郭へ光がにじむのを防ぐ。
    [unroll] for (int y=0; y<2; ++y) [unroll] for (int x=0; x<2; ++x)
    {
        int2 coordinate = clamp(base+int2(x,y),int2(0,0),limit);
        float4 tap = airShaftImage.Load(int3(coordinate,0));
        float2 weight2 = lerp(1-fraction,fraction,float2(x,y));
        float edge = abs(tap.a-sceneDistance)/depthTolerance;
        float weight = weight2.x*weight2.y*exp2(-edge*edge*2);
        light += tap.rgb * weight;
        total += weight;
    }
    const float3 original = light / max(total, 0.15);
    const float sharpness = airSampling.w * 2 - 1;
    [branch]
    if (abs(sharpness) < 0.001 || total < 0.15) return float4(original, 0);

    // 平坦な光量は維持し、筋の縁だけを近傍との差で調整する。
    const int2 center = int2(floor(texel + 0.5));
    const int radius = max(1, int(round(8.0 * airSampling.x / airScreen.x)));
    const int2 offsets[4] = { int2(-1, -1), int2(1, -1), int2(-1, 1), int2(1, 1) };
    float3 nearby = original;
    float nearbyWeight = 1.0;
    [unroll] for (int i = 0; i < 4; ++i)
    {
        const float4 tap = airShaftImage.Load(int3(clamp(center + offsets[i] * radius, int2(0, 0), limit), 0));
        const float edge = (tap.a - sceneDistance) / depthTolerance;
        const float weight = exp2(-edge * edge * 2);
        nearby += tap.rgb * weight;
        nearbyWeight += weight;
    }
    const float3 adjusted = max(0.0, original + sharpness * (original - nearby / nearbyWeight));
    return float4(adjusted, 0);
}
