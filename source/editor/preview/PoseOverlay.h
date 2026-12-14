#pragma once
#include "graphics/animation/JointPose.h"
#include <DirectXMath.h>
#include <vector>

class PoseOverlay
{
public:
    bool bones = false;
    bool ghost = false;
    bool meshAvailable = true;
    bool detailed = false;
    bool weightedOnly = false;
    float opacity = 0.35f;
    std::vector<JointPose> before, after;
    int selected = -1;

    void reset();
    void controls();
    bool draw(DirectX::FXMMATRIX transform, DirectX::XMFLOAT4 viewport, bool interactive,
        const std::vector<bool>& highlighted);

private:
    struct Point { float x, y, z; bool visible; };
    std::vector<Point> points, reference;
    std::vector<int> parents;
};
