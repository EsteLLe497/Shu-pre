#pragma once

#include <DirectXMath.h>
#include <vector>

class MeshField;
class Player;
class Vector3;
class GameObject;

namespace SceneEditor
{
    void useRuralMap();
    void init(Player& player, MeshField& terrain);
    void shutdown();
    bool isAvailable();
    bool isOpen();
    bool isPlaying();
    void toggle();
    void close();
    void processPlayMode();
    void drawPlayMode();
    bool tryOpenBenchRest();
    bool isBenchRestOpen();
    void closeBenchRest();
    void drawVegetation(const Vector3& eye);
    void bindStreetLights(float sunHeight, const Vector3& eye);
    void unbindStreetLights();
    enum class ShadowCasters { all, fixed, moving, baked, dynamic };
    bool hasDynamicShadowCasters();
    void drawShadowCasters(ShadowCasters casters = ShadowCasters::all);
    void drawWildlife(const Vector3& eye, float dt, bool flyingInsects);
    void prepareWater();
    bool rainImpactSurface(float x, float z, float& height, bool& onWater);
    void rainDripAnchors(const Vector3& eye, std::vector<DirectX::XMFLOAT4>& anchors);
    void drawWater(const Vector3& eye, DirectX::FXMMATRIX viewProjection, float dt, bool wetGround);
    bool cameraMatrices(Vector3& eye, DirectX::XMMATRIX& view, DirectX::XMMATRIX& projection);
    void updatePhysics(float dt);
    bool isShrineFootstepArea(const Vector3& position);
    bool isShrineStoneUnderfoot(const Vector3& position);
    float walkablePropHeight(const Vector3& feet, float stepFrom, float probeRadius);
    void resolvePlayerCollision(const Vector3& previous, Vector3& position, Vector3& velocity,
        bool wasGrounded, bool& grounded);
    bool blocksEnemy(const Vector3& position, float radius, const GameObject* exclude = nullptr);
    void draw();
}
