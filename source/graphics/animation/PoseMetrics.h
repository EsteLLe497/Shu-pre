#pragma once

// CPU wall time in milliseconds. Buffer writes include vertex formatting.
struct PoseMetrics
{
    float bones = 0;
    float morph = 0;
    float skin = 0;
    float upload = 0;
    unsigned vertices = 0;
    unsigned bytes = 0;
};
