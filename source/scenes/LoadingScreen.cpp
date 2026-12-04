#include "framework/main.h"
#include "graphics/renderer.h"
#include "editor/ToonPanel.h"
#include "scenes/LoadingScreen.h"
#include "imgui/imgui.h"
#include <cmath>
#include <wrl/client.h>

namespace
{
    using Microsoft::WRL::ComPtr;

    constexpr float approachSeconds = 1.30f;
    constexpr float fadeSeconds = 0.12f;
    constexpr float approachDistance = 184.0f;
    constexpr float travelSpeed = 2.0f * approachDistance / approachSeconds;

    struct Artwork
    {
        ComPtr<ID3D11ShaderResourceView> texture;
        float aspect = 1.0f;

        ImTextureID id() const { return reinterpret_cast<ImTextureID>(texture.Get()); }
    };

    Artwork landscape;
    Artwork train;
    Artwork station;
    ImFont* loadingFont = nullptr;
    constexpr float loadingFontSize = 46.0f;

    float smoothstep(float from, float to, float value)
    {
        const float t = std::max(0.0f, std::min(1.0f, (value - from) / (to - from)));
        return t * t * (3.0f - 2.0f * t);
    }

    Artwork loadArtwork(const wchar_t* path, size_t textureWidth)
    {
        using namespace DirectX;
        ScratchImage original, rgba, reduced, mipmaps;
        if (FAILED(LoadFromWICFile(path, WIC_FLAGS_FORCE_RGB | WIC_FLAGS_IGNORE_SRGB, nullptr, original)))
            return {};

        const Image* image = original.GetImage(0, 0, 0);
        if (image->format != DXGI_FORMAT_R8G8B8A8_UNORM)
        {
            if (FAILED(Convert(*image, DXGI_FORMAT_R8G8B8A8_UNORM, TEX_FILTER_DEFAULT, 0, rgba)))
                return {};
            image = rgba.GetImage(0, 0, 0);
        }
        if (image->width > textureWidth)
        {
            const size_t height = std::max<size_t>(2, textureWidth * image->height / image->width);
            if (FAILED(Resize(*image, textureWidth, height, TEX_FILTER_FANT, reduced))) return {};
            image = reduced.GetImage(0, 0, 0);
        }
        if (FAILED(GenerateMipMaps(*image, TEX_FILTER_BOX, 0, mipmaps))) return {};

        Artwork result;
        result.aspect = static_cast<float>(image->width) / static_cast<float>(image->height);
        if (FAILED(CreateShaderResourceView(Renderer::GetDevice(), mipmaps.GetImages(), mipmaps.GetImageCount(),
            mipmaps.GetMetadata(), result.texture.GetAddressOf()))) return {};
        return result;
    }

    struct Vignette
    {
        ImVec2 origin;
        ImVec2 size;

        float opacityAt(const ImVec2& point) const
        {
            const float u = (point.x - origin.x) / size.x;
            const float v = (point.y - origin.y) / size.y;
            const float x = (u - 0.5f) / 0.56f;
            const float y = (v - 0.53f) / 0.61f;
            const float edge = 1.0f - std::sqrt(x * x + y * y);
            return smoothstep(0.0f, 0.38f, edge)
                * smoothstep(0.0f, 0.16f, std::min(u, 1.0f - u))
                * smoothstep(0.0f, 0.14f, std::min(v, 1.0f - v));
        }
    };

    float mirroredU(float u)
    {
        const float cycle = u - 2.0f * std::floor(u * 0.5f);
        return 1.0f - std::fabs(cycle - 1.0f);
    }

    void drawMaskedArtwork(ImDrawList& draw, const Artwork& art, const Vignette& vignette,
        const ImVec2& origin, const ImVec2& size, float opacity, float slide = 0.0f)
    {
        constexpr int columns = 40;
        constexpr int rows = 20;
        const float slideRatio = slide / vignette.size.x;

        // Keep the vignette in screen space while the landscape scrolls behind it.
        draw.PushTexture(art.id());
        for (int row = 0; row < rows; ++row)
        {
            const float v0 = static_cast<float>(row) / rows;
            const float v1 = static_cast<float>(row + 1) / rows;
            const float slide0 = slideRatio * smoothstep(0.745f, 0.83f, v0);
            const float slide1 = slideRatio * smoothstep(0.745f, 0.83f, v1);
            const float y0 = origin.y + size.y * v0;
            const float y1 = origin.y + size.y * v1;
            for (int column = 0; column < columns; ++column)
            {
                const float u0 = static_cast<float>(column) / columns;
                const float u1 = static_cast<float>(column + 1) / columns;
                const float x0 = origin.x + size.x * u0;
                const float x1 = origin.x + size.x * u1;
                const ImVec2 corners[] = { {x0, y0}, {x1, y0}, {x1, y1}, {x0, y1} };
                int alpha[4];
                int combinedAlpha = 0;
                for (int corner = 0; corner < 4; ++corner)
                {
                    alpha[corner] = static_cast<int>(vignette.opacityAt(corners[corner]) * opacity * 255.0f);
                    combinedAlpha |= alpha[corner];
                }
                if (combinedAlpha == 0) continue;

                const int firstVertex = draw.VtxBuffer.Size;
                draw.AddImageQuad(art.id(), corners[0], corners[1], corners[2], corners[3],
                    {mirroredU(u0 - slide0), v0}, {mirroredU(u1 - slide0), v0},
                    {mirroredU(u1 - slide1), v1}, {mirroredU(u0 - slide1), v1});
                for (int corner = 0; corner < 4; ++corner)
                    draw.VtxBuffer[firstVertex + corner].col = IM_COL32(255, 255, 255, alpha[corner]);
            }
        }
        draw.PopTexture();
    }

    void drawIllustration(ImDrawList& draw, const ImVec2& screen, float scale,
        float travelSeconds, float arrivalSeconds, float opacity)
    {
        const float width = 460.0f * scale;
        const float height = width / landscape.aspect;
        const Vignette vignette{ {screen.x - width - 24.0f * scale, screen.y - height - 12.0f * scale},
            {width, height} };
        const bool arriving = arrivalSeconds >= 0.0f;
        const float progress = std::min(1.0f, std::max(0.0f, arrivalSeconds / approachSeconds));
        const float speed = 1.0f - progress;
        const float approach = 1.0f - speed * speed;
        const float distance = (travelSeconds * travelSpeed + approach * approachDistance) * scale;

        drawMaskedArtwork(draw, landscape, vignette, vignette.origin, vignette.size, opacity, distance);

        const float center = vignette.origin.x + width * 0.5f;
        const float rail = vignette.origin.y + height * 0.846f;
        if (arriving && station.texture)
        {
            const float stationWidth = 258.0f * scale;
            const float stationHeight = stationWidth / station.aspect;
            const float stationCenter = center - (1.0f - approach) * approachDistance * scale;
            const float stationBase = rail - 3.0f * scale;
            drawMaskedArtwork(draw, station, vignette,
                {stationCenter - stationWidth * 0.5f, stationBase - stationHeight * 0.905f},
                {stationWidth, stationHeight}, opacity * smoothstep(0.0f, 0.18f, arrivalSeconds));
        }

        const float trainWidth = 188.0f * scale;
        const float trainHeight = trainWidth / train.aspect;
        const float bob = std::sin(distance / scale * 0.04f) * scale * 0.65f * speed;
        const float left = center - trainWidth * 0.5f;
        const float top = rail - trainHeight * 0.930f + bob;
        const int alpha = static_cast<int>(255.0f * opacity);
        draw.AddEllipseFilled({center, rail + scale * 1.5f}, {trainWidth * 0.43f, scale * 2.8f},
            IM_COL32(65, 51, 36, static_cast<int>(68.0f * opacity)));
        draw.AddImage(train.id(), {left, top}, {left + trainWidth, top + trainHeight},
            {1, 0}, {0, 1}, IM_COL32(255, 255, 255, alpha));
    }

    void drawFallback(ImDrawList& draw, const ImVec2& screen, float scale, float seconds)
    {
        for (int i = 0; i < 3; ++i)
        {
            const int alpha = static_cast<int>(140.0f + std::sin(seconds * 5.0f - i * 0.8f) * 75.0f);
            draw.AddCircleFilled({ screen.x - (43.0f - i * 10.0f) * scale, screen.y - 25.0f * scale },
                2.0f * scale, IM_COL32(255, 236, 200, alpha));
        }
    }
}

void LoadingScreen::init()
{
    landscape = loadArtwork(L"asset/texture/loading/landscape.png", 1024);
    train = loadArtwork(L"asset/texture/loading/train.png", 768);
    station = loadArtwork(L"asset/texture/loading/station.png", 768);

    constexpr char fontPath[] = "asset/fonts/zen-maru-gothic/ZenMaruGothic-Bold.ttf";
    if (ImGui::GetCurrentContext() && GetFileAttributesA(fontPath) != INVALID_FILE_ATTRIBUTES)
        loadingFont = ImGui::GetIO().Fonts->AddFontFromFileTTF(fontPath, loadingFontSize);
}

void LoadingScreen::shutdown()
{
    loadingFont = nullptr;
    station.texture.Reset();
    train.texture.Reset();
    landscape.texture.Reset();
}

float LoadingScreen::arrivalDuration()
{
    return landscape.texture && train.texture && station.texture ? approachSeconds + fadeSeconds : 0.0f;
}

void LoadingScreen::draw(float travelSeconds, float arrivalSeconds)
{
    constexpr float black[] = { 0, 0, 0, 1 };
    auto* target = Renderer::backBuffer();
    Renderer::GetDeviceContext()->OMSetRenderTargets(1, &target, Renderer::depthTarget());
    Renderer::Begin(black);
    ToonPanel::beginImGuiFrame();

    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float scale = std::min(display.x / 1280.0f, display.y / 720.0f);
    if (scale > 0.0f)
    {
        auto& draw = *ImGui::GetForegroundDrawList();
        const float opacity = 1.0f - smoothstep(approachSeconds, approachSeconds + fadeSeconds, arrivalSeconds);
        if (landscape.texture && train.texture)
            drawIllustration(draw, display, scale, travelSeconds, arrivalSeconds, opacity);
        else
            drawFallback(draw, display, scale, travelSeconds);

        constexpr char label[] = u8"ロード中...";
        constexpr int dotCount = 3;
        constexpr float dotStepSeconds = 0.35f;
        const float elapsed = travelSeconds + std::max(0.0f, arrivalSeconds);
        const int visibleDots = static_cast<int>(std::fmod(elapsed / dotStepSeconds, dotCount + 1));
        const char* visibleEnd = label + sizeof(label) - 1 - dotCount + visibleDots;

        ImGui::PushFont(loadingFont, loadingFontSize * scale);
        const auto textSize = ImGui::CalcTextSize(label);
        draw.AddText({ (display.x - textSize.x) * 0.5f, (display.y - textSize.y) * 0.5f },
            IM_COL32(250, 239, 219, static_cast<int>(opacity * 255.0f)), label, visibleEnd);
        ImGui::PopFont();
    }

    ToonPanel::renderImGuiFrame();
    Renderer::End();
}
