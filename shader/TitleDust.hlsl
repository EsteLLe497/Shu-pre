// =========================================================
// ファイルの情報[TitleDust.hlsl]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "TitleAtmosphereCommon.hlsli"

struct DustVertex
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 center : TEXCOORD1;
    float depth : TEXCOORD2;
    float opacity : TEXCOORD3;
    float softness : TEXCOORD4;
};

DustVertex dustVS(uint vertexId : SV_VertexID)
{
    uint id = vertexId/6;
    uint cornerId = vertexId%6;
    const float2 corners[6] = {float2(-1,1),float2(1,1),float2(-1,-1),float2(-1,-1),float2(1,1),float2(1,-1)};
    float2 corner = corners[cornerId];
    float3 seed = float3(airHash(id*7.13+1),airHash(id*13.71+8),airHash(id*29.31+17));
    float3 rate = float3(floor(seed.x*7)-3,-4-floor(seed.y*9),floor(seed.z*7)-3)/4096.0;
    float3 unit = frac(seed+airEyeTime.w*rate)*2-1;
    float wave = airEyeTime.w * (6.283185*96/4096.0) + seed.x*6.283185;
    unit.xz += float2(sin(wave),cos(wave*2+seed.y*6.283185))*0.018;
    float3 local = airVolumeCenter.xyz + unit * airVolumeHalfExtents.xyz;
    float3 world = mul(float4(local,1),airTrainToWorld).xyz;
    float4 clipPosition = mul(float4(world,1),airViewProjection);
    float nearBlur = airParticleStyle.x * saturate((0.9-clipPosition.w)/0.75);
    float radius = airDust.x * lerp(0.45,1.6,seed.z) * (1+nearBlur*3);
    float edge = saturate((1-max(abs(unit.x),max(abs(unit.y),abs(unit.z))))*24);
    float life = frac(airEyeTime.w/128.0+seed.y);
    float fade = smoothstep(0,0.08,life)*(1-smoothstep(0.92,1,life));
    float nearFade = smoothstep(0.14,0.40,clipPosition.w);
    float sparkle = 0.7+0.3*sin(wave*2+seed.z*6.283185);
    DustVertex output;
    output.position = clipPosition;
    output.position.xy += corner * radius * airParticleStyle.w * float2(airScreen.y/airScreen.x,1);
    output.uv = corner;
    output.center = world;
    output.depth = clipPosition.w;
    output.opacity = edge*fade*nearFade*sparkle/(1+nearBlur*2);
    output.softness = nearBlur;
    return output;
}

float4 dustPS(DustVertex input) : SV_TARGET
{
    float radius2 = dot(input.uv,input.uv);
    clip(1-radius2);
    int2 pixel = clamp(int2(input.position.xy),int2(0,0),int2(airScreen.xy)-1);
    float sceneDistance = airViewDepth(airSceneDepth.Load(int3(pixel,0)));
    float softDepth = saturate((sceneDistance-input.depth)/airDust.w);
    float halo = exp2(-radius2*lerp(6.5,3.5,input.softness));
    float core = exp2(-radius2*36)*0.25*(1-input.softness);
    float alpha = (halo+core)*(1-smoothstep(0.72,1,radius2))*softDepth*input.opacity;
    clip(alpha-0.001);
    float lit = airVisibility(input.center);
    float energy = 0.003+0.16*lit*airSunColor.w;
    float3 color = airSunColor.rgb * (energy * airDust.y * alpha);
    // プリマルチプライドの加算合成。粒子の並べ替えと毎フレーム転送を不要にする。
    return float4(color,alpha);
}
