#pragma once

#include <array>
#include <bitset>
#include <climits>
#include <iosfwd>
#include <vector>
#include <wrl/client.h>

class MeshField;

class Wave
{
public:
    static constexpr int PondSize = 200;
    static constexpr float PondOrigin = -100.0f;
    static constexpr size_t MaxRivers = 64;
    static constexpr size_t MaxBasins = 64;
    static constexpr size_t MaxRiverPoints = 32;

    struct Appearance
    {
        float waves = 1.0f;
        bool caustics = true;
    };

    struct Basin
    {
        XMFLOAT2 seed;
        Appearance appearance{0.12f, false};
    };

    struct River
    {
        struct Section
        {
            XMFLOAT2 center;
            XMFLOAT2 tangent;
            float distance;
            XMFLOAT2 across(float offset) const;
        };

        std::vector<XMFLOAT2> points;
        float width = 5.0f;
        float height = 0.25f;
        float speed = 1.5f;
        Appearance appearance;
        float bankBlendWidth = 3.0f;

        bool valid() const;
        std::vector<Section> sections() const;
    };

    enum class OceanEdge { None, North, East, South, West };

    struct Ocean
    {
        OceanEdge edge = OceanEdge::None;
        float height = 0.0f;
        float beachWidth = 5.0f;
        Appearance appearance{0.85f, true};
    };

    struct BasinPreview
    {
        enum class State { Dry, Enclosed, Open };
        State state = State::Dry;
        struct Polygon
        {
            std::array<XMFLOAT2, 4> points{};
            size_t count = 0;
        };
        std::vector<Polygon> footprint;
        std::vector<XMFLOAT2> escapePath;
        size_t spillPoint = 0;
    };

    struct Layout
    {
        std::bitset<PondSize * PondSize> pond;
        std::vector<Basin> basins;
        std::vector<River> rivers;
        Ocean ocean;
        Appearance pondAppearance{0.12f, false};
        float pondHeight = 0.25f;
        float opacity = 0.65f;
        float reflection = 0.85f;
        bool alphaBlend = true;

        bool edited() const;
        bool paintPond(float x, float z, float radius, bool paint);
        bool editBasin(const MeshField& terrain, float x, float z, bool fill);
        BasinPreview previewBasin(const MeshField& terrain, float x, float z, float radius) const;
        int basinAt(const MeshField& terrain, float x, float z) const;
        bool read(std::istream& input);
        void write(std::ostream& output) const;
    };

    void invalidate() { m_dirty = true; }
    bool prepare(const Layout& settings, MeshField& terrain);
    bool surfaceHeightAt(const Layout& settings, const MeshField& terrain, const Vector3& ground, float& height) const;
    // éBâeópÇÃê[ìxÉoÉbÉtÉ@ÇéÛÇØéÊÇÈêÖñ ï`âÊ íSìñ:ozawa souma        ì˙ït:2026/11/28
    void draw(const Layout& settings, MeshField& terrain, const Vector3& eye, FXMMATRIX viewProjection, float dt,
        ID3D11DepthStencilView* readOnlyDepth = nullptr, ID3D11ShaderResourceView* depthImage = nullptr,
        bool wetGround = false);
    void reset();

private:
    struct Surface
    {
        XMFLOAT3 center;
        float speed;
        float width;
        float length;
        UINT firstIndex;
        UINT indexCount;
        bool pond;
        std::vector<River::Section> sections;
        XMFLOAT4 bounds{};
        size_t riverIndex = 0;
        bool ocean = false;
    };

    bool initialize();
    bool rebuild(const Layout& settings, MeshField& terrain);
    const Surface* waterAtEye(const Layout& settings, const MeshField& terrain, const Vector3& eye) const;
    bool captureSceneColor(ID3D11RenderTargetView& target);
    void updateRiverMask(const Surface& surface);

    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertices;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_indices;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_mask;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_maskView;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_terrainHeight;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_terrainHeightView;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_basinMask;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_basinMaskView;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_riverMask;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_riverMaskView;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_detailView;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_sceneColor;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_sceneColorView;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_readableDepthView;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_frameBuffer;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depthReadOnly;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rasterizer;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_sampler;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_detailSampler;
    std::vector<Surface> m_surfaces;
    std::vector<unsigned char> m_basinTriangles;
    std::vector<unsigned char> m_oceanTriangles;
    const MeshField* m_terrain = nullptr;
    unsigned int m_terrainRevision = 0;
    UINT m_maskedRiver = UINT_MAX;
    float m_time = 0.0f;
    bool m_dirty = true;
};
