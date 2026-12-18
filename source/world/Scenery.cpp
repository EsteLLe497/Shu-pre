#include "framework/main.h"
#include "graphics/renderer.h"
#include "world/Scenery.h"
#include "framework/RuntimeProfiler.h"
#include "world/RuralTrees.h"

#include <algorithm>
#include <cstring>
#include <optional>
#include <unordered_map>
#include <wrl/client.h>

namespace
{
    using Microsoft::WRL::ComPtr;
    std::unordered_map<std::string, std::weak_ptr<Scenery::Model>> models;
    std::optional<BoundingFrustum> frustum;
    std::optional<BoundingOrientedBox> shadowRegion;
    ID3D11PixelShader* shadowPixel = nullptr;
    struct Batch
    {
        Scenery::Model* model;
        RuralTrees::Mesh* tree = nullptr;

        std::vector<XMFLOAT4X4>& instances() const { return tree ? tree->instances : model->instances; }

        void draw(UINT count) const
        {
            if (tree) RuralTrees::draw(*model->trees, *tree, shadowPixel != nullptr, count);
            else model->mesh.drawInstances(count);
        }

        void drawAt(FXMMATRIX world) const
        {
            if (tree)
            {
                Renderer::SetWorldMatrix(world);
                RuralTrees::draw(*model->trees, *tree, shadowPixel != nullptr);
            }
            else model->mesh.drawAt(world);
        }
    };
    std::vector<Batch> batches;
    struct Deferred
    {
        Scenery::Model* model;
        XMFLOAT4X4 world;
    };
    std::vector<Deferred> deferred;
    constexpr UINT instancesPerUpload = 2048;
    float windTime = 0.0f;
    XMFLOAT2 windVelocity{2.4f, 1.8f};
    constexpr float meadowDetailDistance = 8.0f;

    float distanceFromCameraSquared(FXMMATRIX world)
    {
        if (!frustum) return 0.0f;
        const auto delta = world.r[3] - XMLoadFloat3(&frustum->Origin);
        return XMVectorGetX(XMVector3LengthSq(delta));
    }

    Scenery::Model& detailModel(Scenery::Model& model, float distanceSquared, XMMATRIX& transform)
    {
        if (!model.farModel || distanceSquared <= meadowDetailDistance * meadowDetailDistance) return model;
        transform = XMMatrixScalingFromVector(XMLoadFloat3(&model.farScale)) * transform;
        return *model.farModel;
    }

    struct Pipeline
    {
        ComPtr<ID3D11InputLayout> layout, instancedLayout;
        ComPtr<ID3D11VertexShader> vertex, instancedVertex;
        ComPtr<ID3D11PixelShader> pixel;
        ComPtr<ID3D11Buffer> instanceBuffer;
        ComPtr<ID3D11Buffer> wind;
    };
    Pipeline pipeline;

    void bind(bool instanced)
    {
        auto* context = Renderer::GetDeviceContext();
        context->IASetInputLayout(instanced ? pipeline.instancedLayout.Get() : pipeline.layout.Get());
        context->VSSetShader(instanced ? pipeline.instancedVertex.Get() : pipeline.vertex.Get(), nullptr, 0);
        context->PSSetShader(shadowPixel ? shadowPixel : pipeline.pixel.Get(), nullptr, 0);
        context->VSSetConstantBuffers(12, 1, pipeline.wind.GetAddressOf());
    }

    bool initialize()
    {
        if (pipeline.vertex && pipeline.layout && pipeline.pixel) return true;
        Renderer::CreateVertexShader(pipeline.vertex.ReleaseAndGetAddressOf(),
            pipeline.layout.ReleaseAndGetAddressOf(), "shader\\litTextureVS.cso");
        Renderer::CreatePixelShader(pipeline.pixel.ReleaseAndGetAddressOf(), "shader\\litTexturePS.cso");
        if (!pipeline.vertex || !pipeline.layout || !pipeline.pixel) return false;

        D3D11_BUFFER_DESC windDesc{};
        windDesc.ByteWidth = sizeof(XMFLOAT4);
        windDesc.Usage = D3D11_USAGE_DEFAULT;
        windDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        const XMFLOAT4 wind{ windTime, windVelocity.x, windVelocity.y, 0 };
        D3D11_SUBRESOURCE_DATA initialWind{};
        initialWind.pSysMem = &wind;
        Renderer::GetDevice()->CreateBuffer(&windDesc, &initialWind, pipeline.wind.ReleaseAndGetAddressOf());

        Renderer::CreateVertexShader(pipeline.instancedVertex.ReleaseAndGetAddressOf(),
            pipeline.instancedLayout.ReleaseAndGetAddressOf(), "shader\\litInstancedVS.cso", true);
        if (pipeline.instancedVertex && pipeline.instancedLayout)
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = instancesPerUpload * sizeof(XMFLOAT4X4);
            desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            Renderer::GetDevice()->CreateBuffer(&desc, nullptr, pipeline.instanceBuffer.ReleaseAndGetAddressOf());
        }
        return true;
    }
}

std::shared_ptr<Scenery::Model> Scenery::load(const std::string& path, AnimationModel::SurfaceMaterialClassifier classify)
{
    if (!classify)
        if (auto shared = models[path].lock()) return shared;
    auto model = std::make_shared<Model>();
    if (!initialize()) return {};
    // 既存マップの保存名を使い、Graphics Lab の木に置き換える。担当:ozawa souma        日付:2026/11/29
    model->trees = RuralTrees::load(path);
    if (!model->trees)
    {
        // 駅舎や線路の細かい模様を、遠くからも安定して縮小する。
        model->mesh.enableTextureMipmaps();
        if (!model->mesh.tryLoad(path.c_str(), true, classify)) return {};
    }
    if (!classify) models[path] = model;
    if (path == "asset/maps/rural-town/wild-meadow-grass.glb")
    {
        model->farModel = load("asset/maps/rural-town/wild-meadow-grass-far.glb");
        if (model->farModel)
        {
            const auto detailed = model->mesh.staticHalfExtents();
            const auto reduced = model->farModel->mesh.staticHalfExtents();
            if (reduced.x > 0 && reduced.y > 0 && reduced.z > 0)
                model->farScale = { detailed.x / reduced.x, detailed.y / reduced.y, detailed.z / reduced.z };
            else
                model->farModel.reset();
        }
    }
    return model;
}

XMFLOAT3 Scenery::Model::halfExtents() const
{
    return trees ? trees->halfExtents : mesh.staticHalfExtents();
}

const MeshCollider* Scenery::Model::collisionMesh(size_t variation)
{
    if (trees) return RuralTrees::collisionMesh(*trees, variation);
    if (!m_collider)
    {
        m_collider = std::make_unique<MeshCollider>();
        mesh.loadStaticCollider(*m_collider);
    }
    return m_collider->triangles().empty() ? nullptr : m_collider.get();
}

const MeshCollider* Scenery::Model::selectionMesh(const TreeInstance& instance)
{
    if (trees) return RuralTrees::selectionMesh(*trees, instance.variation, instance.lod);
    if (mesh.windReach() == 0.0f) return collisionMesh(instance.variation);
    if (!m_selectionMesh)
    {
        m_selectionMesh = std::make_unique<MeshCollider>();
        mesh.loadStaticCollider(*m_selectionMesh, true);
    }
    return m_selectionMesh->triangles().empty() ? nullptr : m_selectionMesh.get();
}

BoundingBox Scenery::Model::selectionBounds() const
{
    return trees ? trees->selectionBounds : BoundingBox({ 0, 0, 0 }, halfExtents());
}

void Scenery::begin(FXMMATRIX view, CXMMATRIX projection, float dt, XMFLOAT2 velocity)
{
    BoundingFrustum local(projection);
    local.Transform(frustum.emplace(), XMMatrixInverse(nullptr, view));
    windTime += std::max(0.0f, dt);
    windVelocity = velocity;
    if (pipeline.wind)
    {
        const XMFLOAT4 wind{ windTime, windVelocity.x, windVelocity.y, 0 };
        Renderer::GetDeviceContext()->UpdateSubresource(pipeline.wind.Get(), 0, nullptr, &wind, 0, 0);
    }
}

BoundingBox Scenery::bounds(const Model& model, FXMMATRIX world)
{
    const BoundingBox local({ 0, 0, 0 }, model.halfExtents());
    BoundingBox transformed;
    local.Transform(transformed, world);
    const float reach = model.trees ? RuralTrees::windReach : model.mesh.windReach();
    const float padding = reach * XMVectorGetX(XMVector3Length(world.r[1]));
    transformed.Extents.x += padding;
    transformed.Extents.z += padding;
    return transformed;
}

// 画面の外にある木も光源側の範囲に入れば影を落とす。担当:ozawa souma        日付:2026/11/29
void Scenery::beginShadow(const BoundingOrientedBox& region, ID3D11PixelShader* depthPixel)
{
    shadowRegion = region;
    shadowPixel = depthPixel;
}

void Scenery::endShadow()
{
    flush();
    shadowPixel = nullptr;
    shadowRegion.reset();
}

bool Scenery::visible(const BoundingBox& box)
{
    if (shadowRegion) return shadowRegion->Intersects(box);
    return !frustum || frustum->Intersects(box);
}

bool Scenery::visible(const Model& model, FXMMATRIX world)
{
    return visible(bounds(model, world));
}

bool Scenery::selectSurface(Model& model, const TreeInstance& instance, FXMMATRIX world,
    FXMVECTOR origin, FXMVECTOR direction, float& distance)
{
    auto transform = world;
    auto& detail = detailModel(model, distanceFromCameraSquared(world), transform);
    const auto* mesh = detail.selectionMesh(instance);
    return mesh && mesh->raycast(transform, origin, direction, distance);
}

void Scenery::draw(Model& model, FXMMATRIX world, bool allowInstancing, TreeInstance* treeInstance)
{
    XMMATRIX transform = world;
    const float distanceSquared = model.farModel || model.trees ? distanceFromCameraSquared(world) : 0.0f;
    auto* selected = &detailModel(model, distanceSquared, transform);
    Batch batch{selected};
    if (model.trees)
    {
        TreeInstance initial{};
        auto& tree = treeInstance ? *treeInstance : initial;
        batch.tree = &RuralTrees::select(*model.trees, tree.variation, distanceSquared, tree.lod);
    }
    if (allowInstancing && pipeline.instanceBuffer)
    {
        if (!batch.tree && selected->mesh.hasTransparentParts())
            XMStoreFloat4x4(&deferred.emplace_back(Deferred{ selected, {} }).world, transform);
        else
        {
            auto& instances = batch.instances();
            if (instances.empty()) batches.push_back(batch);
            XMStoreFloat4x4(&instances.emplace_back(), transform);
        }
        return;
    }
    bind(false);
    batch.drawAt(transform);
}

void Scenery::flush()
{
    if (batches.empty() && deferred.empty()) return;
    // Benchmark only: discard camera batches, keeping the shadow pass intact.
    if (!shadowPixel && RuntimeProfiler::omitPass(RuntimeProfiler::Pass::batch))
    {
        for (const auto& batch : batches) batch.instances().clear();
        batches.clear();
        deferred.clear();
        return;
    }
    if (!batches.empty()) bind(true);
    auto* context = Renderer::GetDeviceContext();
    ID3D11Buffer* buffer = pipeline.instanceBuffer.Get();
    const UINT stride = sizeof(XMFLOAT4X4), offset = 0;
    context->IASetVertexBuffers(1, 1, &buffer, &stride, &offset);
    for (const auto& batch : batches)
    {
        auto& instances = batch.instances();
        for (size_t i = 0; i < instances.size(); i += instancesPerUpload)
        {
            const size_t count = std::min<size_t>(instancesPerUpload, instances.size() - i);
            D3D11_MAPPED_SUBRESOURCE upload{};
            if (SUCCEEDED(context->Map(buffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &upload)))
            {
                std::memcpy(upload.pData, instances.data() + i, count * stride);
                context->Unmap(buffer, 0);
                batch.draw(static_cast<UINT>(count));
            }
            else
            {
                bind(false);
                for (size_t j = i; j < i + count; ++j)
                    batch.drawAt(XMLoadFloat4x4(&instances[j]));
                bind(true);
            }
        }
        instances.clear();
    }
    ID3D11Buffer* none = nullptr;
    context->IASetVertexBuffers(1, 1, &none, &stride, &offset);
    batches.clear();
    if (!deferred.empty()) bind(false);
    for (const auto& item : deferred) item.model->mesh.drawAt(XMLoadFloat4x4(&item.world));
    deferred.clear();
}

void Scenery::reset()
{
    frustum.reset();
    shadowRegion.reset();
    shadowPixel = nullptr;
    models.clear();
    batches.clear();
    deferred.clear();
    windTime = 0.0f;
    windVelocity = {2.4f, 1.8f};
    pipeline = {};
}
