#include "framework/main.h"
#include "graphics/renderer.h"
#include "editor/preview/PreviewGrid.h"

void PreviewGrid::init()
{
    Renderer::CreateVertexShader(vertex.GetAddressOf(), layout.GetAddressOf(), "shader\\unlitTextureVS.cso");
    Renderer::CreatePixelShader(pixel.GetAddressOf(), "shader\\unlitTexturePS.cso");
    constexpr int radius = 40;
    std::vector<VERTEX_3D> vertices;
    for (int i = -radius; i <= radius; ++i)
    {
        const float p = static_cast<float>(i);
        const float fade = 1.0f - fabsf(p) / radius;
        const float alpha = (i % 5 == 0 ? 0.48f : 0.19f) * fade;
        const XMFLOAT4 color{ 0.57f, 0.66f, 0.77f, alpha };
        const auto x = i == 0 ? XMFLOAT4{ 0.97f, 0.32f, 0.32f, 0.8f } : color;
        const auto z = i == 0 ? XMFLOAT4{ 0.28f, 0.59f, 1.0f, 0.8f } : color;
        vertices.push_back({ { -radius, 0, p }, {}, x, {} });
        vertices.push_back({ {  radius, 0, p }, {}, x, {} });
        vertices.push_back({ { p, 0, -radius }, {}, z, {} });
        vertices.push_back({ { p, 0,  radius }, {}, z, {} });
    }
    count = static_cast<UINT>(vertices.size());
    D3D11_BUFFER_DESC desc{};
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.ByteWidth = count * sizeof(VERTEX_3D);
    D3D11_SUBRESOURCE_DATA data{ vertices.data() };
    Renderer::GetDevice()->CreateBuffer(&desc, &data, lines.GetAddressOf());
}

void PreviewGrid::draw(float spacing) const
{
    if (!lines || !layout || !vertex || !pixel) return;
    auto* context = Renderer::GetDeviceContext();
    const UINT stride = sizeof(VERTEX_3D), offset = 0;
    Renderer::SetWorldMatrix(XMMatrixScaling(spacing, 1, spacing));
    MATERIAL material{};
    material.Diffuse = { 1,1,1,1 };
    Renderer::SetMaterial(material);
    context->IASetInputLayout(layout.Get());
    context->VSSetShader(vertex.Get(), nullptr, 0);
    context->PSSetShader(pixel.Get(), nullptr, 0);
    context->IASetVertexBuffers(0, 1, lines.GetAddressOf(), &stride, &offset);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    context->Draw(count, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
