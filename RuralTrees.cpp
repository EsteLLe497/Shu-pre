// =========================================================
// ファイルの情報[RuralTrees.cpp]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#include "main.h"
#include "RuralTrees.h"
#include "LabSurfaceTexture.h"

#include <cmath>

namespace
{
    using namespace LabLandscape;
    using Microsoft::WRL::ComPtr;
    // TreeLighting.hlsli と揃える。通常の GLB 材質は 0～2 を使う。
    constexpr float barkMaterial = 3.0f;
    constexpr float foliageMaterial = 4.0f;

    bool upload(const std::vector<VERTEX_3D>& vertices, ID3D11Buffer** result, UINT& count)
    {
        if (vertices.empty()) return false;
        count = static_cast<UINT>(vertices.size());
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = count * sizeof(VERTEX_3D);
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA initial{};
        initial.pSysMem = vertices.data();
        return SUCCEEDED(Renderer::GetDevice()->CreateBuffer(&desc, &initial, result));
    }
}

std::shared_ptr<RuralTrees::Species> RuralTrees::load(const std::string& path)
{
    const bool keyaki = path == "asset/maps/rural-town/natural-plane.glb";
    if (!keyaki && path != "asset/maps/rural-town/natural-beech.glb") return {};
    auto species = std::make_shared<Species>();
    auto* device = Renderer::GetDevice();
    const std::wstring prefix = keyaki ? L"asset/graphics-lab/keyaki" : L"asset/graphics-lab/konara";
    if (!LabSurfaceTexture::load(device, (prefix + L"-bark-color.png").c_str(), true, species->barkColor.GetAddressOf())
        || !LabSurfaceTexture::load(device, (prefix + L"-bark-relief.png").c_str(), false, species->barkRelief.GetAddressOf())
        || !LabSurfaceTexture::load(device, (prefix + L"-leaves.png").c_str(), true, species->leafColor.GetAddressOf(), true))
        return {};

    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&rasterizer, species->twoSided.GetAddressOf()))) return {};
    species->barkRepeat = keyaki ? 0.45f : 0.42f;
    species->barkBump = keyaki ? 0.52f : 0.76f;

    for (size_t index = 0; index < species->variants.size(); ++index)
    {
        constexpr TreeDetail levels[] = {TreeDetail::close, TreeDetail::middle, TreeDetail::distant};
        const auto seed = static_cast<std::uint32_t>((keyaki ? 497 : 831) + index * 353);
        for (size_t lod = 0; lod < species->variants[index].size(); ++lod)
        {
            auto& mesh = species->variants[index][lod];
            const auto tree = buildTree(keyaki ? TreeSpecies::keyaki : TreeSpecies::konara, seed, levels[lod]);
            if (!upload(tree.bark, mesh.bark.GetAddressOf(), mesh.barkCount)
                || !upload(tree.foliage, mesh.foliage.GetAddressOf(), mesh.foliageCount))
                return {};

            for (const auto* vertices : {&tree.bark, &tree.foliage})
            {
                for (const auto& v : *vertices)
                {
                    species->halfExtents.x = std::max(species->halfExtents.x, std::abs(v.Position.x));
                    species->halfExtents.z = std::max(species->halfExtents.z, std::abs(v.Position.z));
                }
            }
        }
    }
    return species;
}

RuralTrees::Mesh& RuralTrees::select(Species& species, size_t variation, float distanceSquared, int& lod)
{
    // 近づく距離と離れる距離をずらし、境目で枝葉の形が交互に出るのを防ぐ。
    constexpr float nearDistance = 30.0f, farDistance = 72.0f;
    const float nearBoundary = nearDistance + (lod < 0 ? 0.0f : (lod == 0 ? 2.0f : -2.0f));
    const float farBoundary = farDistance + (lod < 0 ? 0.0f : (lod == 2 ? -4.0f : 4.0f));
    if (distanceSquared > farBoundary * farBoundary) lod = 2;
    else if (distanceSquared > nearBoundary * nearBoundary) lod = 1;
    else lod = 0;
    return species.variants[variation % species.variants.size()][lod];
}

void RuralTrees::draw(const Species& species, const Mesh& mesh, bool shadowPass, UINT instances)
{
    auto* context = Renderer::GetDeviceContext();
    ComPtr<ID3D11RasterizerState> previous;
    if (!shadowPass)
    {
        context->RSGetState(previous.GetAddressOf());
        context->RSSetState(species.twoSided.Get());
    }
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const UINT stride = sizeof(VERTEX_3D), offset = 0;
    MATERIAL material{};
    material.Diffuse = {1, 1, 1, 1};
    material.TextureEnable = !shadowPass;
    // 枝と葉を同じ風で動かし、色描画と影のシルエットを揃える。
    material.Specular = {0.011f, 0.004f, 0.43f, 1.0f};
    material.Emission = {species.barkRepeat, species.barkBump, 0, 0};
    material.Shininess = barkMaterial;
    const auto surface = [&](ID3D11Buffer* vertices, ID3D11ShaderResourceView* texture, UINT count) {
        Renderer::SetMaterial(material);
        context->PSSetShaderResources(0, 1, &texture);
        context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
        if (instances) context->DrawInstanced(count, instances, 0, 0);
        else context->Draw(count, 0);
    };
    if (!shadowPass) context->PSSetShaderResources(16, 1, species.barkRelief.GetAddressOf());
    surface(mesh.bark.Get(), species.barkColor.Get(), mesh.barkCount);
    material.Emission = {};
    material.Shininess = foliageMaterial;
    material.TextureEnable = TRUE;
    material.AlphaCutoff = LabSurfaceTexture::leafAlphaCutoff;
    surface(mesh.foliage.Get(), species.leafColor.Get(), mesh.foliageCount);
    if (!shadowPass) context->RSSetState(previous.Get());
}
