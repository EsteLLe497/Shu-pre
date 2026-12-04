#pragma once

namespace LoadingScreen
{
    void init();
    void shutdown();
    float arrivalDuration();
    void draw(float travelSeconds, float arrivalSeconds);
}
