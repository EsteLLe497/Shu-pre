// =========================================================
// ファイルの情報[RuralShadowPS.hlsl]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#include "common.hlsl"
#include "TreeLighting.hlsli"

Texture2D Albedo : register(t0);
SamplerState SurfaceSampler : register(s0);

void main(PS_IN input)
{
    // 通常描画と同じしきい値で葉の隙間を抜く。半透明の部品は影に含めない。
    if (Material.AlphaBlend)
        discard;
    float alpha = Material.Shininess == LabTreeFoliage ? 1.0 : input.Diffuse.a;
    if (Material.TextureEnable)
        alpha *= Albedo.Sample(SurfaceSampler, input.TexCoord).a;
    clip(alpha - Material.AlphaCutoff);
}
