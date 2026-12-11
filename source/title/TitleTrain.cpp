// =========================================================
// ファイルの情報[TitleTrain.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleTrain.h"
#include "world/Scenery.h"
#include <cstring>

namespace
{
    // train_inside.fbx の窓側の座席、手すり、壁、床の材質を割り当てる。
    enum Surface : unsigned int { other = 1, fabric, paint, floor, metal, greenFabric, seatArms };

    unsigned int surfaceFor(const char* name, const char* mesh)
    {
        const auto is = [&](const char* expected) { return std::strcmp(name, expected) == 0; };
        if (is("Material.010")) return greenFabric;
        if (is("Material.007") && std::strcmp(mesh, "Circle.009") == 0) return seatArms;
        if (is("Material.001")) return floor;
        if (is("Material.004") || is("Material.008")) return paint;
        return other;
    }

    struct CabinSurfaceFrame
    {
        XMFLOAT4X4 worldToCabin;
        XMFLOAT4 scaleAndCoastalLight;
        XMFLOAT4 halfExtentsAndWindowLight;
    };
}

// =========================================================
// Game側と共通の背景モデル読み込み・描画を利用
// =========================================================
void TitleTrain::Init()
{
    m_Layer = 1;
    trainModel = Scenery::load("asset/model/Objects/train_inside.fbx", surfaceFor);
    if (!trainModel) return;
    Renderer::CreateVertexShader(surfaceVertex.GetAddressOf(), surfaceLayout.GetAddressOf(), "shader/TitleShadowVS.cso");
    Renderer::CreatePixelShader(surfacePixel.GetAddressOf(), "shader/TitleTrainPS.cso");
    D3D11_BUFFER_DESC desc{};
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    desc.ByteWidth = sizeof(CabinSurfaceFrame);
    Renderer::GetDevice()->CreateBuffer(&desc, nullptr, surfaceConstants.GetAddressOf());
}

void TitleTrain::Uninit()
{
    trainModel.reset();
    surfaceVertex.Reset();
    surfaceLayout.Reset();
    surfacePixel.Reset();
    surfaceConstants.Reset();
    GameObject::Uninit();
}

void TitleTrain::Draw()
{
    if (!trainModel) return;
    const auto world = GetMatrx();
    if (!surfaceVertex || !surfaceLayout || !surfacePixel || !surfaceConstants)
    {
        Scenery::draw(*trainModel, world, false);
        return;
    }

    bindCabinLighting();
    auto* context = Renderer::GetDeviceContext();
    context->IASetInputLayout(surfaceLayout.Get());
    context->VSSetShader(surfaceVertex.Get(), nullptr, 0);
    context->PSSetShader(surfacePixel.Get(), nullptr, 0);
    trainModel->mesh.drawAt(world);
    unbindCabinLighting();
}

bool TitleTrain::bindCabinLighting()
{
    if (!surfaceConstants || !trainModel) return false;
    auto* context = Renderer::GetDeviceContext();
    CabinSurfaceFrame frame{};
    XMStoreFloat4x4(&frame.worldToCabin, XMMatrixTranspose(XMMatrixInverse(nullptr, GetMatrx())));
    const auto scale = GetScale();
    const auto half = modelHalfExtents();
    frame.scaleAndCoastalLight = { scale.x,scale.y,scale.z,coastalLight };
    frame.halfExtentsAndWindowLight = { half.x*scale.x,half.y*scale.y,half.z*scale.z,windowLight };
    context->UpdateSubresource(surfaceConstants.Get(), 0, nullptr, &frame, 0, 0);
    context->PSSetConstantBuffers(8, 1, surfaceConstants.GetAddressOf());
    return true;
}

void TitleTrain::unbindCabinLighting()
{
    ID3D11Buffer* noFrame = nullptr;
    Renderer::GetDeviceContext()->PSSetConstantBuffers(8, 1, &noFrame);
}

unsigned int TitleTrain::missingTextures() const
{
    return trainModel ? trainModel->mesh.missingTextures() : 0;
}

void TitleTrain::drawShadow()
{
    if (trainModel) trainModel->mesh.drawShadow(GetMatrx());
}

XMFLOAT3 TitleTrain::modelHalfExtents() const
{
    return trainModel ? trainModel->halfExtents() : XMFLOAT3{};
}
