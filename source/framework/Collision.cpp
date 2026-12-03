#include "framework/Collision.h"
#include <algorithm>
#include <cmath>
#include <utility>

static float Clamp(float value, float minValue, float maxValue)
{
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

bool Collision::SphereVsSphere(
    const Vector3& centerA,
    float radiusA,
    const Vector3& centerB,
    float radiusB)
{
    Vector3 dir = centerB - centerA;
    float radius = radiusA + radiusB;

    return VectorMag(dir) < radius;
}

bool Collision::SphereVsAABB(
    const Vector3& sphereCenter,
    float sphereRadius,
    const Vector3& boxCenter,
    const Vector3& boxHalfSize)
{
    Vector3 closest(
        Clamp(sphereCenter.x, boxCenter.x - boxHalfSize.x, boxCenter.x + boxHalfSize.x),
        Clamp(sphereCenter.y, boxCenter.y - boxHalfSize.y, boxCenter.y + boxHalfSize.y),
        Clamp(sphereCenter.z, boxCenter.z - boxHalfSize.z, boxCenter.z + boxHalfSize.z)
    );

    Vector3 dir = sphereCenter - closest;

    return VectorMag(dir) < sphereRadius;
}

using namespace DirectX;

void MeshCollider::build(std::vector<Triangle> triangles)
{
    triangles.erase(std::remove_if(triangles.begin(), triangles.end(), [](const Triangle& face)
    {
        const auto a = XMLoadFloat3(&face.points[0]);
        const auto b = XMLoadFloat3(&face.points[1]);
        const auto c = XMLoadFloat3(&face.points[2]);
        const float area = XMVectorGetX(XMVector3LengthSq(XMVector3Cross(b - a, c - a)));
        return !std::isfinite(area) || area <= 1.0e-24f;
    }), triangles.end());
    m_triangles = std::move(triangles);
    m_nodes.clear();
    if (!m_triangles.empty()) split(0, m_triangles.size());
}

void MeshCollider::split(size_t first, size_t count)
{
    XMVECTOR low = XMLoadFloat3(&m_triangles[first].points[0]), high = low;
    for (size_t i = first; i < first + count; ++i)
        for (const auto& p : m_triangles[i].points)
        {
            const auto point = XMLoadFloat3(&p);
            low = XMVectorMin(low, point);
            high = XMVectorMax(high, point);
        }
    const size_t index = m_nodes.size();
    m_nodes.push_back({ {}, first, count, 0 });
    BoundingBox::CreateFromPoints(m_nodes.back().box, low, high);
    if (count <= 8) return;

    const auto& size = m_nodes[index].box.Extents;
    const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
    const auto coordinate = [axis](const Triangle& t)
    {
        float sum = 0.0f;
        for (const auto& p : t.points) sum += axis == 0 ? p.x : axis == 1 ? p.y : p.z;
        return sum;
    };
    const size_t middle = first + count / 2;
    std::nth_element(m_triangles.begin() + first, m_triangles.begin() + middle,
        m_triangles.begin() + first + count, [&](const Triangle& a, const Triangle& b)
        {
            return coordinate(a) < coordinate(b);
        });
    m_nodes[index].count = 0;
    split(first, middle - first);
    m_nodes[index].right = m_nodes.size();
    split(middle, first + count - middle);
}

template<class Test, class Visit>
bool MeshCollider::visit(size_t index, const Test& test, const Visit& triangle) const
{
    const auto& node = m_nodes[index];
    if (!test(node.box)) return false;
    if (!node.count) return visit(index + 1, test, triangle) || visit(node.right, test, triangle);
    for (size_t i = node.first; i < node.first + node.count; ++i)
        if (triangle(m_triangles[i])) return true;
    return false;
}

bool MeshCollider::intersects(const BoundingSphere& sphere, FXMMATRIX world) const
{
    if (m_nodes.empty()) return false;
    BoundingBox worldBounds;
    m_nodes.front().box.Transform(worldBounds, world);
    if (!worldBounds.Intersects(sphere)) return false;
    const auto inverse = XMMatrixInverse(nullptr, world);
    BoundingBox localQuery;
    XMStoreFloat3(&localQuery.Center, XMVector3TransformCoord(XMLoadFloat3(&sphere.Center), inverse));
    // An inverse-scaled sphere is an ellipsoid. Use its bounding box for the tree
    // and test the original sphere against world-space faces for exact contacts.
    const auto squared = inverse.r[0] * inverse.r[0] + inverse.r[1] * inverse.r[1] + inverse.r[2] * inverse.r[2];
    XMStoreFloat3(&localQuery.Extents, XMVectorSqrt(squared) * sphere.Radius);
    return visit(0, [&](const BoundingBox& box) { return box.Intersects(localQuery); }, [&](const Triangle& face)
    {
        return sphere.Intersects(XMVector3TransformCoord(XMLoadFloat3(&face.points[0]), world),
            XMVector3TransformCoord(XMLoadFloat3(&face.points[1]), world),
            XMVector3TransformCoord(XMLoadFloat3(&face.points[2]), world));
    });
}

bool MeshCollider::raycast(FXMMATRIX world, FXMVECTOR origin, FXMVECTOR direction, float& distance,
    float minimumUp) const
{
    if (m_nodes.empty()) return false;
    BoundingBox worldBounds;
    m_nodes.front().box.Transform(worldBounds, world);
    float boundHit;
    if (!worldBounds.Intersects(origin, direction, boundHit) || boundHit > distance) return false;

    const auto inverse = XMMatrixInverse(nullptr, world);
    const auto localOrigin = XMVector3TransformCoord(origin, inverse);
    const auto localVector = XMVector3TransformNormal(direction, inverse);
    const float localScale = XMVectorGetX(XMVector3Length(localVector));
    if (!(localScale > 0.0f)) return false;
    const auto localDirection = localVector / localScale;
    float nearest = distance * localScale;
    bool found = false;
    visit(0, [&](const BoundingBox& box)
    {
        float hit;
        return box.Intersects(localOrigin, localDirection, hit) && hit <= nearest;
    }, [&](const Triangle& face)
    {
        const auto a = XMLoadFloat3(&face.points[0]), b = XMLoadFloat3(&face.points[1]), c = XMLoadFloat3(&face.points[2]);
        float hit;
        if (!TriangleTests::Intersects(localOrigin, localDirection, a, b, c, hit) || hit > nearest)
            return false;
        if (minimumUp > 0.0f)
        {
            const auto normal = XMVector3Cross(XMVector3TransformNormal(b - a, world),
                XMVector3TransformNormal(c - a, world));
            if (std::abs(XMVectorGetY(normal)) < minimumUp * XMVectorGetX(XMVector3Length(normal)))
                return false;
        }
        nearest = hit;
        found = true;
        return false;
    });
    if (found) distance = nearest / localScale;
    return found;
}
