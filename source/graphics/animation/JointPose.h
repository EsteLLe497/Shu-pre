#pragma once
#include <string>

// Parent indices refer to earlier entries in the same model-space snapshot.
struct JointPose
{
    std::string name;
    int parent = -1;
    float x = 0, y = 0, z = 0;
    bool weighted = false;
};
