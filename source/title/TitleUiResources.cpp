// =========================================================
// ファイルの情報[TitleUiResources.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleUi.h"
#include "DirectXTex/DirectXTex.h"

namespace
{
    ImFont* japaneseFont=nullptr;
    ImFont* englishFont=nullptr;
}

// ImGuiの生成時に登録し、ゲーム中にフォントを読み直さない。
void TitleUi::initFonts()
{
    auto* atlas=ImGui::GetIO().Fonts;
    const char* japanese="asset/fonts/title/ShipporiMincho-Regular.ttf";
    const char* english="asset/fonts/title/BodoniModa.ttf";
    if (GetFileAttributesA(japanese)!=INVALID_FILE_ATTRIBUTES)
        japaneseFont=atlas->AddFontFromFileTTF(japanese,34);
    if (GetFileAttributesA(english)!=INVALID_FILE_ATTRIBUTES)
        englishFont=atlas->AddFontFromFileTTF(english,24);
}

void TitleUi::resetFonts() { japaneseFont=englishFont=nullptr; }
ImFont* TitleUi::fontFor(int index) const
{
    if (index==0 && japaneseFont) return japaneseFont;
    if (index==1 && englishFont) return englishFont;
    return ImGui::GetFont();
}

// 元画像は変更せず、採用した上段のαだけを小さなUIテクスチャへ転送する。
// 白いマスクにしておくことで、GUIの文字色をロゴにもそのまま適用できる。
bool TitleUi::loadLogo()
{
    // 初回タイトルはメインスレッド、再読込はローダーからも呼ばれる。
    // WICに必要なCOMをこのスコープで確保し、既存の初期化状態を保つ。
    struct ComScope
    {
        HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        ~ComScope() { if (SUCCEEDED(result)) CoUninitialize(); }
    } com;
    if (FAILED(com.result) && com.result!=RPC_E_CHANGED_MODE) return false;
    DirectX::ScratchImage source,converted,resized;
    if (FAILED(DirectX::LoadFromWICFile(L"asset/ui/title/summer-recollection-logo.png",
        DirectX::WIC_FLAGS_IGNORE_SRGB,nullptr,source))) return false;
    const auto* image=source.GetImage(0,0,0);
    if (!image) return false;
    if (image->format!=DXGI_FORMAT_R8G8B8A8_UNORM)
    {
        if (FAILED(DirectX::Convert(*image,DXGI_FORMAT_R8G8B8A8_UNORM,
            DirectX::TEX_FILTER_DEFAULT,0,converted))) return false;
        image=converted.GetImage(0,0,0);
    }
    // デザイン基準の1280pxへ揃えてから、採用した上段を切り出す。
    if (image->width!=1280 || image->height!=1280)
    {
        if (FAILED(DirectX::Resize(*image,1280,1280,DirectX::TEX_FILTER_LINEAR,resized))) return false;
        image=resized.GetImage(0,0,0);
    }
    constexpr unsigned int width=1280, height=400, top=96;
    if (image->width<width || image->height<top+height) return false;
    std::vector<unsigned char> pixels(width*height*4,255);
    for (unsigned int y=0;y<height;++y)
        for (unsigned int x=0;x<width;++x)
            pixels[(y*width+x)*4+3]=image->pixels[(y+top)*image->rowPitch+x*4+3];
    D3D11_TEXTURE2D_DESC description{};
    description.Width=width; description.Height=height;
    description.MipLevels=description.ArraySize=description.SampleDesc.Count=1;
    description.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    description.Usage=D3D11_USAGE_IMMUTABLE;
    description.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA initial{pixels.data(),width*4,0};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    auto* device=Renderer::GetDevice();
    return SUCCEEDED(device->CreateTexture2D(&description,&initial,texture.GetAddressOf()))
        && SUCCEEDED(device->CreateShaderResourceView(texture.Get(),nullptr,logo.GetAddressOf()));
}
