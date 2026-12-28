// =========================================================
// ファイルの情報[animationModel.cpp]
// 制作者:Masatora Tanaka    日付：2026/11/01
// =========================================================
	#include "framework/main.h"
	#include "graphics/renderer.h"
	#include "graphics/animation/animationModel.h"
	#include "framework/GameObject.h"
#include <wrl/client.h>
#include "graphics/animation/ActionSequence.h"
#include "animation/SkirtCloth.h"
#include "assimp/config.h"
#include "assimp/BaseImporter.h"
#include "assimp/Importer.hpp"
#include "assimp/IOStream.hpp"
#include "assimp/IOSystem.hpp"
#include "assimp/importerdesc.h"
#include "assimp/GltfMaterial.h"
#include "graphics/animation/BonePoseRotation.h"
#include "graphics/animation/MorphOverlay.h"
#include "graphics/animation/PoseMetrics.h"
#include "graphics/animation/UpperBodyBlend.h"
#include "graphics/animation/JointPose.h"
#include <chrono>

#include "framework/Collision.h"
#include "graphics/TextureMipmaps.h"
#include <memory>
#include <cstring>
#include <istream>
#include <string>

namespace
{
    // One timestamp per stage, never per vertex.
    class PoseTimer
    {
        using Clock = std::chrono::steady_clock;
        PoseMetrics* metrics;
        Clock::time_point start;

    public:
        explicit PoseTimer(PoseMetrics* target) : metrics(target)
        {
            if (metrics) start = Clock::now();
        }

        void finish(float PoseMetrics::*stage)
        {
            if (!metrics) return;
            const auto now = Clock::now();
            metrics->*stage += std::chrono::duration<float, std::milli>(now - start).count();
            start = now;
        }
    };
}

// =========================================================
// キー時刻の前後を二分探索し、途中の姿勢を補間
// =========================================================
namespace
{
    constexpr unsigned int importFlags = aiProcessPreset_TargetRealtime_MaxQuality | aiProcess_ConvertToLeftHanded;

    bool isBinaryGltf2(Assimp::Importer& importer, const char* file)
    {
        const char* extension = std::strrchr(file, '.');
        if (!extension || _stricmp(extension, ".glb") != 0) return false;
        auto* io = importer.GetIOHandler();
        auto* stream = io->Open(file, "rb");
        if (!stream) return false;
        const unsigned char gltf2[] = { 'g', 'l', 'T', 'F', 2, 0, 0, 0 };
        unsigned char header[sizeof(gltf2)]{};
        const bool matches = stream->Read(header, sizeof(header), 1) == 1
            && std::memcmp(header, gltf2, sizeof(header)) == 0;
        io->Close(stream);
        return matches;
    }

    const aiScene* importStaticScene(const char* file)
    {
        Assimp::Importer importer;
        if (isBinaryGltf2(importer, file))
        {
            // The legacy importer throws while probing a valid glTF 2.0 header.
            const auto index = importer.GetImporterIndex("glb");
            const auto* info = importer.GetImporterInfo(index);
            if (info && std::strcmp(info->mName, "glTF Importer") == 0)
            {
                auto* legacy = importer.GetImporter(index);
                if (legacy && importer.UnregisterLoader(legacy) == AI_SUCCESS)
                    delete legacy;
            }
        }
        // Match the render import, including node transforms and triangle-only geometry.
        importer.SetPropertyInteger(AI_CONFIG_PP_FD_REMOVE, 1);
        importer.SetPropertyInteger(AI_CONFIG_PP_SBP_REMOVE, aiPrimitiveType_POINT | aiPrimitiveType_LINE);
        if (!importer.ReadFile(file, importFlags | aiProcess_PreTransformVertices)) return nullptr;
        return importer.GetOrphanedScene();
    }

    bool staticMeshFrame(const aiScene& scene, aiVector3D& center, aiVector3D& size, float& unit)
    {
        aiVector3D low(FLT_MAX), high(-FLT_MAX);
        for (unsigned int m = 0; m < scene.mNumMeshes; ++m)
        {
            const auto& mesh = *scene.mMeshes[m];
            for (unsigned int v = 0; v < mesh.mNumVertices; ++v)
            {
                const auto& p = mesh.mVertices[v];
                low = { std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z) };
                high = { std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z) };
            }
        }
        size = high - low;
        unit = std::max({ size.x, size.y, size.z });
        center = (low + high) * 0.5f;
        return std::isfinite(unit) && unit > 0.0f;
    }

    XMFLOAT4 foliageWind(const std::string& file, const std::string& material, float halfHeight)
    {
        // Bend and flutter amplitudes are fractions of the model height.
        if (halfHeight <= 0.0f) return {};
        const float height = 2.0f * halfHeight;
        if (material == "RuralCanopy") return { .018f, .010f, .24f, height };
        if (material.compare(0, 10, "bambooLeaf") == 0) return { .024f, .013f, .14f, height };
        // Negative height marks a bendable structural part, retaining its collider and opaque lighting.
        if (file == "valley-bamboo-a.obj" || file == "valley-bamboo-b.obj")
            if (material.compare(0, 6, "bamboo") == 0) return { .024f, 0.0f, .14f, -height };
        if (material == "RuralGrass") return { .15f, .021f, .02f, height };
        if ((file == "oak.glb" || file == "beech.glb" || file == "shrine-grove-oak.glb"
            || file == "shrine-grove-beech.glb"))
        {
            if (material == "Oak_Leaves" || material == "Beech_Leaves")
                return { .018f, .011f, .18f, height };
            if (material == "Oak_Bark" || material == "Beech_Bark")
                return { .018f, 0.0f, .18f, -height };
        }
        if (file == "riverbank-reeds.obj" && material.substr(0, 4) == "reed")
            return { .19f, .035f, .02f, height };
        if (file == "roadside-grasses.obj" || file == "young-rice-rows.obj")
            return { .16f, .034f, .02f, height };
        if (file == "shrine-ferns.obj" || file == "summer-wildflowers.obj")
            return { .10f, .024f, .02f, height };
        if (file == "shrine-forest-understory.obj")
            return { .070f, .020f, .10f, height };
        return {};
    }

    template<class Key>
    unsigned int findKeyBefore(const Key* keys, unsigned int count, double time)
    {
        unsigned int first = 0;
        unsigned int last = count - 1;
        while (last - first > 1)
        {
            const unsigned int middle = first + (last - first) / 2;
            if (keys[middle].mTime <= time) first = middle;
            else last = middle;
        }
        return first;
    }

    aiVector3D sampleVector(const aiVectorKey* keys, unsigned int count, double time)
    {
        if (count == 1 || time <= keys[0].mTime) return keys[0].mValue;
        if (time >= keys[count - 1].mTime) return keys[count - 1].mValue;

        const unsigned int first = findKeyBefore(keys, count, time);
        const double span = keys[first + 1].mTime - keys[first].mTime;
        const float blend = span > 0.0 ? static_cast<float>((time - keys[first].mTime) / span) : 0.0f;
        return keys[first].mValue * (1.0f - blend) + keys[first + 1].mValue * blend;
    }

    aiQuaternion sampleRotation(const aiQuatKey* keys, unsigned int count, double time)
    {
        if (count == 1 || time <= keys[0].mTime) return keys[0].mValue;
        if (time >= keys[count - 1].mTime) return keys[count - 1].mValue;

        const unsigned int first = findKeyBefore(keys, count, time);
        const double span = keys[first + 1].mTime - keys[first].mTime;
        const float blend = span > 0.0 ? static_cast<float>((time - keys[first].mTime) / span) : 0.0f;
        aiQuaternion rotation;
        aiQuaternion::Interpolate(rotation, keys[first].mValue, keys[first + 1].mValue, blend);
        return rotation.Normalize();
    }

    // 1周分の水平移動を均等に引き、歩幅の中の揺れや上下動は残す。
    aiVector3D removeHorizontalCycleTravel(const aiNodeAnim& channel, double tick, double duration)
    {
        const auto* keys = channel.mPositionKeys;
        const auto count = channel.mNumPositionKeys;
        auto position = sampleVector(keys, count, tick);
        const auto travel = sampleVector(keys, count, duration) - sampleVector(keys, count, 0.0);
        const float phase = static_cast<float>(tick / duration);
        position.x -= travel.x * phase;
        position.z -= travel.z * phase;
        return position;
    }

    double wrapAnimationTime(double time, const aiAnimation* animation)
    {
        if (animation->mDuration <= 0.0) return 0.0;
        const double wrapped = fmod(time, animation->mDuration);
        return wrapped < 0.0 ? wrapped + animation->mDuration : wrapped;
    }
}
// =========================================================
// 肌・白目などを先に描き、透過パーツを深度書き込みなしで重ねる
// =========================================================
void AnimationModel::Draw()
{
    drawAt(XMMatrixRotationY(m_modelYawOffset) * m_GameObject->GetMatrx());
}

// Compare one mesh without changing the animation pose or its normal draw buffer.
void AnimationModel::drawWithVertexBuffer(unsigned meshIndex, ID3D11Buffer* replacement)
{
    if (!replacement || meshIndex >= m_AiScene->mNumMeshes) return;
    auto* original = m_VertexBuffer[meshIndex];
    m_VertexBuffer[meshIndex] = replacement;
    Draw();
    m_VertexBuffer[meshIndex] = original;
}

void AnimationModel::drawAt(FXMMATRIX world)
{
    Renderer::SetWorldMatrix(world);
    auto* context = Renderer::GetDeviceContext();
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    drawParts(m_opaqueParts, false);

    if (m_transparentParts.empty())
        return;

    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> previousDepth;
    UINT stencilRef;
    context->OMGetDepthStencilState(previousDepth.GetAddressOf(), &stencilRef);
    Renderer::SetDepthEnable(false);
    drawParts(m_transparentParts, true);
    context->OMSetDepthStencilState(previousDepth.Get(), stencilRef);
}

// =========================================================
// 輪郭パスでは、虹彩やまつ毛などの透過パーツを押し出さない
// =========================================================
void AnimationModel::drawOutline()
{
    Renderer::SetWorldMatrix(XMMatrixRotationY(m_modelYawOffset) * m_GameObject->GetMatrx());
    Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    drawParts(m_opaqueParts, false);
}

// Shadow pass shares the current deformed buffers and excludes transparent parts.
void AnimationModel::drawShadow(FXMMATRIX world)
{
    Renderer::SetWorldMatrix(world);
    Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    drawParts(m_opaqueParts, false);
}

void AnimationModel::drawInstances(UINT count)
{
    Renderer::GetDeviceContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    drawParts(m_opaqueParts, false, count);
}

void AnimationModel::drawParts(const std::vector<DrawPart>& parts, bool alphaBlend, UINT instanceCount)
{
    auto* context = Renderer::GetDeviceContext();
    constexpr UINT stride = sizeof(VERTEX_3D);
    constexpr UINT offset = 0;

    MATERIAL material{};
    material.AlphaBlend = alphaBlend;
    material.AlphaCutoff = alphaBlend ? 1.0f / 255.0f : 0.5f;

    for (const DrawPart& part : parts)
    {
        material.Diffuse = part.diffuse;
        material.Ambient = part.diffuse;
        if (part.surfaceMaterialId) material.Ambient.w = static_cast<float>(part.surfaceMaterialId);
        else if (part.landscapeSurface != LandscapeSurface::none)
            material.Ambient.w = -static_cast<float>(part.landscapeSurface);
        material.TextureEnable = part.texture != nullptr;
        material.Emission.w = part.nightSurface == NightSurface::none ? static_cast<float>(part.characterMaterial)
            : -static_cast<float>(part.nightSurface);
        material.Specular = m_useCharacterMaterials ? part.irisUvBounds : part.wind;
        // 散策の静的モデルだけに材質マップを割り当てる。担当:ozawa souma        日付:2026/11/29
        if (part.pbr)
        {
            material.Emission = { part.roughness, part.metallic, part.normalScale, 0.0f };
            material.Shininess = part.metallicRoughness ? 2.0f : 1.0f;
            ID3D11ShaderResourceView* maps[] = { part.normal, part.metallicRoughness };
            context->PSSetShaderResources(16, 2, maps);
        }
        else
        {
            material.Shininess = 0.0f;
            material.Emission.x = material.Emission.y = material.Emission.z = 0.0f;
        }
        Renderer::SetMaterial(material);
        context->PSSetShaderResources(0, 1, &part.texture);

        const unsigned int meshIndex = part.meshIndex;
        context->IASetVertexBuffers(0, 1, &m_VertexBuffer[meshIndex], &stride, &offset);
        context->IASetIndexBuffer(m_IndexBuffer[meshIndex], DXGI_FORMAT_R32_UINT, 0);
        if (instanceCount) context->DrawIndexedInstanced(m_indexCounts[meshIndex], instanceCount, 0, 0, 0);
        else context->DrawIndexed(m_indexCounts[meshIndex], 0, 0);
    }
}

// =========================================================
// FBX の透過指定で描画順を分け、各パーツのテクスチャを解決する
// =========================================================
void AnimationModel::loadDrawParts(bool staticMesh, SurfaceMaterialClassifier classify)
{
    const auto file = m_ModelPath.substr(m_ModelPath.find_last_of("/\\") + 1);
    for (unsigned int meshIndex = 0; meshIndex < m_AiScene->mNumMeshes; ++meshIndex)
    {
        const aiMesh* mesh = m_AiScene->mMeshes[meshIndex];
        const aiMaterial* material = m_AiScene->mMaterials[mesh->mMaterialIndex];

        aiString texturePath;
        aiColor3D diffuse(1.0f, 1.0f, 1.0f);
        float opacity = 1.0f;
        material->Get(AI_MATKEY_COLOR_DIFFUSE, diffuse);
        material->Get(AI_MATKEY_OPACITY, opacity);
        const bool transparent = material->GetTextureCount(aiTextureType_OPACITY) > 0 || opacity < 1.0f;
        aiString alphaMode;
        const bool alphaCutout = staticMesh && !transparent
            && material->Get(AI_MATKEY_GLTF_ALPHAMODE, alphaMode) == AI_SUCCESS
            && std::strcmp(alphaMode.C_Str(), "MASK") == 0;

        ID3D11ShaderResourceView* texture = nullptr;
        if (material->GetTexture(aiTextureType_DIFFUSE, 0, &texturePath) == AI_SUCCESS)
        {
            texture = loadTexture(m_AiScene->GetEmbeddedTexture(texturePath.C_Str()), false, alphaCutout);
            if (!texture)
            {
                const std::string reference = texturePath.C_Str();
                const auto filename = reference.substr(reference.find_last_of("/\\") + 1);
                const auto folder = m_ModelPath.substr(0, m_ModelPath.find_last_of("/\\") + 1);
                const auto path = folder + filename;
                auto& external = m_externalTextures[alphaCutout ? path + "|mask" : path];
                if (!external)
                {
                    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.c_str(), -1, nullptr, 0);
                    std::wstring widePath(length, L'\0');
                    ScratchImage image;
                    if (length > 0 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                        path.c_str(), -1, &widePath[0], length)
                        && SUCCEEDED(LoadFromWICFile(widePath.c_str(), WIC_FLAGS_NONE, nullptr, image)))
                        createTextureView(image, &external, false, alphaCutout);
                }
                texture = external;
            }
            if (!texture)
                ++m_missingTextures;
        }

        auto profile = CharacterMaterial::generic;
        if (m_useCharacterMaterials)
        {
            aiString name;
            material->Get(AI_MATKEY_NAME, name);
            const std::string label = name.C_Str();
            if (label.find("_SKIN") != std::string::npos) profile = CharacterMaterial::skin;
            else if (label.find("_HAIR") != std::string::npos) profile = CharacterMaterial::hair;
            else if (label.find("EyeIris") != std::string::npos) profile = CharacterMaterial::eyeIris;
            else if (label.find("EyeWhite") != std::string::npos) profile = CharacterMaterial::eyeWhite;
            else if (label.find("EyeHighlight") != std::string::npos) profile = CharacterMaterial::eyeHighlight;
            else if (label.find("_EYE") != std::string::npos || label.find("_FACE") != std::string::npos)
                profile = CharacterMaterial::faceDetail;
            else if (label.find("_CLOTH") != std::string::npos) profile = CharacterMaterial::cloth;
        }
        XMFLOAT4 irisUvBounds{};
        if (profile == CharacterMaterial::eyeIris && mesh->HasTextureCoords(0) && mesh->mNumVertices > 0)
        {
            const auto* uv = mesh->mTextureCoords[0];
            irisUvBounds = {uv[0].x, uv[0].y, uv[0].x, uv[0].y};
            for (unsigned int i = 1; i < mesh->mNumVertices; ++i)
            {
                irisUvBounds.x = std::min(irisUvBounds.x, uv[i].x);
                irisUvBounds.y = std::min(irisUvBounds.y, uv[i].y);
                irisUvBounds.z = std::max(irisUvBounds.z, uv[i].x);
                irisUvBounds.w = std::max(irisUvBounds.w, uv[i].y);
            }
        }
        auto& parts = transparent ? m_transparentParts : m_opaqueParts;
        aiString name;
        if (staticMesh || classify) material->Get(AI_MATKEY_NAME, name);
        const auto wind = staticMesh ? foliageWind(file, name.C_Str(), m_staticHalfExtents.y) : XMFLOAT4{};
        const float flexible = std::min(1.0f, std::max(0.0f, (wind.x - 0.035f) / 0.055f));
        const float maxResponse = 10.0f - 7.3f * flexible * flexible * (3.0f - 2.0f * flexible);
        m_windReach = std::max(m_windReach, (wind.x + wind.y) * std::abs(wind.w) * maxResponse);
        DrawPart part{
            meshIndex, { diffuse.r, diffuse.g, diffuse.b, opacity }, texture, profile, irisUvBounds, wind };
        if (staticMesh)
        {
            const std::string surface = name.C_Str();
            if (surface == "StreetLampLens") part.nightSurface = NightSurface::lampLens;
            else if (surface == "VendingDisplay") part.nightSurface = NightSurface::vendingDisplay;
            else if (surface == "RuralForest") part.landscapeSurface = LandscapeSurface::forest;
            else if (surface == "RuralMountain") part.landscapeSurface = LandscapeSurface::mountain;
            else if (surface == "plaster" || surface == "hallPlaster" || surface == "shrinePlaster")
                part.landscapeSurface = LandscapeSurface::plaster;
            else if (surface == "hallTimber" || surface == "hallDarkWood" || surface == "shrineTimber"
                || surface == "weatheredTimber" || file == "bridge-deck.obj" || file == "bridge-rails.obj")
                part.landscapeSurface = LandscapeSurface::timber;
            else if (surface == "shrineStone" || surface == "shrineWeathered" || surface == "shrinePlinthStone"
                || surface == "temizuStone" || surface == "foundation")
                part.landscapeSurface = LandscapeSurface::stone;
        }
        if (staticMesh && part.nightSurface == NightSurface::none && !transparent && wind.w <= 0.0f && mesh->HasTextureCoords(0))
        {
            const auto surfaceMap = [&](aiTextureType type, unsigned int index)
            {
                aiString path;
                unsigned int uv = 0;
                if (material->GetTexture(type, index, &path, nullptr, &uv) != AI_SUCCESS || uv != 0)
                    return static_cast<ID3D11ShaderResourceView*>(nullptr);
                return loadTexture(m_AiScene->GetEmbeddedTexture(path.C_Str()), true);
            };
            const bool hasRoughness = material->Get(AI_MATKEY_ROUGHNESS_FACTOR, part.roughness) == AI_SUCCESS;
            const bool hasMetallic = material->Get(AI_MATKEY_METALLIC_FACTOR, part.metallic) == AI_SUCCESS;
            part.normal = surfaceMap(aiTextureType_NORMALS, 0);
            part.metallicRoughness = surfaceMap(AI_MATKEY_GLTF_PBRMETALLICROUGHNESS_METALLICROUGHNESS_TEXTURE);
            if (part.normal)
            {
                part.normalScale = 1.0f;
                material->Get(AI_MATKEY_GLTF_TEXTURE_SCALE(aiTextureType_NORMALS, 0), part.normalScale);
            }
            part.pbr = hasRoughness || hasMetallic || part.normal || part.metallicRoughness;
        }
        if (classify) part.surfaceMaterialId = classify(name.C_Str(), mesh->mName.C_Str());
        parts.push_back(part);
    }
}

// Graphics Lab 向けの人物材質とテクスチャのミップマップ対応 担当:ozawa souma        日付:2026/11/28
void AnimationModel::createTextureView(const DirectX::ScratchImage& image, ID3D11ShaderResourceView** view,
    bool linearData, bool alphaCutout) const
{
    const auto createView = [&](const ScratchImage& source)
    {
        const auto flags = (m_useCharacterMaterials || linearData) ? CREATETEX_IGNORE_SRGB : CREATETEX_DEFAULT;
        return CreateShaderResourceViewEx(Renderer::GetDevice(), source.GetImages(), source.GetImageCount(),
            source.GetMetadata(), D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0, flags, view);
    };

    const auto& metadata = image.GetMetadata();
    const bool generateMips = (m_generateTextureMipmaps || linearData) && metadata.mipLevels == 1;
    if (generateMips && !alphaCutout)
    {
        const auto sampleFormat = (m_useCharacterMaterials || linearData)
            ? MakeLinear(metadata.format) : metadata.format;
        if (TextureMipmaps::generateOnGpu(Renderer::GetDevice(), Renderer::GetDeviceContext(),
            image, sampleFormat, !linearData, !linearData, view)) return;
    }

    ScratchImage mipmaps;
    const auto flags = linearData ? TEX_FILTER_BOX
        : TEX_FILTER_BOX | TEX_FILTER_SRGB | TEX_FILTER_SEPARATE_ALPHA;
    if (generateMips
        && SUCCEEDED(GenerateMipMaps(image.GetImages(), image.GetImageCount(), image.GetMetadata(), flags, 0, mipmaps)))
    {
        // 草や葉を縮小しても、0.5の切り抜きで覆う面積を保つ。担当:ozawa souma        日付:2026/11/29
        if (alphaCutout)
            ScaleMipMapsAlphaForCoverage(image.GetImages(), image.GetImageCount(), image.GetMetadata(), 0, 0.5f, mipmaps);
        if (SUCCEEDED(createView(mipmaps))) return;
    }

    createView(image);
}

ID3D11ShaderResourceView* AnimationModel::loadTexture(const aiTexture* embedded, bool linearData, bool alphaCutout)
{
    if (!embedded)
        return nullptr;

    auto& textures = linearData ? m_surfaceTextures : (alphaCutout ? m_cutoutTextures : m_textures);
    const auto cached = textures.find(embedded);
    if (cached != textures.end())
        return cached->second;

    ID3D11ShaderResourceView* texture = nullptr;
    if (embedded->mHeight == 0)
    {
        // 圧縮された埋め込み画像を展開し、アルファ付きのまま GPU に送る。
        ScratchImage image;
        const auto wicFlags = linearData ? WIC_FLAGS_IGNORE_SRGB : WIC_FLAGS_NONE;
        if (SUCCEEDED(LoadFromWICMemory(embedded->pcData, embedded->mWidth, wicFlags, nullptr, image)))
        {
            createTextureView(image, &texture, linearData, alphaCutout);
        }
    }

    textures.emplace(embedded, texture);
    return texture;
}

// =========================================================
// モデル本体を読み込み、描画用のバッファとモーフ一覧を作る
// =========================================================
void AnimationModel::Load(const char* fileName)
{
    const bool loaded = tryLoad(fileName);
    assert(loaded);
    (void)loaded;
}

bool AnimationModel::loadStaticCollider(MeshCollider& collider, bool includeFoliage) const
{
    const std::unique_ptr<const aiScene, decltype(&aiReleaseImport)> scene(
        importStaticScene(m_ModelPath.c_str()), aiReleaseImport);
    aiVector3D center, size;
    float unit;
    if (!scene || !scene->mNumMeshes || !staticMeshFrame(*scene, center, size, unit)) return false;

    std::vector<MeshCollider::Triangle> triangles;
    const auto file = m_ModelPath.substr(m_ModelPath.find_last_of("/\\") + 1);
    for (unsigned int m = 0; m < scene->mNumMeshes; ++m)
    {
        const auto& mesh = *scene->mMeshes[m];
        aiString material;
        scene->mMaterials[mesh.mMaterialIndex]->Get(AI_MATKEY_NAME, material);
        // Wind-driven leaf and grass cards are visual surfaces with transparent holes.
        if (!includeFoliage && foliageWind(file, material.C_Str(), m_staticHalfExtents.y).w > 0.0f) continue;
        for (unsigned int i = 0; i < mesh.mNumFaces; ++i)
        {
            const auto& face = mesh.mFaces[i];
            if (face.mNumIndices != 3) continue;
            MeshCollider::Triangle triangle;
            for (unsigned int v = 0; v < 3; ++v)
            {
                const auto p = (mesh.mVertices[face.mIndices[v]] - center) / unit;
                triangle.points[v] = { p.x, p.y, p.z };
            }
            triangles.push_back(triangle);
        }
    }
    collider.build(std::move(triangles));
    return !collider.triangles().empty();
}

bool AnimationModel::tryLoad(const char* fileName, bool staticMesh, SurfaceMaterialClassifier classify)
{
    if (m_AiScene || !m_indexCounts.empty())
        return false;

    m_ModelPath = fileName;
    m_AiScene = staticMesh ? importStaticScene(fileName) : aiImportFile(fileName, importFlags);
    if (!m_AiScene)
        return false;

    if (!m_AiScene->mRootNode || m_AiScene->mNumMeshes == 0)
    {
        Uninit();
        return false;
    }

    const unsigned int meshCount = m_AiScene->mNumMeshes;
    aiVector3D center{};
    float unit = 1.0f;
    if (staticMesh)
    {
        aiVector3D size;
        if (!staticMeshFrame(*m_AiScene, center, size, unit))
        {
            aiReleaseImport(m_AiScene);
            m_AiScene = nullptr;
            return false;
        }
        m_staticHalfExtents = { size.x / (2.0f * unit), size.y / (2.0f * unit), size.z / (2.0f * unit) };
    }
    m_VertexBuffer = new ID3D11Buffer*[meshCount]{};
    m_IndexBuffer = new ID3D11Buffer*[meshCount]{};
    m_indexCounts.resize(meshCount);
    if (!staticMesh)
    {
        m_DeformVertex = new std::vector<DEFORM_VERTEX>[meshCount];
        CreateBone(m_AiScene->mRootNode);
        // 着地時にだけ使う支点と、基準姿勢での足元を覚えておく。
        const auto* root = m_AiScene->mRootNode;
        m_landingArmature = root->FindNode(aiString("Armature"));
        m_landingLeftFoot = root->FindNode(aiString("J_Bip_L_Foot"));
        m_landingRightFoot = root->FindNode(aiString("J_Bip_R_Foot"));
        if (m_landingLeftFoot && m_landingRightFoot)
            m_landingFootCenterZ = landingFootCenterZ();
    }

    for (unsigned int m = 0; m < meshCount; ++m)
    {
        const aiMesh* mesh = m_AiScene->mMeshes[m];
        if (!mesh->HasPositions() || !mesh->HasNormals() || !mesh->HasFaces())
        {
            Uninit();
            return false;
        }

        aiString materialName;
        if (staticMesh && mesh->HasVertexColors(0))
            m_AiScene->mMaterials[mesh->mMaterialIndex]->Get(AI_MATKEY_NAME, materialName);
        // The rural foliage vertex colors add color variation. Opacity comes from the texture.
        const bool useVertexColors = std::strncmp(materialName.C_Str(), "Rural", 5) == 0;
        std::vector<VERTEX_3D> vertices(mesh->mNumVertices);
        if (m_DeformVertex) m_DeformVertex[m].resize(mesh->mNumVertices);
        for (unsigned int v = 0; v < mesh->mNumVertices; ++v)
        {
            const auto position = (mesh->mVertices[v] - center) / unit;
            const auto& normal = mesh->mNormals[v];
            const auto color = useVertexColors ? mesh->mColors[0][v] : aiColor4D(1, 1, 1, 1);
            vertices[v] = { { position.x, position.y, position.z }, { normal.x, normal.y, normal.z },
                { color.r, color.g, color.b, 1.0f }, mesh->HasTextureCoords(0)
                    ? XMFLOAT2(mesh->mTextureCoords[0][v].x, mesh->mTextureCoords[0][v].y)
                    : XMFLOAT2(0.0f, 0.0f) };
        }

        std::vector<unsigned int> indices;
        indices.reserve(static_cast<size_t>(mesh->mNumFaces) * 3);
        for (unsigned int f = 0; f < mesh->mNumFaces; ++f)
        {
            const auto& face = mesh->mFaces[f];
            if (face.mNumIndices != 3)
            {
                Uninit();
                return false;
            }

            indices.insert(indices.end(), face.mIndices, face.mIndices + 3);
        }

        auto* device = Renderer::GetDevice();
        D3D11_BUFFER_DESC desc{};
        D3D11_SUBRESOURCE_DATA data{};
        desc.Usage = staticMesh ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DYNAMIC;
        desc.ByteWidth = static_cast<UINT>(sizeof(VERTEX_3D) * vertices.size());
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        desc.CPUAccessFlags = staticMesh ? 0 : D3D11_CPU_ACCESS_WRITE;
        data.pSysMem = vertices.data();
        const HRESULT vertexResult = device->CreateBuffer(&desc, &data, &m_VertexBuffer[m]);

        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.ByteWidth = static_cast<UINT>(sizeof(unsigned int) * indices.size());
        desc.BindFlags = D3D11_BIND_INDEX_BUFFER;
        desc.CPUAccessFlags = 0;
        data.pSysMem = indices.data();
        if (FAILED(vertexResult) || FAILED(device->CreateBuffer(&desc, &data, &m_IndexBuffer[m])))
        {
            Uninit();
            return false;
        }

        m_indexCounts[m] = static_cast<UINT>(indices.size());
        if (staticMesh) continue;

        for (unsigned int b = 0; b < mesh->mNumBones; ++b)
        {
            const aiBone* bone = mesh->mBones[b];
            const auto boneEntry = m_Bone.find(bone->mName.C_Str());
            if (boneEntry == m_Bone.end())
            {
                Uninit();
                return false;
            }
            // References to map elements survive rehash. Vertices are released before the map.
            boneEntry->second.Name = boneEntry->first;
            boneEntry->second.OffsetMatrix = bone->mOffsetMatrix;
            boneEntry->second.isSkinBone = true;

            for (unsigned int w = 0; w < bone->mNumWeights; ++w)
            {
                const auto& weight = bone->mWeights[w];
                if (weight.mVertexId >= mesh->mNumVertices || m_DeformVertex[m][weight.mVertexId].BoneNum >= 4)
                {
                    Uninit();
                    return false;
                }

                auto& vertex = m_DeformVertex[m][weight.mVertexId];
                const int slot = vertex.BoneNum++;
                vertex.Bones[slot] = &boneEntry->second;
                vertex.BoneWeight[slot] = weight.mWeight;
            }
        }

        for (unsigned int i = 0; i < mesh->mNumAnimMeshes; ++i)
        {
            const aiAnimMesh* morph = mesh->mAnimMeshes[i];
            if (!morph->mVertices || morph->mNumVertices != mesh->mNumVertices || !morph->mName.length)
                continue;

            const char* name = morph->mName.C_Str();
            if (std::find(m_morphNames.begin(), m_morphNames.end(), name) == m_morphNames.end())
                m_morphNames.emplace_back(name);
        }
    }

    loadDrawParts(staticMesh, classify);
    if (staticMesh)
    {
        aiReleaseImport(m_AiScene);
        m_AiScene = nullptr;
    }
    return true;
}

// =========================================================
// 体のモーションを登録し、プレビューでは秒をティックに変換する
// =========================================================
bool AnimationModel::LoadAnimation(const char* fileName, const char* name)
{
    if (!m_AiScene)
        return false;

    if (m_Animation.find(name) != m_Animation.end())
        return true;

    const aiScene* clip = m_ModelPath == fileName ? m_AiScene : aiImportFile(fileName,
        aiProcessPreset_TargetRealtime_MaxQuality | aiProcess_ConvertToLeftHanded);
    if (!clip || !clip->HasAnimations())
    {
        if (clip && clip != m_AiScene)
            aiReleaseImport(clip);
        return false;
    }

    const auto* animation = clip->mAnimations[0];
    for (unsigned int i = 0; i < animation->mNumChannels; ++i)
    {
        const auto bone = m_Bone.find(animation->mChannels[i]->mNodeName.C_Str());
        if (bone != m_Bone.end() && bone->second.isSkinBone)
        {
            m_Animation.emplace(name, clip);
            return true;
        }
    }

    if (clip != m_AiScene)
        aiReleaseImport(clip);
    return false;
}

double AnimationModel::clipDuration(const char* name) const
{
    const auto clip = m_Animation.find(name);
    if (clip == m_Animation.end())
        return 0.0;
    const auto& animation = *clip->second->mAnimations[0];
    return animation.mDuration / (animation.mTicksPerSecond > 0.0 ? animation.mTicksPerSecond : 60.0);
}

bool AnimationModel::hasAnimation(const char* name) const
{
    return m_Animation.find(name) != m_Animation.end();
}

// =========================================================
// FBXの時刻に対応する単一クリップの姿勢を適用する
// =========================================================
bool AnimationModel::sampleClip(const char* name, double seconds, RootTravel rootTravel)
{
    return samplePose(name, seconds, rootTravel, 0.0f, false, true);
}

void AnimationModel::sampleCrossfade(const char* a, float ta, const char* b, float tb, float weight)
{
    auto sample = [&](const char* key, float time) {
        const auto& anim = *m_Animation.at(key)->mAnimations[0];
        const double rate = anim.mTicksPerSecond > 0 ? anim.mTicksPerSecond : 60.0;
        sampleBones(anim,std::min(time*rate,anim.mDuration),RootTravel::authored);
    };
    sample(a,ta);
    m_transitionPose.clear();
    for (auto& pair : m_Bone)
    {
        TransitionBone source{};
        source.bone = &pair.second;
        source.bone->AnimationMatrix.Decompose(source.scale,source.rotation,source.position);
        source.rotation.Normalize();
        m_transitionPose.push_back(source);
    }
    sample(b,tb);
    blendTransitionPose(weight);
    m_transitionPose.clear();
    refreshPose();
}

bool AnimationModel::sampleBlendedClip(const char* name, double seconds, float dt, RootTravel rootTravel, bool restart, bool loop)
{
    return samplePose(name, seconds, rootTravel, dt, restart, loop);
}

bool AnimationModel::samplePose(const char* name, double seconds, RootTravel rootTravel, float dt, bool restart, bool loop)
{
    const auto clip = m_Animation.find(name);
    if (clip == m_Animation.end())
        return false;

    const auto& animation = *clip->second->mAnimations[0];
    const double rate = animation.mTicksPerSecond > 0.0 ? animation.mTicksPerSecond : 60.0;
    const float weight = dt > 0.0f ? updatePoseTransition(name, rootTravel, dt, restart) : 1.0f;
    // 単発再生は終端で止め、最後のフレームで先頭へ戻さない。
    const double time = seconds * rate;
    const double tick = loop ? wrapAnimationTime(time, &animation) : std::min(time, animation.mDuration);
    applyPose(animation, tick, rootTravel, weight);
    return true;
}

// 表示中のポーズを保存し、短時間で次の姿勢へつなぐ。
float AnimationModel::updatePoseTransition(const char* name, RootTravel rootTravel, float dt, bool restart)
{
    constexpr float duration = 0.10f;
    if (restart || m_sampledClip != name || m_sampledRootTravel != rootTravel)
    {
        if (!m_sampledClip.empty())
        {
            m_transitionPose.clear();
            m_transitionPose.reserve(m_Bone.size());
            for (auto& pair : m_Bone)
            {
                TransitionBone source{};
                source.bone = &pair.second;
                source.bone->AnimationMatrix.Decompose(source.scale, source.rotation, source.position);
                source.rotation.Normalize();
                m_transitionPose.push_back(source);
            }
            m_transitionElapsed = 0.0f;
        }

        m_sampledClip = name;
        m_sampledRootTravel = rootTravel;
    }

    if (m_transitionPose.empty() || m_transitionElapsed >= duration)
        return 1.0f;

    const float phase = m_transitionElapsed / duration;
    m_transitionElapsed += dt;
    return phase * phase * (3.0f - 2.0f * phase);
}

// 保存した姿勢と次のクリップの姿勢を、ボーンごとに補間する。
void AnimationModel::blendTransitionPose(float weight)
{
    for (const auto& source : m_transitionPose)
    {
        auto& matrix = source.bone->AnimationMatrix;
        aiVector3D scale, position;
        aiQuaternion rotation, blendedRotation;
        matrix.Decompose(scale, rotation, position);
        aiQuaternion::Interpolate(blendedRotation, source.rotation, rotation.Normalize(), weight);
        const float sourceWeight = 1.0f - weight;
        matrix = aiMatrix4x4(source.scale * sourceWeight + scale * weight, blendedRotation.Normalize(),
            source.position * sourceWeight + position * weight);
    }
}

// =========================================================
// プレビューで使い終えた追加クリップのメモリを解放する
// =========================================================
void AnimationModel::unloadAnimation(const char* name)
{
    const auto clip = m_Animation.find(name);
    if (clip == m_Animation.end())
        return;

    if (clip->second != m_AiScene)
        aiReleaseImport(clip->second);
    m_Animation.erase(clip);
}

// =========================================================
// モーフの検索は名前を切り替えたときにだけ行う
// =========================================================
void AnimationModel::setMorph(const std::string& name, float weight)
{
    m_activeMorphLayerCount = name.empty() || weight <= 0.0f ? 0 : 1;
    if (!m_activeMorphLayerCount)
        return;

    if (m_morphLayers.empty())
        m_morphLayers.resize(1);
    setMorphLayer(m_morphLayers[0], name, weight);
}

void AnimationModel::setOverlayMorph(const std::string& name, float weight)
{
    setMorphLayer(m_overlayMorph, name, weight);
}

void AnimationModel::setExpressionMorphs(const std::vector<std::pair<std::string, float>>& morphs, float blend)
{
    const auto count = std::min(morphs.size(), MorphTarget::maxExtraTargets);
    m_expressionLayers.resize(count);
    m_expressionBlend = fmaxf(0.0f, fminf(1.0f, blend));
    for (size_t i = 0; i < count; ++i)
        setMorphLayer(m_expressionLayers[i], morphs[i].first, morphs[i].second);
}

void AnimationModel::setMorphBlend(const std::string& base, const std::string& target, float blend,
    const std::vector<MorphTarget>& extraMorphs, float time)
{
    const auto extraCount = extraMorphs.size() > MorphTarget::maxExtraTargets
        ? MorphTarget::maxExtraTargets : extraMorphs.size();
    m_activeMorphLayerCount = extraCount + 2;
    if (m_morphLayers.size() < m_activeMorphLayerCount)
        m_morphLayers.resize(m_activeMorphLayerCount);

    setMorphLayer(m_morphLayers[0], base, 1.0f - blend);
    setMorphLayer(m_morphLayers[1], target, blend);
    for (std::size_t i = 0; i < extraCount; ++i)
    {
        const auto& morph = extraMorphs[i];
        const float weight = sampleExpression(time, morph.start, morph.peak, morph.end, morph.weight, morph.curve);
        setMorphLayer(m_morphLayers[i + 2], morph.name, weight);
    }
}

void AnimationModel::setMorphLayer(MorphLayer& layer, const std::string& name, float weight)
{
    layer.weight = fmaxf(0.0f, fminf(1.0f, weight));
    if (!m_AiScene || name == layer.name)
        return;

    layer.name = name;
    layer.meshes.resize(m_AiScene->mNumMeshes, nullptr);
    if (name.empty())
    {
        std::fill(layer.meshes.begin(), layer.meshes.end(), nullptr);
        return;
    }
    for (unsigned int m = 0; m < m_AiScene->mNumMeshes; ++m)
    {
        const aiMesh* mesh = m_AiScene->mMeshes[m];
        layer.meshes[m] = nullptr;
        for (unsigned int i = 0; i < mesh->mNumAnimMeshes; ++i)
        {
            const aiAnimMesh* morph = mesh->mAnimMeshes[i];
            if (morph->mVertices && morph->mNumVertices == mesh->mNumVertices && name == morph->mName.C_Str())
            {
                layer.meshes[m] = morph;
                break;
            }
        }
    }
}

bool AnimationModel::loadCorrectiveMorph(std::istream& input)
{
    m_correctiveOffsets.clear();
    m_correctiveWeight = 0;
    if (!m_AiScene || !m_DeformVertex) return false;
    std::string tag;
    unsigned int version = 0, meshIndex = 0, vertexCount = 0, count = 0;
    if (!(input >> tag >> version >> meshIndex >> vertexCount >> count) || tag != "correctiveMorph"
        || version != 1 || meshIndex >= m_AiScene->mNumMeshes || count == 0 || count > vertexCount)
        return false;
    const auto* mesh = m_AiScene->mMeshes[meshIndex];
    if (mesh->mNumVertices != vertexCount) return false;

    std::vector<aiVector3D> offsets(vertexCount);
    unsigned int previous = 0;
    for (unsigned int i = 0; i < count; ++i)
    {
        unsigned int index = 0;
        aiVector3D base, offset;
        if (!(input >> index >> base.x >> base.y >> base.z >> offset.x >> offset.y >> offset.z)
            || index >= vertexCount || (i > 0 && index <= previous)
            || !((mesh->mVertices[index] - base).SquareLength() <= 1e-10f)
            || !(offset.SquareLength() <= 1.0f))
            return false;
        offsets[index] = offset;
        previous = index;
    }
    if (input >> tag || !input.eof()) return false;
    m_correctiveMesh = meshIndex;
    m_correctiveOffsets = std::move(offsets);
    return true;
}

// =========================================================
// Read the authored stride once so gameplay speed matches foot motion.
// =========================================================
void AnimationModel::CreateBone(aiNode* node)
	{
		BONE bone;
		// Preserve the FBX hierarchy transform for nodes without animation keys.
		bone.BindMatrix = node->mTransformation;
		bone.AnimationMatrix = bone.BindMatrix;

		m_Bone[node->mName.C_Str()] = bone;

		for (unsigned int n = 0; n < node->mNumChildren; n++)
		{
			CreateBone(node->mChildren[n]);
		}

	}


	void AnimationModel::Uninit()
	{
        for (size_t m = 0; m < m_indexCounts.size(); ++m)
		{
            if (m_VertexBuffer && m_VertexBuffer[m])
                m_VertexBuffer[m]->Release();
            if (m_IndexBuffer && m_IndexBuffer[m])
                m_IndexBuffer[m]->Release();
		}

		delete[] m_VertexBuffer;
		delete[] m_IndexBuffer;

		delete[] m_DeformVertex;


        m_poseModifier = {};
        m_poseRestore.clear();
        m_opaqueParts.clear();
        m_transparentParts.clear();
        for (const auto& entry : m_textures)
        {
            if (entry.second)
                entry.second->Release();
        }
        m_textures.clear();
        for (const auto& entry : m_surfaceTextures)
            if (entry.second)
                entry.second->Release();
        m_surfaceTextures.clear();
        for (const auto& entry : m_cutoutTextures)
            if (entry.second)
                entry.second->Release();
        m_cutoutTextures.clear();
        for (const auto& entry : m_externalTextures)
            if (entry.second)
                entry.second->Release();
        m_externalTextures.clear();



		for (std::pair<const std::string, const aiScene*> pair : m_Animation)
		{
			if (pair.second != m_AiScene)
				aiReleaseImport(pair.second);
		}

        m_Animation.clear();
        m_transitionPose.clear();
        m_sampledClip.clear();
        m_Bone.clear();
        m_landingArmature = nullptr;
        m_landingLeftFoot = nullptr;
        m_landingRightFoot = nullptr;
        m_morphNames.clear();
        m_morphLayers.clear();
        m_vertexTint.clear();
        m_motionAnchors.clear();
        m_overlayMorph = MorphLayer{};
        m_correctiveOffsets.clear();
        m_correctiveWeight = 0;
        m_expressionLayers.clear();
        m_expressionBlend = 0;
        m_activeMorphLayerCount = 0;
        m_missingTextures = 0;
        m_VertexBuffer = nullptr;
        m_IndexBuffer = nullptr;
        m_DeformVertex = nullptr;
        m_indexCounts.clear();
        m_windReach = 0.0f;
        if (m_AiScene) aiReleaseImport(m_AiScene);
        m_AiScene = nullptr;

	}





// =========================================================
// 二つのモーションを補間してスキニング頂点を更新
// =========================================================
// ボーンのオフセットを掛ける前の姿勢を、モデル座標で求める。
aiMatrix4x4 AnimationModel::poseMatrix(const aiNode* node) const
{
    if (!node)
        return aiMatrix4x4();

    return poseMatrix(node->mParent) * m_Bone.at(node->mName.C_Str()).AnimationMatrix;
}

float AnimationModel::landingFootCenterZ() const
{
    return (poseMatrix(m_landingLeftFoot).c4 + poseMatrix(m_landingRightFoot).c4) * 0.5f;
}

// 足元の前後位置を揃える。ボーンの回転と高さは変更しない。
void AnimationModel::anchorLandingFeet()
{
    if (!m_landingArmature || !m_landingLeftFoot || !m_landingRightFoot)
        return;

    const float correction = m_landingFootCenterZ - landingFootCenterZ();
    auto parentInverse = poseMatrix(m_landingArmature->mParent);
    parentInverse.Inverse();

    auto& root = m_Bone.at(m_landingArmature->mName.C_Str()).AnimationMatrix;
    root.a4 += parentInverse.a3 * correction;
    root.b4 += parentInverse.b3 * correction;
    root.c4 += parentInverse.c3 * correction;
}

// FBXのキーから対象のボーン姿勢を求める。
void AnimationModel::sampleBones(const aiAnimation& animation, double tick, RootTravel rootTravel)
{
    PoseTimer timer(m_metrics);
    for (auto& pair : m_Bone)
        pair.second.AnimationMatrix = pair.second.BindMatrix;

    // FBXにあるボーンだけを動かし、キーがないボーンは基準姿勢で描く。
    for (unsigned int i = 0; i < animation.mNumChannels; ++i)
    {
        const auto* channel = animation.mChannels[i];
        const auto bone = m_Bone.find(channel->mNodeName.C_Str());
        if (bone == m_Bone.end() || !channel->mNumRotationKeys ||
            !channel->mNumPositionKeys || !channel->mNumScalingKeys)
            continue;

        auto rotation = sampleRotation(channel->mRotationKeys, channel->mNumRotationKeys, tick);
        const bool removeTravel = rootTravel == RootTravel::removeHorizontalCycle && animation.mDuration > 0.0
            && channel->mNodeName == aiString("Armature");
        auto position = removeTravel
            ? removeHorizontalCycleTravel(*channel, tick, animation.mDuration)
            : sampleVector(channel->mPositionKeys, channel->mNumPositionKeys, tick);
        // ジャンプと着地の位置はゲーム側の移動・接地で制御する。
        if ((rootTravel == RootTravel::anchorLandingFeet || rootTravel == RootTravel::lockTranslation)
            && channel->mNodeName == aiString("Armature"))
        {
            const auto& bind = bone->second.BindMatrix;
            position.x = bind.a4;
            position.z = bind.c4;
            if (rootTravel == RootTravel::lockTranslation)
                position.y = bind.b4;
        }
        const auto scale = sampleVector(channel->mScalingKeys, channel->mNumScalingKeys, tick);
        bone->second.AnimationMatrix = aiMatrix4x4(scale, rotation.Normalize(), position);
    }
    timer.finish(&PoseMetrics::bones);
    size_t anchor = 0;
}

void AnimationModel::applyPose(const aiAnimation& animation, double tick, RootTravel rootTravel, float weight)
{
    // 切り替え直後は表示中の姿勢をそのまま描く。
    if (weight > 0.0f)
    {
        sampleBones(animation, tick, rootTravel);
        if (rootTravel == RootTravel::anchorLandingFeet)
            anchorLandingFeet();
        if (weight < 1.0f)
            blendTransitionPose(weight);
    }

    // FBXのボーンオフセットを使ってスキニング行列を求める。
    refreshPose();
}

// Called only inside the pose modifier. refreshPose restores the base after upload.
bool AnimationModel::applyUpperBody(const Dialogue::LayerPose& layer)
{
    if (layer.upper <= 0 || layer.motion.empty()) return true;
    const auto clip = m_Animation.find(layer.motion);
    if (clip == m_Animation.end()) return false;
    const auto& anim = *clip->second->mAnimations[0];
    const double rate = anim.mTicksPerSecond > 0 ? anim.mTicksPerSecond : 60.0;
    const double tick = std::min(layer.seconds * rate, anim.mDuration);
    bool applied = false;
    for (unsigned i = 0; i < anim.mNumChannels; ++i)
    {
        const auto& channel = *anim.mChannels[i];
        const auto* name = channel.mNodeName.C_Str();
        if (!channel.mNumRotationKeys || !UpperBodyBlend::includes(name, layer.mask)) continue;
        const auto found = m_Bone.find(name);
        if (found == m_Bone.end()) continue;

        auto& bone = found->second;
        m_poseRestore.emplace_back(&bone, bone.AnimationMatrix);
        aiVector3D scale, position;
        aiQuaternion base;
        bone.AnimationMatrix.Decompose(scale, base, position);
        const auto target = sampleRotation(channel.mRotationKeys, channel.mNumRotationKeys, tick);
        const auto rotation = UpperBodyBlend::rotation(base, target, channel.mRotationKeys[0].mValue, layer);
        bone.AnimationMatrix = aiMatrix4x4(scale, rotation, position);
        applied = true;
    }
    return applied;
}

void AnimationModel::refreshPose()
{
    if (!m_AiScene) return;
    uploadModifiedPose(m_poseModifier);
}

void AnimationModel::captureJoints(std::vector<JointPose>& joints) const
{
    if (!m_AiScene || !m_AiScene->mRootNode) { joints.clear(); return; }
    // Reuse strings and evaluate the hierarchy once, while local corrections are live.
    int count = 0;
    const auto visit = [&](auto&& self, const aiNode* node, int parent, const aiMatrix4x4& parentPose) -> void {
        const auto found = m_Bone.find(node->mName.C_Str());
        if (found == m_Bone.end()) return;
        const auto transform = parentPose * found->second.AnimationMatrix;
        if (count == static_cast<int>(joints.size())) joints.emplace_back();
        const int index = count++;
        auto& joint = joints[index];
        joint.name = found->first;
        joint.parent = parent;
        joint.x = transform.a4 * m_skeletonUnitScale;
        joint.y = transform.b4 * m_skeletonUnitScale;
        joint.z = transform.c4 * m_skeletonUnitScale;
        joint.weighted = found->second.isSkinBone;
        for (unsigned i = 0; i < node->mNumChildren; ++i)
            self(self, node->mChildren[i], index, transform);
    };
    visit(visit, m_AiScene->mRootNode, -1, aiMatrix4x4{});
    joints.resize(count);
}

bool AnimationModel::boneModelTransform(const char* name, aiMatrix4x4& transform) const
{
    if (!m_AiScene || !name) return false;
    const auto* node = m_AiScene->mRootNode->FindNode(name);
    if (!node) return false;
    aiMatrix4x4 unit;
    unit.a1 = unit.b2 = unit.c3 = m_skeletonUnitScale;
    transform = unit * poseMatrix(node);
    return true;
}

bool AnimationModel::rotateBoneModelSpace(const char* name, const aiMatrix4x4& rotation)
{
    if (!m_AiScene || !name) return false;
    const auto* node = m_AiScene->mRootNode->FindNode(name);
    const auto found = m_Bone.find(name);
    if (!node || found == m_Bone.end()) return false;
    auto& bone = found->second;
    if (std::none_of(m_poseRestore.begin(), m_poseRestore.end(), [&bone](const auto& value) { return value.first == &bone; }))
        m_poseRestore.emplace_back(&bone, bone.AnimationMatrix);
    const auto parent = poseMatrix(node->mParent);
    bone.AnimationMatrix = BonePoseRotation::apply(parent, bone.AnimationMatrix, rotation);
    return true;
}

// Retargeted transforms are local to the destination skeleton.
void AnimationModel::applyLocalPose(const std::vector<std::pair<std::string, aiMatrix4x4>>& pose,
    const std::function<void(AnimationModel&)>& modifier)
{
    if (!m_AiScene) return;
    m_correctiveWeight = 0;
    for (auto& entry : m_Bone) entry.second.AnimationMatrix = entry.second.BindMatrix;
    for (const auto& entry : pose)
    {
        const auto bone = m_Bone.find(entry.first);
        if (bone != m_Bone.end()) bone->second.AnimationMatrix = entry.second;
    }
    uploadModifiedPose(modifier);
}

// Preserve FK for transitions and prevent per-frame accumulation of secondary motion.
void AnimationModel::uploadModifiedPose(const std::function<void(AnimationModel&)>& modifier)
{
    m_poseRestore.clear();
    if (modifier) modifier(*this);
    uploadPose();
    for (const auto& original : m_poseRestore) original.first->AnimationMatrix = original.second;
    m_poseRestore.clear();
}

void AnimationModel::applyBindPose()
{
    if (!m_AiScene) return;
    m_correctiveWeight = 0;
    for (auto& entry : m_Bone) entry.second.AnimationMatrix = entry.second.BindMatrix;
    uploadPose();
}

namespace
{
    aiMatrix4x4 skinTransform(const DEFORM_VERTEX& vertex)
    {
        aiMatrix4x4 skin = vertex.Bones[0]->Matrix * vertex.BoneWeight[0];
        for (int b = 1; b < vertex.BoneNum; ++b)
            skin = skin + vertex.Bones[b]->Matrix * vertex.BoneWeight[b];
        return skin;
    }
}

// Capture only edited vertices, after the primary animation and before wind/sway.
void AnimationModel::captureMotionBase(const std::vector<unsigned char>& weights)
{
    m_motionAnchors.clear();
    if (!m_AiScene || weights.empty()) return;
    UpdateBoneMatrix(m_AiScene->mRootNode,aiMatrix4x4{});
    size_t index = 0;
    for (unsigned m = 0; m < m_AiScene->mNumMeshes; ++m)
        for (unsigned v = 0; v < m_DeformVertex[m].size(); ++v, ++index)
        {
            const auto& vertex = m_DeformVertex[m][v];
            if (index >= weights.size() || weights[index] >= 100 || !vertex.BoneNum) continue;
            m_motionAnchors.push_back({m,v,weights[index]*.01f,skinTransform(vertex)});
        }
}

void AnimationModel::fitSkirtLegs(SkirtCloth& cloth, aiVector3D& hips, aiVector3D& knees) const
{
    cloth.legs.clear();
    hips = knees = aiVector3D{};
    for (const char* side : {"J_Bip_L_","J_Bip_R_"})
    {
        const std::string prefix = side;
        aiMatrix4x4 upper, lower, foot;
        if (!boneModelTransform((prefix+"UpperLeg").c_str(),upper) ||
            !boneModelTransform((prefix+"LowerLeg").c_str(),lower) ||
            !boneModelTransform((prefix+"Foot").c_str(),foot)) continue;

        const aiVector3D hip(upper.a4,upper.b4,upper.c4);
        const aiVector3D knee(lower.a4,lower.b4,lower.c4);
        const aiVector3D ankle(foot.a4,foot.b4,foot.c4);
        cloth.legs.push_back({hip,knee,cloth.settings.thighRadius});
        cloth.legs.push_back({knee,ankle,cloth.settings.shinRadius});
        hips += hip;
        knees += knee;
    }
    hips *= .5f;
    knees *= .5f;
}

void AnimationModel::updateCloth(unsigned meshIndex)
{
    auto& vertices = m_DeformVertex[meshIndex];
    for (auto& point : m_cloth->points)
    {
        point.target = vertices[point.vertex].Position;
        point.originalNormal = vertices[point.vertex].Normal;
    }

    m_cloth->update(m_clothTime);

    for (const auto& point : m_cloth->points)
        vertices[point.vertex].Position = point.position;

    // Rebuild only the skirt normals. Preserve the original side of two-sided fabric.
    const auto& mesh = *m_AiScene->mMeshes[meshIndex];
    std::vector<aiVector3D> normals(vertices.size());
    for (unsigned i = 0; i < mesh.mNumFaces; ++i)
    {
        const auto& face = mesh.mFaces[i];
        if (face.mNumIndices != 3) continue;
        const auto* v = face.mIndices;
        const auto& a = vertices[v[0]].Position;
        const auto& b = vertices[v[1]].Position;
        const auto& c = vertices[v[2]].Position;
        const auto normal = (b-a) ^ (c-a);
        for (int j = 0; j < 3; ++j) normals[v[j]] += normal;
    }
    for (const auto& point : m_cloth->points)
    {
        auto& original = vertices[point.vertex].Normal;
        auto normal = normals[point.vertex];
        if (normal.SquareLength() < 1e-12f) continue;
        if (normal * original < 0) normal = -normal;
        original = normal.Normalize();
    }
}

void AnimationModel::uploadPose()
{
    PoseTimer timer(m_metrics);
    aiMatrix4x4 rootMatrix;
    UpdateBoneMatrix(m_AiScene->mRootNode, rootMatrix);
    timer.finish(&PoseMetrics::bones);
    size_t anchor = 0;
    for (unsigned int meshIndex = 0; meshIndex < m_AiScene->mNumMeshes; meshIndex++)
    {
        aiMesh* mesh = m_AiScene->mMeshes[meshIndex];
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(Renderer::GetDeviceContext()->Map(m_VertexBuffer[meshIndex], 0,
            D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        {
            timer.finish(&PoseMetrics::upload);
            continue;
        }
        timer.finish(&PoseMetrics::upload);
        if (m_metrics)
        {
            m_metrics->vertices += mesh->mNumVertices;
            m_metrics->bytes += mesh->mNumVertices * sizeof(VERTEX_3D);
        }

        // このメッシュで実際に変形するキーだけを頂点ループの前に集める。
        struct ActiveMorph
        {
            const aiAnimMesh* mesh;
            float weight;
        };

        ActiveMorph morphs[MorphTarget::maxExtraTargets * 2 + 2];
        std::size_t morphCount = 0;
        for (std::size_t i = 0; i < m_activeMorphLayerCount; ++i)
        {
            const auto& layer = m_morphLayers[i];
            if (layer.weight > 0.0f && !layer.name.empty() && layer.meshes[meshIndex])
                morphs[morphCount++] = { layer.meshes[meshIndex], layer.weight * (1.0f - m_expressionBlend) };
        }
        for (const auto& layer : m_expressionLayers)
            if (layer.weight > 0.0f && !layer.name.empty() && layer.meshes[meshIndex])
                morphs[morphCount++] = { layer.meshes[meshIndex], layer.weight };
        const auto* overlay = m_overlayMorph.weight > 0 && meshIndex < m_overlayMorph.meshes.size()
            ? m_overlayMorph.meshes[meshIndex] : nullptr;
        const auto* corrective = m_correctiveWeight > 0 && meshIndex == m_correctiveMesh
            && !m_correctiveOffsets.empty() ? m_correctiveOffsets.data() : nullptr;
        VERTEX_3D* vertex = static_cast<VERTEX_3D*>(mapped.pData);
        for (unsigned int v = 0; v < mesh->mNumVertices; v++)
        {
            DEFORM_VERTEX& deformVertex = m_DeformVertex[meshIndex][v];
            deformVertex.Position = mesh->mVertices[v];
            deformVertex.Normal = mesh->mNormals[v];

            // 表情はボーンで動かす前の頂点と法線に合成する。
            for (std::size_t i = 0; i < morphCount; ++i)
            {
                const aiAnimMesh* morph = morphs[i].mesh;
                const float weight = morphs[i].weight;
                deformVertex.Position += (morph->mVertices[v] - mesh->mVertices[v]) * weight;
                if (morph->mNormals)
                    deformVertex.Normal += (morph->mNormals[v] - mesh->mNormals[v]) * weight;
            }

            if (overlay && MorphOverlay::affects(mesh->mVertices[v], overlay->mVertices[v]))
            {
                deformVertex.Position = MorphOverlay::blend(mesh->mVertices[v], overlay->mVertices[v],
                    deformVertex.Position, m_overlayMorph.weight);
                if (overlay->mNormals)
                    deformVertex.Normal += (overlay->mNormals[v] - deformVertex.Normal) * m_overlayMorph.weight;
            }

            if (corrective)
                deformVertex.Position += corrective[v] * m_correctiveWeight;
        }
        timer.finish(&PoseMetrics::morph);

        while (anchor < m_motionAnchors.size() && m_motionAnchors[anchor].mesh < meshIndex) ++anchor;
        for (unsigned v = 0; v < mesh->mNumVertices; ++v)
        {
            auto& deformVertex = m_DeformVertex[meshIndex][v];
            if (deformVertex.BoneNum > 0)
            {
                auto skinMatrix = skinTransform(deformVertex);
                if (anchor < m_motionAnchors.size() && m_motionAnchors[anchor].mesh == meshIndex &&
                    m_motionAnchors[anchor].vertex == v)
                {
                    const auto& edit = m_motionAnchors[anchor++];
                    skinMatrix = edit.base * (1.f-edit.influence) + skinMatrix * edit.influence;
                }

                deformVertex.Position *= skinMatrix;
                skinMatrix.a4 = skinMatrix.b4 = skinMatrix.c4 = 0.0f;
                deformVertex.Normal *= skinMatrix;
            }
        }
        if (m_cloth && m_cloth->mesh == static_cast<int>(meshIndex))
            updateCloth(meshIndex);
        timer.finish(&PoseMetrics::skin);

        for (unsigned int v = 0; v < mesh->mNumVertices; ++v)
        {
            const auto& deformVertex = m_DeformVertex[meshIndex][v];
            vertex[v].Position = XMFLOAT3(deformVertex.Position.x, deformVertex.Position.y, deformVertex.Position.z);
            vertex[v].Normal = XMFLOAT3(deformVertex.Normal.x, deformVertex.Normal.y, deformVertex.Normal.z);
            vertex[v].TexCoord = mesh->HasTextureCoords(0)
                ? XMFLOAT2(mesh->mTextureCoords[0][v].x, mesh->mTextureCoords[0][v].y)
                : XMFLOAT2(0.0f, 0.0f);
            if (meshIndex < m_vertexTint.size() && v < m_vertexTint[meshIndex].size())
            {
                const auto& tint = m_vertexTint[meshIndex][v];
                vertex[v].Diffuse = XMFLOAT4(tint.x,tint.y,tint.z,1);
            }
            else vertex[v].Diffuse = XMFLOAT4(1,1,1,1);
        }
        Renderer::GetDeviceContext()->Unmap(m_VertexBuffer[meshIndex], 0);
        timer.finish(&PoseMetrics::upload);
    }
    m_cloth = nullptr;
    m_motionAnchors.clear();
}

void AnimationModel::UpdateBoneMatrix(aiNode* node, aiMatrix4x4 matrix)
	{
		BONE* bone = &m_Bone[node->mName.C_Str()];

		aiMatrix4x4 worldMatrix;
		worldMatrix = matrix * bone->AnimationMatrix;
		// Convert the FBX skeleton units before applying each mesh bone offset.
		aiMatrix4x4 unitMatrix;
		unitMatrix.a1 = m_skeletonUnitScale;
		unitMatrix.b2 = m_skeletonUnitScale;
		unitMatrix.c3 = m_skeletonUnitScale;
		bone->Matrix = unitMatrix * worldMatrix * bone->OffsetMatrix;
		for (unsigned int n = 0; n < node->mNumChildren; n++)
		{
			UpdateBoneMatrix(node->mChildren[n], worldMatrix);
		}
	}


namespace
{
    XMMATRIX directXMatrix(const aiMatrix4x4& m)
    {
        return XMMatrixSet(m.a1, m.b1, m.c1, m.d1, m.a2, m.b2, m.c2, m.d2,
            m.a3, m.b3, m.c3, m.d3, m.a4, m.b4, m.c4, m.d4);
    }
}

bool AnimationModel::fitBoneCapsule(const char* name, BoneCapsule& capsule) const
{
    if (!m_AiScene) return false;
    const auto bone = m_Bone.find(name);
    if (bone == m_Bone.end() || !bone->second.isSkinBone) return false;
    const auto* node = m_AiScene->mRootNode->FindNode(aiString(name));
    if (!node) return false;

    aiMatrix4x4 bind;
    for (auto* current = node; current; current = current->mParent)
        bind = m_Bone.at(current->mName.C_Str()).BindMatrix * bind;
    const XMMATRIX skin = directXMatrix(bind * bone->second.OffsetMatrix)
        * XMMatrixScaling(m_skeletonUnitScale, m_skeletonUnitScale, m_skeletonUnitScale);
    XMStoreFloat4x4(&capsule.inverseBindSkin, XMMatrixInverse(nullptr, skin));

    std::vector<float> coordinates[3];
    for (unsigned int m = 0; m < m_AiScene->mNumMeshes; ++m)
    {
        const auto* mesh = m_AiScene->mMeshes[m];
        for (unsigned int v = 0; v < mesh->mNumVertices; ++v)
        {
            const auto& vertex = m_DeformVertex[m][v];
            if (vertex.BoneNum == 0) continue;
            int dominant = 0;
            for (int b = 1; b < vertex.BoneNum; ++b)
                if (vertex.BoneWeight[b] > vertex.BoneWeight[dominant]) dominant = b;
            if (vertex.Bones[dominant]->Name != name) continue;
            const auto& position = mesh->mVertices[v];
            const auto point = XMVector3TransformCoord(XMVectorSet(position.x, position.y, position.z, 1), skin);
            for (int axis = 0; axis < 3; ++axis)
                coordinates[axis].push_back(XMVectorGetByIndex(point, axis));
        }
    }
    const auto count = coordinates[0].size();
    if (count < 4) return false;
    float center[3], half[3];
    int major = 0;
    for (int axis = 0; axis < 3; ++axis)
    {
        auto& values = coordinates[axis];
        std::sort(values.begin(), values.end());
        const auto trim = count / 20;
        const float low = values[trim], high = values[count - 1 - trim];
        center[axis] = (low + high) * 0.5f;
        half[axis] = (high - low) * 0.5f;
        if (half[axis] > half[major]) major = axis;
    }
    if (!std::isfinite(half[major]) || half[major] <= 0.001f) return false;
    float axes[3]{};
    axes[major] = 1.0f;
    capsule.bone = name;
    capsule.center = { center[0], center[1], center[2] };
    capsule.axis = { axes[0], axes[1], axes[2] };
    capsule.radius = std::max(0.015f, std::max(half[(major + 1) % 3], half[(major + 2) % 3]));
    capsule.halfLength = std::max(0.0f, half[major] - capsule.radius * 0.65f);
    return true;
}

XMMATRIX AnimationModel::capsulePose(const BoneCapsule& capsule) const
{
    return XMLoadFloat4x4(&capsule.inverseBindSkin) * directXMatrix(m_Bone.at(capsule.bone).Matrix);
}
bool AnimationModel::loadEmbeddedClip(const char* name)
{
    if (!m_AiScene || m_AiScene->mNumAnimations == 0) return false;
    return LoadAnimation(m_ModelPath.c_str(), name);
}

std::vector<std::string> AnimationModel::dominantSkinBones(size_t limit) const
{
    if (!m_AiScene || !m_DeformVertex) return {};
    std::unordered_map<std::string, size_t> weights;
    for (unsigned int m = 0; m < m_AiScene->mNumMeshes; ++m)
    {
        for (const auto& vertex : m_DeformVertex[m])
        {
            if (vertex.BoneNum == 0) continue;
            int dominant = 0;
            for (int b = 1; b < vertex.BoneNum; ++b)
                if (vertex.BoneWeight[b] > vertex.BoneWeight[dominant]) dominant = b;
            ++weights[vertex.Bones[dominant]->Name];
        }
    }
    std::vector<std::pair<std::string, size_t>> ranked(weights.begin(), weights.end());
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b)
    {
        return a.second == b.second ? a.first < b.first : a.second > b.second;
    });
    std::vector<std::string> names;
    for (const auto& bone : ranked)
    {
        if (names.size() == limit || bone.second < 4) break;
        names.push_back(bone.first);
    }
    return names;
}