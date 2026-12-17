// =========================================================
// ファイルの情報[RuralTrees.h]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#pragma once

#include "editor/graphicsLab/GraphicsLabGeometry.h"
#include "framework/Collision.h"
#include <memory>
#include <wrl/client.h>

namespace RuralTrees
{
    // Maximum displacement at 20 m/s, including crosswind flutter.
    constexpr float windReach = 0.15f;

    struct Mesh
    {
        Microsoft::WRL::ComPtr<ID3D11Buffer> bark, foliage;
        UINT barkCount = 0, foliageCount = 0;
        std::vector<XMFLOAT4X4> instances;
        std::unique_ptr<MeshCollider> selection;
    };

    struct Species
    {
        std::array<std::array<Mesh, 3>, 3> variants;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> barkColor, barkRelief, leafColor;
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> twoSided;
        DirectX::XMFLOAT3 halfExtents{0.0f, 0.5f, 0.0f};
        BoundingBox selectionBounds{};
        float barkRepeat = 0.0f;
        float barkBump = 0.0f;
        LabLandscape::TreeSpecies type = LabLandscape::TreeSpecies::konara;
        std::array<std::unique_ptr<MeshCollider>, 3> colliders;
    };

    std::shared_ptr<Species> load(const std::string& path);
    Mesh& select(Species& species, size_t variation, float distanceSquared, int& lod);
    const MeshCollider* collisionMesh(Species& species, size_t variation);
    const MeshCollider* selectionMesh(Species& species, size_t variation, int lod);
    void draw(const Species& species, const Mesh& mesh, bool shadowPass, UINT instances = 0);
}
