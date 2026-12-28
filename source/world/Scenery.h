#pragma once

#include <DirectXCollision.h>
#include <memory>
#include <vector>

#include "graphics/animation/animationModel.h"
#include "framework/Collision.h"

namespace RuralTrees { struct Species; }

namespace Scenery
{
    struct TreeInstance
    {
        size_t variation = 0;
        int lod = -1;
    };

    struct Model
    {
        AnimationModel mesh{ nullptr };
        std::shared_ptr<RuralTrees::Species> trees;
        std::shared_ptr<Model> farModel;
        XMFLOAT3 farScale{ 1, 1, 1 };
        std::vector<XMFLOAT4X4> instances;
        XMFLOAT3 halfExtents() const;
        const MeshCollider* collisionMesh(size_t variation);
        const MeshCollider* selectionMesh(const TreeInstance& instance);
        BoundingBox selectionBounds() const;
        ~Model() { mesh.Uninit(); }

    private:
        std::unique_ptr<MeshCollider> m_collider;
        std::unique_ptr<MeshCollider> m_selectionMesh;
    };

    std::shared_ptr<Model> load(const std::string& path, AnimationModel::SurfaceMaterialClassifier classify = nullptr);
    void begin(FXMMATRIX view, CXMMATRIX projection, float dt, XMFLOAT2 windVelocity = {2.4f, 1.8f});
    void beginShadow(const BoundingOrientedBox& region, ID3D11PixelShader* depthPixel);
    void endShadow();
    BoundingBox bounds(const Model& model, FXMMATRIX world);
    bool visible(const BoundingBox& box);
    bool visible(const Model& model, FXMMATRIX world);
    bool selectSurface(Model& model, const TreeInstance& instance, FXMMATRIX world,
        FXMVECTOR origin, FXMVECTOR direction, float& distance);
    void draw(Model& model, FXMMATRIX world, bool allowInstancing, TreeInstance* treeInstance = nullptr);
    void flush();
    void reset();
}
