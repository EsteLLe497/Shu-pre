#pragma once
#include "framework/Vector3.h"
#include <DirectXCollision.h>
#include <vector>

class Collision
{
public:
    static bool SphereVsSphere(
        const Vector3& centerA,
        float radiusA,
        const Vector3& centerB,
        float radiusB);

    static bool SphereVsAABB(
        const Vector3& sphereCenter,
        float sphereRadius,
        const Vector3& boxCenter,
        const Vector3& boxHalfSize);
};

class MeshCollider
{
public:
    struct Triangle { DirectX::XMFLOAT3 points[3]; };

    void build(std::vector<Triangle> triangles);
    const std::vector<Triangle>& triangles() const { return m_triangles; }
    bool intersects(const DirectX::BoundingSphere& sphere, DirectX::FXMMATRIX world) const;
    // The direction is a world-space unit vector. Distance limits the ray and receives the nearest hit.
    bool raycast(DirectX::FXMMATRIX world, DirectX::FXMVECTOR origin, DirectX::FXMVECTOR direction,
        float& distance, float minimumUp = 0.0f) const;

private:
    struct Node
    {
        DirectX::BoundingBox box;
        size_t first, count, right;
    };
    void split(size_t first, size_t count);
    template<class Test, class Visit>
    bool visit(size_t index, const Test& test, const Visit& triangle) const;

    std::vector<Triangle> m_triangles;
    std::vector<Node> m_nodes;
};
