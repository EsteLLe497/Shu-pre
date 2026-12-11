// =========================================================
// ファイルの情報[TitleLandscapeLayout.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "framework/Vector3.h"
#include <vector>

namespace TitleLandscapeLayout
{
    constexpr float loopLength = 512.0f;
    constexpr float groundHeight = -0.55f;
    enum class ModelKind { rice, grass, tree, oak, bamboo, houseLight, houseDark, shed, crates, pole, fence, mountain, count };

    struct Placement
    {
        ModelKind kind;
        Vector3 position;
        float size;
        float yaw;
    };

    const char* modelPath(ModelKind kind);
    std::vector<Placement> makePlacements();
    double advanceTravel(double travel, float speed, float seconds);
}
