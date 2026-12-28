#include "animation/SkirtCloth.h"
#include <assimp/cimport.h>
#include <assimp/postprocess.h>
#include <cassert>
#include <cmath>
#include <cstdio>

int main()
{
    SkirtCloth::Timing timer;
    timer.record(3,2);
    timer.record(1,1);
    assert(timer.average == 2 && timer.peak == 3 && timer.steps == 1);
    for (int i=0; i<119; ++i) timer.record(1,1);
    assert(timer.count == 120 && timer.average == 1 && timer.peak == 1);

    SkirtCloth cloth;
    cloth.seat = {0,.45f,0};
    cloth.forward = {0,0,1};
    cloth.sitting = true;
    assert(cloth.aboveSeat({0,.4f,.2f}));
    assert(!cloth.aboveSeat({0,.4f,.4f}));

    SkirtCloth::Capsule leg{{0,.5f,0},{0,.5f,.3f},.08f};
    aiVector3D p(0,.52f,.1f);
    assert(cloth.pushOut(p,leg));
    assert(std::abs(p.y-.58f) < .00001f);
    p = leg.start;
    assert(cloth.pushOut(p,leg) && std::isfinite(p.x));

    // 斜めの座面。奥に1m進むと10cm高くなる。
    SkirtCloth::Panel panel{{1,.4f,0},{0,.1f,1},{-2,0,0}};
    float height = 0;
    assert(panel.heightAt({0,0,.5f},height));
    assert(std::abs(height-.45f) < .00001f);
    assert(!panel.heightAt({2,0,.5f},height));
    assert(!panel.heightAt({0,0,-.1f},height));
    assert(!SkirtCloth::Panel{}.heightAt({0,0,0},height));
    cloth.panels.push_back(panel);
    assert(cloth.seatLevel({0,0,.5f},height));
    cloth.sitting = false;
    assert(!cloth.seatLevel({0,0,.5f},height));
    cloth.sitting = true;
    cloth.panels.clear();

    const aiScene* scene = aiImportFile("asset/model/Player_Movement/heroine.fbx",
        aiProcessPreset_TargetRealtime_MaxQuality | aiProcess_ConvertToLeftHanded);
    assert(scene);
    cloth.bind(*scene);
    assert(cloth.mesh >= 0 && !cloth.edges.empty());
    const aiMesh* mesh = scene->mMeshes[cloth.mesh];
    std::vector<unsigned char> weights(mesh->mNumVertices,100);
    cloth.autoWeight(weights,0);
    const auto original = weights;
    cloth.smooth(weights,0);
    int pins = 0;
    for (auto& point : cloth.points)
    {
        if (!original[point.vertex])
        {
            ++pins;
            assert(!weights[point.vertex]);
        }
        point.weight = weights[point.vertex]*.01f;
        point.target = mesh->mVertices[point.vertex];
    }
    assert(pins > 0 && pins < int(cloth.points.size()));
    aiReleaseImport(scene);

    cloth.settings.wind = 3;
    cloth.settings.gravity = 4;
    for (int frame = 0; frame < 120; ++frame) cloth.update(1.f/60);
    assert(cloth.timing.count == 120 && cloth.timing.steps == 1);
    assert(cloth.timing.current >= 0 && cloth.timing.peak >= cloth.timing.average);
    const auto at60 = cloth.points;
    cloth.reset();
    assert(cloth.timing.count == 0);
    for (int frame = 0; frame < 60; ++frame) cloth.update(1.f/30);
    for (size_t i = 0; i < at60.size(); ++i)
    {
        const auto& point = cloth.points[i];
        assert((point.position-at60[i].position).Length() < .0001f);
        if (point.weight == 0) assert(point.position == point.target);
    }

    cloth.sitting = true;
    cloth.seat = {0,0,0};
    cloth.forward = {0,0,1};
    cloth.reset();
    cloth.update(1.f/60);
    for (const auto& point : cloth.points)
        if (point.weight > 0 && cloth.aboveSeat(point.position)) assert(point.position.y >= 0);
    // Compare the same animated targets before and after the seat constraint.
    cloth.panels = {{{-1,.4f,-1},{0,.04f,2},{2,0,0}}};
    for (auto& p : cloth.points) p.target = {p.target.x,.40f,p.target.z};
    const auto input = cloth.points;
    cloth.reset();
    for (int i = 0; i < 150; ++i) cloth.update(1.f/60);
    int below = 0, corrected = 0;
    for (size_t i = 0; i < cloth.points.size(); ++i)
    {
        const auto& p = cloth.points[i];
        assert(p.target == input[i].target);
        if (!p.weight) continue;
        float level;
        if (cloth.seatLevel(p.target,level) && p.target.y < level-.001f) ++below;
        if (cloth.seatLevel(p.position,level) && p.position.y < level-.001f) ++corrected;
    }
    assert(below > 0 && corrected == 0);
    printf("Synthetic seat, movable points: %d -> %d. CPU over %d updates: mean %.4f ms, max %.4f ms.\n",
        below,corrected,cloth.timing.count,cloth.timing.average,cloth.timing.peak);
    printf("Skirt: %d points, %d edges, %d pins. Tests passed.\n",
        int(cloth.points.size()),int(cloth.edges.size()),pins);
}
