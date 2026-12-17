// =========================================================
// ファイルの情報[MeshField.cpp]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "world/MeshField.h"
#include "editor/graphicsLab/LabSurfaceTexture.h"

#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>

// =========================================================
// 地形の格子と、描画・当たり判定で共有する高さ表
// =========================================================
namespace
{
constexpr int vertexCount = MeshField::GridSize;
constexpr int cellCount = vertexCount - 1;
constexpr float cellSize = 2.0f;
constexpr float gridCenter = cellCount * 0.5f;
constexpr int indexCount = vertexCount * 2 * cellCount + (cellCount - 1) * 2;
constexpr size_t paintTexels = MeshField::PaintSize * MeshField::PaintSize;
constexpr int rainCells = 80;
constexpr float rainRimRadius = 0.40f;
constexpr std::array<XMFLOAT2, 8> rainRimDirections{{
    {1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f},
    {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f}
}};

float rainSiteVariation(std::uint32_t seed)
{
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    seed ^= seed >> 15;
    seed *= 0x846ca68bu;
    seed ^= seed >> 16;
    return static_cast<float>(seed & 0x00ffffffu) / 16777216.0f;
}
static_assert(sizeof(MeshField::PaintWeights) == 2, "Paint weights must match DXGI_FORMAT_R8G8_UNORM");

Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> terrainTexture(const wchar_t* path)
{
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture;
    ScratchImage image, mipmaps;
    // The terrain writes color to an UNORM back buffer, so keep the source color encoding.
    if (FAILED(LoadFromWICFile(path, WIC_FLAGS_IGNORE_SRGB, nullptr, image)))
        return texture;
    const auto& data = SUCCEEDED(GenerateMipMaps(image.GetImages(), image.GetImageCount(),
        image.GetMetadata(), TEX_FILTER_SRGB, 0, mipmaps)) ? mipmaps : image;
    CreateShaderResourceView(Renderer::GetDevice(), data.GetImages(), data.GetImageCount(),
        data.GetMetadata(), texture.GetAddressOf());
    return texture;
}

constexpr float fieldHeight[21][21] =
{
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,1.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,5.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},
    {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f},

};
}

// =========================================================
// 描画と同じ三角形を使って地形の高さを補間
// =========================================================
XMFLOAT4 MeshField::worldGrid() const
{
    const float stepX = m_Scale.x * cellSize, stepZ = -m_Scale.z * cellSize;
    return { m_Position.x - gridCenter * stepX, m_Position.z - gridCenter * stepZ, stepX, stepZ };
}

bool MeshField::tryGetHeight(float worldX, float worldZ, float& height) const
{
    if (m_Scale.x == 0.0f || m_Scale.z == 0.0f)
        return false;

    const auto grid = worldGrid();
    const float gridX = (worldX - grid.x) / grid.z;
    const float gridZ = (worldZ - grid.y) / grid.w;
    if (!(gridX >= 0.0f && gridX <= cellCount && gridZ >= 0.0f && gridZ <= cellCount))
        return false;

    // 外周の頂点も最後のセルに含める。
    const int cellX = gridX < cellCount ? static_cast<int>(gridX) : cellCount - 1;
    const int cellZ = gridZ < cellCount ? static_cast<int>(gridZ) : cellCount - 1;
    const float offsetX = gridX - cellX;
    const float offsetZ = gridZ - cellZ;

    // ストリップの対角線は (1, 0) と (0, 1) を結ぶ。
    const float rightHeight = m_heights[(cellZ) * vertexCount + (cellX + 1)];
    const float bottomHeight = m_heights[(cellZ + 1) * vertexCount + (cellX)];
    float localHeight;
    if (offsetX + offsetZ <= 1.0f)
    {
        const float cornerHeight = m_heights[(cellZ) * vertexCount + (cellX)];
        localHeight = cornerHeight + offsetX * (rightHeight - cornerHeight)
            + offsetZ * (bottomHeight - cornerHeight);
    }
    else
    {
        const float cornerHeight = m_heights[(cellZ + 1) * vertexCount + (cellX + 1)];
        localHeight = cornerHeight + (1.0f - offsetX) * (bottomHeight - cornerHeight)
            + (1.0f - offsetZ) * (rightHeight - cornerHeight);
    }

    height = m_Position.y + localHeight * m_Scale.y;
    return true;
}

// =========================================================
// 地形メッシュの初期化
// =========================================================
void MeshField::Init()
{
    m_Layer = 1;
    // Resample the original 10-unit terrain without changing its triangle slopes.
    for (int z = 0; z < vertexCount; ++z)
    {
        for (int x = 0; x < vertexCount; ++x)
        {
            const int col = std::min(x / 5, 19);
            const int row = std::min(z / 5, 19);
            const float u = (x - col * 5) / 5.0f;
            const float v = (z - row * 5) / 5.0f;
            const float right = fieldHeight[row][col + 1];
            const float bottom = fieldHeight[row + 1][col];
            const float corner = u + v <= 1.0f ? fieldHeight[row][col] : fieldHeight[row + 1][col + 1];
            m_heights[z * vertexCount + x] = u + v <= 1.0f
                ? corner + u * (right - corner) + v * (bottom - corner)
                : corner + (1.0f - u) * (bottom - corner) + (1.0f - v) * (right - corner);
        }
    }
    m_baseHeights = m_heights;
    updateVertices();

    {
        unsigned int index[indexCount];

        int i = 0;
        for (int x = 0; x < cellCount; x++)
        {
            for (int z = 0; z < vertexCount; z++)
            {
                index[i] = x * vertexCount + z;
                i++;

                index[i] = (x + 1) * vertexCount + z;
                i++;
            }

            if (x == cellCount - 1)
                break;

            //縮退ポリゴン
            index[i] = (x + 1) * vertexCount + cellCount;
            i++;

            index[i] = (x + 1) * vertexCount;
            i++;
        }

        D3D11_BUFFER_DESC bd{};
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.ByteWidth = sizeof(unsigned int) * indexCount;
        bd.BindFlags = D3D11_BIND_INDEX_BUFFER;
        bd.CPUAccessFlags = 0;

        D3D11_SUBRESOURCE_DATA sd{};
        sd.pSysMem = index;
        Renderer::GetDevice()->CreateBuffer(&bd, &sd, &m_IndexBuffer);
    }

    
 
    // シェーダー読込
    Renderer::CreateVertexShader(&m_VertexShader, &m_VertexLayout,
        "shader\\FieldVS.cso");

    Renderer::CreatePixelShader(&m_PixelShader,
        "shader\\FieldPS.cso");
    Renderer::CreatePixelShader(m_groundWaterShader.GetAddressOf(), "shader\\GroundWaterPS.cso");

    TexMetadata metadata;
    ScratchImage image;
    LoadFromWICFile(L"asset\\texture\\Brick.jpg", WIC_FLAGS_NONE, &metadata, image);
    CreateShaderResourceView(Renderer::GetDevice(), image.GetImages(),
        image.GetImageCount(), metadata, &m_Texture);
    assert(m_Texture);

    m_soilTexture = terrainTexture(L"asset/texture/terrain/soil.jpg");
    m_grassTexture = terrainTexture(L"asset/texture/terrain/grass.jpg");
    auto* device = Renderer::GetDevice();
    D3D11_TEXTURE2D_DESC mask{};
    mask.Width = mask.Height = PaintSize;
    mask.MipLevels = mask.ArraySize = mask.SampleDesc.Count = 1;
    mask.Format = DXGI_FORMAT_R8G8_UNORM;
    mask.Usage = D3D11_USAGE_DEFAULT;
    mask.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (SUCCEEDED(device->CreateTexture2D(&mask, nullptr, m_paintTexture.GetAddressOf())))
        device->CreateShaderResourceView(m_paintTexture.Get(), nullptr, m_paintView.GetAddressOf());

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxAnisotropy = 1;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sampler, m_paintSampler.GetAddressOf());
    uploadMaterialPaint();


}
// 地形の上に同じ深度で舗装を描き、地形を削っても路面が浮いたりちらついたりしない。担当:ozawa souma        日付:2026/11/29
void MeshField::setStationRoad(const XMFLOAT4& route, float width, float railroadZ)
{
    if (width <= 0.0f)
    {
        m_roadMaterial = {};
        return;
    }
    if (!m_roadTexture) m_roadTexture = terrainTexture(L"asset/graphics-lab/gravel-diff.jpg");
    if (!m_roadRelief) LabSurfaceTexture::load(Renderer::GetDevice(), Renderer::GetDeviceContext(), L"asset/graphics-lab/concrete-nor_dx.jpg", false,
        m_roadRelief.ReleaseAndGetAddressOf());
    m_roadRoute = route;
    m_roadMaterial = {m_roadTexture ? width * 0.5f : 0.0f, railroadZ, m_roadRelief ? 1.0f : 0.0f, 0.0f};
}
void MeshField::updateVertices()
{
    ++m_revision;
    std::vector<VERTEX_3D> vertices(vertexCount * vertexCount);
    const auto sample = [&](int x, int z) { return m_heights[z * vertexCount + x]; };
    for (int x = 0; x < vertexCount; ++x)
    {
        for (int z = 0; z < vertexCount; ++z)
        {
            auto& vertex = vertices[x * vertexCount + z];
            vertex.Position = { (x - gridCenter) * cellSize, sample(x, z), (gridCenter - z) * cellSize };
            const int left = std::max(0, x - 1), right = std::min(cellCount, x + 1);
            const int top = std::max(0, z - 1), bottom = std::min(cellCount, z + 1);
            const float dx = (sample(right, z) - sample(left, z)) / ((right - left) * cellSize);
            const float dz = (sample(x, top) - sample(x, bottom)) / ((bottom - top) * cellSize);
            XMStoreFloat3(&vertex.Normal, XMVector3Normalize(XMVectorSet(-dx, 1.0f, -dz, 0.0f)));
            vertex.Diffuse = { 1.0f, 1.0f, 1.0f, 1.0f };
            vertex.TexCoord = { static_cast<float>(x) / cellCount, static_cast<float>(z) / cellCount };
        }
    }

    if (m_VertexBuffer)
    {
        Renderer::GetDeviceContext()->UpdateSubresource(m_VertexBuffer, 0, nullptr, vertices.data(), 0, 0);
        return;
    }
    D3D11_BUFFER_DESC description{};
    description.Usage = D3D11_USAGE_DEFAULT;
    description.ByteWidth = static_cast<UINT>(sizeof(VERTEX_3D) * vertices.size());
    description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = vertices.data();
    Renderer::GetDevice()->CreateBuffer(&description, &data, &m_VertexBuffer);
}

void MeshField::setHeights(const Heights& heights)
{
    m_baseHeights = heights;
    rebuildHeights();
}

void MeshField::sculpt(float x, float z, float radius, float amount, const float* targetHeight)
{
    bool changed = false;
    for (int row = 0; row < vertexCount; ++row)
    {
        for (int col = 0; col < vertexCount; ++col)
        {
            const float distance = hypotf((col - gridCenter) * cellSize - x, (gridCenter - row) * cellSize - z);
            if (distance >= radius) continue;
            const float t = 1.0f - distance / radius;
            const float weight = t * t * (3.0f - 2.0f * t);
            float& height = m_baseHeights[row * vertexCount + col];
            height += targetHeight ? (*targetHeight - height) * std::min(1.0f, amount * weight) : amount * weight;
            height = std::max(-30.0f, std::min(30.0f, height));
            changed = true;
        }
    }
    if (changed) rebuildHeights();
}

bool MeshField::Road::valid() const
{
    if (!(width >= 1.0f && width <= 20.0f && shoulder >= 0.0f && shoulder <= 12.0f)
        || points.size() < 2 || points.size() > MaxRoadPoints
        || surface < Surface::Dirt || surface > Surface::Asphalt) return false;
    for (size_t i = 0; i < points.size(); ++i)
    {
        const auto& p = points[i];
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)
            || std::abs(p.x) > 10000.0f || std::abs(p.z) > 10000.0f || std::abs(p.y) > 30.0f) return false;
        if (i > 0 && std::hypot(p.x - points[i - 1].x, p.z - points[i - 1].z) < 0.5f) return false;
    }
    return true;
}

void MeshField::rebuildHeights()
{
    auto next = m_baseHeights;
    for (size_t i = 0; i < m_roadHeights.size(); ++i)
        next[i] += (m_roadHeights[i].level - next[i]) * m_roadHeights[i].weight;
    if (next == m_heights) return;
    m_heights = next;
    updateVertices();
}

bool MeshField::smoothTerrain(float x, float z, float radius, float amount)
{
    const auto grid = worldGrid();
    auto next = m_baseHeights;
    for (int row = 0; row < vertexCount; ++row)
        for (int col = 0; col < vertexCount; ++col)
        {
            const float d = std::hypot(grid.x + col * grid.z - x, grid.y + row * grid.w - z);
            if (d >= radius) continue;
            const int index = row * vertexCount + col;
            float average = 0.0f;
            int samples = 0;
            for (int j = std::max(0, row - 1); j <= std::min(cellCount, row + 1); ++j)
                for (int i = std::max(0, col - 1); i <= std::min(cellCount, col + 1); ++i)
                {
                    average += m_baseHeights[j * vertexCount + i];
                    ++samples;
                }
            const float t = 1.0f - d / radius;
            next[index] += (average / samples - next[index]) * std::min(1.0f, amount * t * t * (3.0f - 2.0f * t));
        }
    if (next == m_baseHeights) return false;
    setHeights(next);
    return true;
}

bool MeshField::flattenArea(const XMFLOAT2& a, const XMFLOAT2& b, float level, float feather)
{
    if (m_Scale.y == 0.0f) return false;
    const auto grid = worldGrid();
    const float left = std::min(a.x, b.x), right = std::max(a.x, b.x);
    const float front = std::min(a.y, b.y), back = std::max(a.y, b.y);
    const float target = std::max(-30.0f, std::min(30.0f, (level - m_Position.y) / m_Scale.y));
    auto next = m_baseHeights;
    for (int row = 0; row < vertexCount; ++row)
        for (int col = 0; col < vertexCount; ++col)
        {
            const float x = grid.x + col * grid.z, z = grid.y + row * grid.w;
            const float dx = std::max({0.0f, left - x, x - right});
            const float dz = std::max({0.0f, front - z, z - back});
            const float distance = std::hypot(dx, dz);
            const float t = distance == 0.0f ? 1.0f : feather > 0.0f ? std::max(0.0f, 1.0f - distance / feather) : 0.0f;
            auto& height = next[row * vertexCount + col];
            height += (target - height) * t * t * (3.0f - 2.0f * t);
        }
    if (next == m_baseHeights) return false;
    setHeights(next);
    return true;
}

void MeshField::uploadRoadMask(const std::vector<RoadMaskPixel>& mask)
{
    m_authoredRoadActive = false;
    if (mask.empty() || !m_paintSampler) return;
    auto* device = Renderer::GetDevice();
    if (!m_authoredRoadView)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = ShoreSize;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, m_authoredRoadMask.ReleaseAndGetAddressOf()))
            || FAILED(device->CreateShaderResourceView(m_authoredRoadMask.Get(), nullptr, m_authoredRoadView.GetAddressOf())))
            return;
    }
    if (!m_shoreGravel) m_shoreGravel = terrainTexture(L"asset/graphics-lab/gravel-diff.jpg");
    Renderer::GetDeviceContext()->UpdateSubresource(m_authoredRoadMask.Get(), 0, nullptr,
        mask.data(), ShoreSize * sizeof(RoadMaskPixel), 0);
    m_authoredRoadActive = true;
}

void MeshField::setRoads(const std::vector<Road>& roads)
{
    const auto grid = worldGrid();
    m_roadHeights.clear();
    if (roads.empty() || grid.z == 0.0f || grid.w == 0.0f || m_Scale.y == 0.0f)
    {
        uploadRoadMask({});
        rebuildHeights();
        return;
    }

    m_roadHeights.resize(m_heights.size());
    std::vector<float> nearest(m_heights.size(), INFINITY);
    std::vector<RoadMaskPixel> mask(ShoreSize * ShoreSize);
    const auto visit = [&](const XMFLOAT3& a, const XMFLOAT3& b, float reach, int size,
        float stepX, float stepZ, float originX, float originZ, const auto& sample)
    {
        const auto index = [size](float p, float origin, float step) {
            return std::max(0, std::min(size - 1, static_cast<int>(std::floor((p - origin) / step))));
        };
        const int x0 = index(std::min(a.x, b.x) - reach, originX, stepX);
        const int x1 = index(std::max(a.x, b.x) + reach, originX, stepX);
        const int z0 = index(std::min(a.z, b.z) - reach, originZ, stepZ);
        const int z1 = index(std::max(a.z, b.z) + reach, originZ, stepZ);
        const float dx = b.x - a.x, dz = b.z - a.z, lengthSquared = dx * dx + dz * dz;
        for (int z = std::min(z0, z1); z <= std::max(z0, z1); ++z)
            for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x)
            {
                const float px = originX + x * stepX - a.x, pz = originZ + z * stepZ - a.z;
                const float t = std::max(0.0f, std::min(1.0f, (px * dx + pz * dz) / lengthSquared));
                const float distance = std::hypot(px - dx * t, pz - dz * t);
                if (distance < reach) sample(z * size + x, distance, t);
            }
    };

    for (const auto& road : roads)
    {
        if (!road.valid()) continue;
        const float half = road.width * 0.5f;
        // Grade the vertices immediately outside the visible material so narrow paths remain level.
        const float grade = half + std::max(std::abs(grid.z), std::abs(grid.w)) * 0.5f;
        for (size_t i = 1; i < road.points.size(); ++i)
        {
            const auto& a = road.points[i - 1];
            const auto& b = road.points[i];
            visit(a, b, grade + road.shoulder, vertexCount, grid.z, grid.w, grid.x, grid.y,
                [&](int index, float distance, float along)
                {
                    const float t = distance <= grade ? 1.0f : 1.0f - (distance - grade) / road.shoulder;
                    const float weight = t * t * (3.0f - 2.0f * t);
                    auto& value = m_roadHeights[index];
                    if (weight < value.weight || (weight == value.weight && distance >= nearest[index])) return;
                    nearest[index] = distance;
                    const float level = (a.y + (b.y - a.y) * along - m_Position.y) / m_Scale.y;
                    value = {std::max(-30.0f, std::min(30.0f, level)), weight};
                });
            const float sx = grid.z * cellCount / ShoreSize, sz = grid.w * cellCount / ShoreSize;
            visit(a, b, half + 0.65f, ShoreSize, sx, sz, grid.x + sx * 0.5f, grid.y + sz * 0.5f,
                [&](int index, float distance, float)
                {
                    const float t = std::max(0.0f, std::min(1.0f, (half + 0.65f - distance) / 1.15f));
                    const auto weight = static_cast<std::uint8_t>(t * t * (3.0f - 2.0f * t) * 255.0f + 0.5f);
                    auto& channel = mask[index][static_cast<size_t>(road.surface)];
                    channel = std::max(channel, weight);
                });
        }
    }
    uploadRoadMask(mask);
    rebuildHeights();
}

bool MeshField::sculptCoast(float x, float z, float radius, float amount, const XMFLOAT2& inland,
    float waterLevel, float slope)
{
    if (m_Scale.y == 0.0f) return false;
    const auto grid = worldGrid();
    bool changed = false;
    for (int row = 0; row < vertexCount; ++row)
        for (int col = 0; col < vertexCount; ++col)
        {
            const float dx = grid.x + col * grid.z - x, dz = grid.y + row * grid.w - z;
            const float distance = std::hypot(dx, dz);
            if (distance >= radius) continue;
            const float t = std::min((1.0f - distance / radius) * 2.0f, 1.0f);
            const float weight = t * t * (3.0f - 2.0f * t);
            const float worldTarget = waterLevel + slope * (dx * inland.x + dz * inland.y);
            const float target = std::max(-30.0f, std::min(30.0f, (worldTarget - m_Position.y) / m_Scale.y));
            auto& height = m_baseHeights[row * vertexCount + col];
            const float next = height + (target - height) * std::min(amount * weight, 1.0f);
            if (std::abs(next - height) < 0.00001f) continue;
            height = next;
            changed = true;
        }
    if (changed) rebuildHeights();
    return changed;
}

void MeshField::uploadMaterialPaint()
{
    if (m_paintTexture)
        Renderer::GetDeviceContext()->UpdateSubresource(m_paintTexture.Get(), 0, nullptr,
            m_materialPaint.data(), PaintSize * sizeof(PaintWeights), 0);
}

void MeshField::setMaterialPaint(MaterialPaint paint)
{
    if (paint.empty()) paint.resize(paintTexels);
    if (paint.size() != paintTexels) return;
    m_materialPaint = std::move(paint);
    uploadMaterialPaint();
}

bool MeshField::paintMaterial(const Vector3& from, const Vector3& to, float radius, float opacity, bool grass)
{
    const auto grid = worldGrid();
    if (!(radius > 0.0f && opacity > 0.0f && opacity <= 1.0f) || grid.z == 0.0f || grid.w == 0.0f)
        return false;
    const float stepX = grid.z * cellCount / PaintSize;
    const float stepZ = grid.w * cellCount / PaintSize;
    const float u0 = (from.x - grid.x) / stepX, u1 = (to.x - grid.x) / stepX;
    const float v0 = (from.z - grid.y) / stepZ, v1 = (to.z - grid.y) / stepZ;
    const float extentX = radius / std::abs(stepX), extentZ = radius / std::abs(stepZ);
    const int left = std::max(0, static_cast<int>(std::floor(std::min(u0, u1) - extentX)));
    const int right = std::min(PaintSize - 1, static_cast<int>(std::floor(std::max(u0, u1) + extentX)));
    const int front = std::max(0, static_cast<int>(std::floor(std::min(v0, v1) - extentZ)));
    const int back = std::min(PaintSize - 1, static_cast<int>(std::floor(std::max(v0, v1) + extentZ)));
    const float dx = to.x - from.x, dz = to.z - from.z;
    const float lengthSquared = dx * dx + dz * dz;
    bool changed = false;
    for (int row = front; row <= back; ++row)
        for (int col = left; col <= right; ++col)
        {
            const float x = grid.x + (col + 0.5f) * stepX - from.x;
            const float z = grid.y + (row + 0.5f) * stepZ - from.z;
            const float t = lengthSquared > 0.00001f
                ? std::max(0.0f, std::min(1.0f, (x * dx + z * dz) / lengthSquared)) : 0.0f;
            const float distance = std::hypot(x - dx * t, z - dz * t);
            if (distance >= radius) continue;
            const float falloff = 1.0f - distance / radius;
            const float blend = opacity * falloff * falloff * (3.0f - 2.0f * falloff);
            auto& pixel = m_materialPaint[row * PaintSize + col];
            auto& target = grass ? pixel.grass : pixel.soil;
            auto& other = grass ? pixel.soil : pixel.grass;
            const int next = std::lround(target + (255 - target) * blend);
            const int reduced = std::min(255 - next, static_cast<int>(std::lround(other * (1.0f - blend))));
            if (next == target && reduced == other) continue;
            target = static_cast<std::uint8_t>(next);
            other = static_cast<std::uint8_t>(reduced);
            changed = true;
        }
    if (changed) uploadMaterialPaint();
    return changed;
}

bool MeshField::hasMaterialPaint() const
{
    return std::any_of(m_materialPaint.begin(), m_materialPaint.end(),
        [](const PaintWeights& pixel) { return pixel.soil != 0 || pixel.grass != 0; });
}

bool MeshField::readMaterialPaint(std::istream& input, MaterialPaint& paint)
{
    std::string signature;
    int size = 0;
    if (!(input >> signature >> size) || signature != "TerrainPaint" || size != PaintSize) return false;
    MaterialPaint weights;
    weights.reserve(paintTexels);
    while (weights.size() < paintTexels)
    {
        size_t count = 0;
        int soil = 0, grass = 0;
        if (!(input >> count >> soil >> grass) || count == 0 || count > paintTexels - weights.size()
            || soil < 0 || soil > 255 || grass < 0 || grass > 255 - soil)
            return false;
        weights.insert(weights.end(), count, { static_cast<std::uint8_t>(soil), static_cast<std::uint8_t>(grass) });
    }
    paint = std::move(weights);
    return true;
}

void MeshField::writeMaterialPaint(std::ostream& output) const
{
    output << "TerrainPaint " << PaintSize << '\n';
    for (size_t start = 0; start < m_materialPaint.size(); )
    {
        const auto& pixel = m_materialPaint[start];
        size_t end = start + 1;
        while (end < m_materialPaint.size() && m_materialPaint[end] == pixel) ++end;
        output << end - start << ' ' << static_cast<int>(pixel.soil) << ' ' << static_cast<int>(pixel.grass) << '\n';
        start = end;
    }
}

void MeshField::setShorePaint(const std::vector<std::uint8_t>& paint)
{
    m_shoreActive = false;
    if (paint.size() != ShoreSize * ShoreSize * 2 || !m_paintSampler) return;
    auto* device = Renderer::GetDevice();
    if (!m_shoreView)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = ShoreSize;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8_UNORM;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, m_shoreTexture.ReleaseAndGetAddressOf()))
            || FAILED(device->CreateShaderResourceView(m_shoreTexture.Get(), nullptr, m_shoreView.GetAddressOf())))
            return;
        m_shoreGravel = terrainTexture(L"asset/graphics-lab/gravel-diff.jpg");
    }
    Renderer::GetDeviceContext()->UpdateSubresource(m_shoreTexture.Get(), 0, nullptr, paint.data(), ShoreSize * 2, 0);
    m_shoreActive = true;
}

void MeshField::updateRainPuddles()
{
    if (m_rainPuddleRevision == m_revision) return;
    const auto grid = worldGrid();
    const float stepX = grid.z * cellCount / rainCells;
    const float stepZ = grid.w * cellCount / rainCells;
    if (stepX == 0.0f || stepZ == 0.0f)
    {
        m_rainPuddleTexture.Reset();
        m_rainPuddleView.Reset();
        m_rainPuddleRevision = m_revision;
        return;
    }

    // Each cell holds a candidate centre, its bed elevation and a horizontal
    // spill level. An open downhill route lowers the rim and prevents pooling.
    std::vector<XMFLOAT4> sites(rainCells * rainCells);
    for (int z = 0; z < rainCells; ++z)
    {
        for (int x = 0; x < rainCells; ++x)
        {
            const unsigned int index = z * rainCells + x;
            const float offsetX = 0.42f + 0.16f * rainSiteVariation(index * 3 + 1);
            const float offsetZ = 0.42f + 0.16f * rainSiteVariation(index * 3 + 2);
            const float worldX = grid.x + (x + offsetX) * stepX;
            const float worldZ = grid.y + (z + offsetZ) * stepZ;
            float bed = 0.0f;
            if (!tryGetHeight(worldX, worldZ, bed)) continue;
            float rim = bed + 1.0f;
            float lowest = bed;
            float highest = bed;
            for (const auto& direction : rainRimDirections)
            {
                float height = bed;
                const float dx = direction.x * stepX * rainRimRadius;
                const float dz = direction.y * stepZ * rainRimRadius;
                tryGetHeight(worldX + dx, worldZ + dz, height);
                rim = std::min(rim, height);
                lowest = std::min(lowest, height);
                highest = std::max(highest, height);
                tryGetHeight(worldX + dx * 0.5f, worldZ + dz * 0.5f, height);
                lowest = std::min(lowest, height);
                highest = std::max(highest, height);
            }

            // Asphalt and compacted soil have small undulations below terrain
            // resolution. Only model those on genuinely level patches.
            const bool levelPatch = highest - lowest <= 0.020f;
            float depth = std::min(0.050f, rim - bed - 0.003f);
            if (levelPatch && rainSiteVariation(index * 3 + 3) > 0.39f)
                depth = std::max(depth, 0.016f);
            if (depth >= 0.003f)
                sites[index] = { offsetX, offsetZ, bed, depth };
        }
    }

    auto* device = Renderer::GetDevice();
    if (!m_rainPuddleView)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = rainCells;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, m_rainPuddleTexture.ReleaseAndGetAddressOf()))
            || FAILED(device->CreateShaderResourceView(m_rainPuddleTexture.Get(), nullptr, m_rainPuddleView.GetAddressOf())))
            return;
    }
    Renderer::GetDeviceContext()->UpdateSubresource(m_rainPuddleTexture.Get(), 0, nullptr,
        sites.data(), rainCells * sizeof(XMFLOAT4), 0);
    m_rainPuddleRevision = m_revision;
}

void MeshField::Uninit()
{
    if (m_VertexBuffer) m_VertexBuffer->Release();
    m_IndexBuffer->Release();
    if (m_Texture) m_Texture->Release();


    m_VertexLayout->Release();
    m_VertexShader->Release();
    m_PixelShader->Release();

    GameObject::Uninit();
}
void  MeshField::Update()
{
    GameObject::Update();

}
void MeshField::Draw()
{
    if (!m_VertexBuffer) return;
    updateRainPuddles();
    drawSurface(m_PixelShader);
}

void MeshField::drawGroundWater(ID3D11ShaderResourceView* opaqueColor, ID3D11ShaderResourceView* opaqueDepth)
{
    if (!m_VertexBuffer || !m_groundWaterShader || !opaqueColor || !opaqueDepth) return;
    auto* context = Renderer::GetDeviceContext();
    ID3D11ShaderResourceView* previous[2]{};
    context->PSGetShaderResources(11, _countof(previous), previous);
    ID3D11ShaderResourceView* images[]{opaqueColor, opaqueDepth};
    context->PSSetShaderResources(11, _countof(images), images);
    drawSurface(m_groundWaterShader.Get());
    context->PSSetShaderResources(11, _countof(previous), previous);
    for (auto* view : previous)
        if (view) view->Release();
}

void MeshField::drawSurface(ID3D11PixelShader* shader)
{
    Renderer::GetDeviceContext()->IASetInputLayout(m_VertexLayout);

    Renderer::GetDeviceContext()->VSSetShader(m_VertexShader, NULL, 0);
    Renderer::GetDeviceContext()->PSSetShader(shader, nullptr, 0);

    MATERIAL material{};
    material.Diffuse = { 1.0f, 1.0f, 1.0f, 1.0f };
    material.Ambient = { 1.0f, 1.0f, 1.0f, 1.0f };
    material.TextureEnable = true;
    material.Specular = m_roadRoute;
    material.Emission = m_roadMaterial;
    material.Emission.w = (m_shoreActive ? 1.0f : 0.0f) + (m_authoredRoadActive ? 2.0f : 0.0f);
    Renderer::SetMaterial(material);

    auto* context = Renderer::GetDeviceContext();
    ID3D11ShaderResourceView* layers[]{ m_Texture, m_soilTexture ? m_soilTexture.Get() : m_Texture,
        m_grassTexture ? m_grassTexture.Get() : m_Texture, m_paintSampler ? m_paintView.Get() : nullptr,
        m_roadTexture.Get(), m_roadRelief.Get(), m_shoreActive ? m_shoreView.Get() : nullptr,
        m_shoreGravel ? m_shoreGravel.Get() : (m_soilTexture ? m_soilTexture.Get() : m_Texture),
        m_authoredRoadActive ? m_authoredRoadView.Get() : nullptr, m_rainPuddleView.Get() };
    ID3D11ShaderResourceView* previousLayers[9]{};
    context->PSGetShaderResources(1, _countof(previousLayers), previousLayers);
    Microsoft::WRL::ComPtr<ID3D11SamplerState> previousPaintSampler;
    context->PSGetSamplers(1, 1, previousPaintSampler.GetAddressOf());
    context->PSSetShaderResources(0, _countof(layers), layers);
    context->PSSetSamplers(1, 1, m_paintSampler.GetAddressOf());
    drawGeometry();
    context->PSSetShaderResources(1, _countof(previousLayers), previousLayers);
    for (auto* previous : previousLayers)
        if (previous) previous->Release();
    context->PSSetSamplers(1, 1, previousPaintSampler.GetAddressOf());
}

// 独自シェーダーを使用する地形描画入口 担当:ozawa souma        日付:2026/11/28
void MeshField::drawGeometry()
{
    if (!m_VertexBuffer) return;
    UINT stride = sizeof(VERTEX_3D);
    UINT offset = 0;
    Renderer::GetDeviceContext()->IASetVertexBuffers(0, 1, &m_VertexBuffer, &stride, &offset);
    Renderer::GetDeviceContext()->IASetIndexBuffer(m_IndexBuffer, DXGI_FORMAT_R32_UINT, 0);


    Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

    GameObject::Draw();

    Renderer::GetDeviceContext()->DrawIndexed(indexCount, 0, 0);
}
