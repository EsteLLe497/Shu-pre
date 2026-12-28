#pragma once
#include <assimp/scene.h>
#include <vector>

// 長さはメートル、時間は秒。座標はキャラクター基準。
class SkirtCloth
{
public:
    struct Settings
    {
        bool enabled = false;
        float gravity = 4;
        float wind = 0;
        float damping = .15f;
        float softness = .2f;
        float thighRadius = .083f;
        float shinRadius = .055f;
        float seatHeight = -.08f;
        float seatDepth = .30f;
        bool valid() const;
    } settings;

    struct Point
    {
        unsigned vertex;
        aiVector3D target, position, velocity;
        float weight = 1;
        aiVector3D originalNormal;
    };
    struct Edge
    {
        int a, b;
        float length = 0;
        float lambda = 0;
    };
    struct Capsule
    {
        aiVector3D start, end;
        float radius;
    };

    // 座面の角と、そこから奥・横に伸びる2本の辺。
    struct Panel
    {
        aiVector3D corner, depth, width;
        bool heightAt(const aiVector3D& point, float& height) const;
    };
    std::vector<Panel> panels;
    bool seatLevel(const aiVector3D& position, float& height) const;

    int mesh = -1;
    std::vector<Point> points;
    std::vector<Edge> edges;
    std::vector<Capsule> legs;
    aiVector3D seat, forward;
    bool sitting = false;
    int contacts = 0;

    // 直近120回の布更新。描画時間を含めない。
    struct Timing
    {
        static constexpr int capacity = 120;
        float samples[capacity]{};
        int count = 0, next = 0, steps = 0;
        float current = 0, average = 0, peak = 0;
        void record(float milliseconds, int stepCount);
    } timing;

    void bind(const aiScene& scene);
    void autoWeight(std::vector<unsigned char>& weights, unsigned offset) const;
    void smooth(std::vector<unsigned char>& weights, unsigned offset) const;
    void reset();
    void update(float seconds);

    static bool pushOut(aiVector3D& position, const Capsule& leg);
    bool aboveSeat(const aiVector3D& position) const;

private:
    std::vector<float> defaultWeight;
    std::vector<aiVector3D> previous;
    float remaining = 0;
    bool ready = false;
    void step();
    void fixLength(Edge& edge);
    void collide(Point& point);
};
