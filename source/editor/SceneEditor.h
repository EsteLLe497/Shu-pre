#pragma once

#include <DirectXMath.h>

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
    void drawVegetation(const Vector3& eye);
    enum class ShadowCasters { all, fixed, moving, baked, dynamic };
    bool hasDynamicShadowCasters();
    void drawShadowCasters(ShadowCasters casters = ShadowCasters::all);
    void drawWildlife(const Vector3& eye, float dt);
    void drawWater(const Vector3& eye, DirectX::FXMMATRIX viewProjection, float dt);
    bool cameraMatrices(Vector3& eye, DirectX::XMMATRIX& view, DirectX::XMMATRIX& projection);
    void updatePhysics(float dt);
    bool isShrineFootstepArea(const Vector3& position);
    bool isShrineStoneUnderfoot(const Vector3& position);
    void resolvePlayerCollision(const Vector3& previous, Vector3& position, Vector3& velocity, bool& grounded);
    bool blocksEnemy(const Vector3& position, float radius, const GameObject* exclude = nullptr);
    void draw();
}
