#pragma once
#include <d3d11.h>
#include <wrl/client.h>

class AnimationModel;

// The caller binds the same vertex transform as the live pose.
class PoseGhost
{
public:
    bool draw(AnimationModel& model, float opacity);
private:
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
    bool attempted = false;
    bool init();
};
