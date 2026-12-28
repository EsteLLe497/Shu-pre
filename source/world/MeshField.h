// =========================================================
// ファイルの情報[MeshField.h]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#pragma once

#include "framework/GameObject.h"
#include <array>
#include <cstdint>
#include <iosfwd>
#include <vector>
#include <wrl/client.h>
class MeshField :public GameObject
{
public:
    static constexpr int GridSize = 101;
    using Heights = std::array<float, GridSize * GridSize>;
    static constexpr int PaintSize = 512;
    static constexpr int ShoreSize = 256;
    static constexpr size_t MaxRoads = 24;
    static constexpr size_t MaxRoadPoints = 32;
    struct Road
    {
        enum class Surface { Dirt = 0, Gravel = 1, Asphalt = 2 };
        std::vector<XMFLOAT3> points;
        float width = 4.0f;
        float shoulder = 3.0f;
        Surface surface = Surface::Dirt;
        bool valid() const;
    };
    struct PaintWeights
    {
        std::uint8_t soil = 0;
        std::uint8_t grass = 0;
        bool operator==(const PaintWeights& rhs) const { return soil == rhs.soil && grass == rhs.grass; }
    };
    using MaterialPaint = std::vector<PaintWeights>;
    const Heights& heights() const { return m_heights; }
    const Heights& baseHeights() const { return m_baseHeights; }
    XMFLOAT4 worldGrid() const;
    unsigned int revision() const { return m_revision; }
    void setHeights(const Heights& heights);
    void sculpt(float x, float z, float radius, float amount, const float* targetHeight);
    bool smoothTerrain(float x, float z, float radius, float amount);
    bool flattenArea(const XMFLOAT2& a, const XMFLOAT2& b, float level, float feather);
    void setRoads(const std::vector<Road>& roads);
    bool sculptCoast(float x, float z, float radius, float amount, const XMFLOAT2& inland,
        float waterLevel, float slope);
    const MaterialPaint& materialPaint() const { return m_materialPaint; }
    void setMaterialPaint(MaterialPaint paint);
    bool paintMaterial(const Vector3& from, const Vector3& to, float radius, float opacity, bool grass);
    bool hasMaterialPaint() const;
    void setShorePaint(const std::vector<std::uint8_t>& paint);
    void setStationRoad(const XMFLOAT4& route, float width, float railroadZ);
    bool hasStationRoad() const { return m_roadMaterial.x > 0.0f; }
    static bool readMaterialPaint(std::istream& input, MaterialPaint& paint);
    void writeMaterialPaint(std::ostream& output) const;

private:
    Heights m_heights{}, m_baseHeights{};
    struct RoadHeight { float level = 0.0f, weight = 0.0f; };
    std::vector<RoadHeight> m_roadHeights;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_authoredRoadMask;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_authoredRoadView;
    bool m_authoredRoadActive = false;
    using RoadMaskPixel = std::array<std::uint8_t, 4>;
    void uploadRoadMask(const std::vector<RoadMaskPixel>& mask);
    void rebuildHeights();
    MaterialPaint m_materialPaint = MaterialPaint(PaintSize * PaintSize);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_paintTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_paintView;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_soilTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_grassTexture;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_paintSampler;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_shoreTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_shoreView, m_shoreGravel;
    bool m_shoreActive = false;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_roadTexture, m_roadRelief;
    XMFLOAT4 m_roadRoute{};
    XMFLOAT4 m_roadMaterial{};
    void uploadMaterialPaint();
    void updateRainPuddles();
    void drawSurface(ID3D11PixelShader* shader);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_rainPuddleTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_rainPuddleView;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_groundWaterShader;
    unsigned int m_rainPuddleRevision = 0;
    unsigned int m_revision = 0;
    void updateVertices();
	ID3D11Buffer* m_VertexBuffer = nullptr;
	ID3D11Buffer* m_IndexBuffer;

	ID3D11InputLayout* m_VertexLayout;
	ID3D11VertexShader* m_VertexShader;
	ID3D11PixelShader* m_PixelShader;

	ID3D11ShaderResourceView* m_Texture;

public:
	void Init();
	void Uninit();
	void Update();
	void Draw();
    // 独自シェーダーを使用する地形描画入口 担当:ozawa souma        日付:2026/11/28
    void drawGeometry();
    void drawGroundWater(ID3D11ShaderResourceView* opaqueColor, ID3D11ShaderResourceView* opaqueDepth);

	// 回転のない地形のワールド座標 XZ から、表面の高さを取得する。
	// 範囲外では false を返す。
	bool tryGetHeight(float worldX, float worldZ, float& height) const;
};