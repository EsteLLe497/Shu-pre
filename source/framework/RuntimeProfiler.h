#pragma once

class GameObject;
struct PoseMetrics;

namespace RuntimeProfiler
{
    enum class Pass
    {
        setup, shadow, world, train, heroine, terrain, scenery, sky,
        vegetation, wildlife, batch, birds, transparent, water, atmosphere,
        shafts, occlusion, bloom, post, ui, count
    };

    void init();
    void shutdown();
    void beginUpdate(float seconds);
    PoseMetrics* beginHeroine();
    void endHeroine();
    void beginDraw();
    void beginPass(Pass pass);
    void beginObject(GameObject* object);
    void overlay();
    void endDraw();
    void noteOcclusion();
    bool omitPass(Pass pass);
    void endPresent();
}
