#include "animation/SkirtCloth.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <string>

namespace
{
    constexpr float dt = 1.f / 60.f;
}

bool SkirtCloth::Settings::valid() const
{
    return gravity >= 0 && gravity <= 12 && wind >= -12 && wind <= 12 &&
        damping >= 0 && damping <= 1 && softness >= 0 && softness <= 1 &&
        thighRadius >= .03f && thighRadius <= .16f && shinRadius >= .02f && shinRadius <= .12f &&
        seatHeight >= -.20f && seatHeight <= .05f && seatDepth >= .10f && seatDepth <= .50f;
}

// 上着と同じメッシュでも、スカートのボーンが動かす頂点だけを使う。
void SkirtCloth::bind(const aiScene& scene)
{
    *this = SkirtCloth{};
    for (unsigned m = 0; m < scene.mNumMeshes; ++m)
    {
        const aiMesh& cloth = *scene.mMeshes[m];
        std::vector<float> blend(cloth.mNumVertices,0);
        for (unsigned i = 0; i < cloth.mNumBones; ++i)
        {
            const aiBone& bone = *cloth.mBones[i];
            const std::string name = bone.mName.C_Str();
            if (name.find("_Skirt") == std::string::npos) continue;

            const bool tip = name.find("2_01") != std::string::npos;
            for (unsigned j = 0; j < bone.mNumWeights; ++j)
            {
                const auto& w = bone.mWeights[j];
                blend[w.mVertexId] += w.mWeight * (tip ? 1.f : .4f);
            }
        }

        std::vector<int> index(cloth.mNumVertices,-1);
        for (unsigned v = 0; v < cloth.mNumVertices; ++v)
        {
            if (blend[v] <= 0) continue;
            index[v] = static_cast<int>(points.size());
            points.push_back({v});
            defaultWeight.push_back(std::clamp((blend[v]-.08f)/.85f,0.f,1.f));
        }
        if (points.empty()) continue;

        mesh = static_cast<int>(m);
        // 三角形の辺を一度だけ登録する。境界に接する頂点を腰に固定する。
        std::vector<std::vector<int>> neighbors(points.size());
        for (unsigned i = 0; i < cloth.mNumFaces; ++i)
        {
            const auto& face = cloth.mFaces[i];
            if (face.mNumIndices != 3) continue;
            for (int j = 0; j < 3; ++j)
            {
                int a = index[face.mIndices[j]];
                int b = index[face.mIndices[(j+1)%3]];
                if (a > b) std::swap(a,b);
                if (b < 0) continue;
                if (a < 0) { defaultWeight[b] = 0; continue; }
                auto& list = neighbors[a];
                if (std::find(list.begin(),list.end(),b) != list.end()) continue;
                list.push_back(b);
                edges.push_back({a,b});
            }
        }
        previous.resize(points.size());
        return;
    }
}

void SkirtCloth::autoWeight(std::vector<unsigned char>& weights, unsigned offset) const
{
    for (size_t i = 0; i < points.size(); ++i)
        weights[offset+points[i].vertex] = static_cast<unsigned char>(std::round(defaultWeight[i]*100));
}

void SkirtCloth::smooth(std::vector<unsigned char>& weights, unsigned offset) const
{
    // 更新中の値を読み直すと、塗る順番で結果が変わる。先に全て足す。
    std::vector<int> sum(points.size(),0);
    std::vector<int> count(points.size(),0);
    for (const auto& edge : edges)
    {
        sum[edge.a] += weights[offset+points[edge.b].vertex];
        sum[edge.b] += weights[offset+points[edge.a].vertex];
        ++count[edge.a];
        ++count[edge.b];
    }
    for (size_t i = 0; i < points.size(); ++i)
    {
        auto& w = weights[offset+points[i].vertex];
        if (w == 0 || count[i] == 0) continue;
        w = static_cast<unsigned char>((w + sum[i]/count[i])/2);
    }
}

void SkirtCloth::reset()
{
    ready = false;
    remaining = 0;
    contacts = 0;
    timing = {};
}

void SkirtCloth::Timing::record(float milliseconds, int stepCount)
{
    current = milliseconds;
    steps = stepCount;
    samples[next] = current;
    next = (next + 1) % capacity;
    if (count < capacity) ++count;

    float sum = 0;
    peak = 0;
    for (int i = 0; i < count; ++i)
    {
        sum += samples[i];
        peak = std::max(peak, samples[i]);
    }
    average = sum / count;
}

void SkirtCloth::update(float seconds)
{
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    int steps = 0;
    // モーションの切り替えやシークで前の姿勢から飛ばないようにする。
    for (const auto& p : points)
        if ((p.target-p.position).SquareLength() > .25f) ready = false;

    if (!ready)
    {
        for (auto& p : points)
        {
            p.position = p.target;
            p.velocity = {};
        }
        remaining = dt;
        ready = true;
    }

    // 座るポーズの補正を維持するため、今の姿勢の辺の長さを基準にする。
    for (auto& e : edges)
        e.length = (points[e.b].target-points[e.a].target).Length();

    // 描画が60fpsを超える場合でも固定点は常に腰を追う。
    for (auto& p : points)
        if (p.weight == 0) p.position = p.target;

    remaining += std::clamp(seconds,0.f,.1f);
    while (remaining >= dt)
    {
        step();
        ++steps;
        remaining -= dt;
    }
    const std::chrono::duration<float, std::milli> elapsed = Clock::now() - start;
    timing.record(elapsed.count(), steps);
}

// XPBDの距離拘束。伸びすぎた辺は縮め、縮みすぎた辺は伸ばす。
void SkirtCloth::fixLength(Edge& edge)
{
    auto& a = points[edge.a];
    auto& b = points[edge.b];
    const auto delta = b.position-a.position;
    const float distance = delta.Length();
    if (distance < .00001f || a.weight+b.weight == 0) return;

    const float alpha = settings.softness * .0001f / (dt*dt);
    const float error = distance-edge.length;
    const float change = (-error-alpha*edge.lambda)/(a.weight+b.weight+alpha);
    edge.lambda += change;
    const auto correction = delta * (change/distance);
    a.position -= correction * a.weight;
    b.position += correction * b.weight;
}

// 脚の中心線上で最も近い点を求め、半径より内側にあれば表面まで戻す。
bool SkirtCloth::pushOut(aiVector3D& position, const Capsule& leg)
{
    const auto axis = leg.end-leg.start;
    const float length2 = axis.SquareLength();
    float t = 0;
    if (length2 > .000001f)
        t = std::clamp(((position-leg.start)*axis)/length2,0.f,1.f);
    const auto center = leg.start + axis*t;
    const auto delta = position-center;
    const float distance = delta.Length();
    if (distance >= leg.radius) return false;
    const auto direction = distance > .00001f ? delta/distance : aiVector3D(1,0,0);
    position = center + direction*leg.radius;
    return true;
}

// 真上から見て、点が面の奥行きと幅の何割の位置にあるか求める。
bool SkirtCloth::Panel::heightAt(const aiVector3D& point, float& height) const
{
    const auto offset = point - corner;
    const float area = depth.x * width.z - depth.z * width.x;
    if (std::abs(area) < .000001f) return false;

    const float u = (offset.x * width.z - offset.z * width.x) / area;
    const float v = (depth.x * offset.z - depth.z * offset.x) / area;
    if (u < -.00001f || u > 1.00001f || v < -.00001f || v > 1.00001f) return false;

    height = corner.y + u * depth.y + v * width.y;
    return true;
}

bool SkirtCloth::seatLevel(const aiVector3D& position, float& height) const
{
    if (!sitting) return false;
    if (panels.empty())
    {
        height = seat.y;
        return aboveSeat(position);
    }
    for (const auto& panel : panels)
        if (panel.heightAt(position,height)) return true;
    return false;
}

bool SkirtCloth::aboveSeat(const aiVector3D& position) const
{
    const auto offset = position-seat;
    const float depth = offset*forward;
    const float side = offset.x*forward.z - offset.z*forward.x;
    return sitting && depth >= -.22f && depth <= settings.seatDepth && std::abs(side) <= .42f;
}

void SkirtCloth::collide(Point& p)
{
    if (p.weight == 0) return;
    for (const auto& leg : legs)
        pushOut(p.position,leg);

    // 座面の手前にはみ出した裾は、そのまま下に垂らす。
    float height;
    if (seatLevel(p.position,height) && p.position.y < height)
        p.position.y = height;
}

void SkirtCloth::step()
{
    for (size_t i = 0; i < points.size(); ++i)
    {
        auto& p = points[i];
        previous[i] = p.position;
        if (p.weight == 0)
        {
            p.position = p.target;
            continue;
        }
        const aiVector3D force(settings.wind,-settings.gravity,0);
        const auto spring = (p.target-p.position)*100.f;
        p.velocity += (force*p.weight+spring)*dt;
        p.velocity *= 1.f-settings.damping;
        p.position += p.velocity*dt;
    }

    for (auto& e : edges) e.lambda = 0;
    for (int pass = 0; pass < 6; ++pass)
    {
        for (auto& e : edges) fixLength(e);
        for (auto& p : points)
        {
            // 動き過ぎを制限してから衝突を解決。最後に座面の下へ戻さない。
            const auto delta = p.position-p.target;
            const float limit = .09f*p.weight;
            const float distance = delta.Length();
            if (distance > limit)
                p.position = p.target + delta*(limit/distance);
            collide(p);
        }
    }

    contacts = 0;
    for (size_t i = 0; i < points.size(); ++i)
    {
        auto& p = points[i];
        p.velocity = (p.position-previous[i])/dt;
        if (p.weight == 0) p.velocity = {};
        float height;
        if (seatLevel(p.position,height) && std::abs(p.position.y-height) < .001f) ++contacts;
    }
}
