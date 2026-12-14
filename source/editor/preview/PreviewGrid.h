#pragma once
#include <wrl/client.h>
#include <d3d11.h>

class PreviewGrid
{
public:
    void init();
    void draw(float spacing) const;
private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> lines;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel;
    UINT count = 0;
};
