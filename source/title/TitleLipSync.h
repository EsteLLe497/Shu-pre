#pragma once
#include <array>
#include <iosfwd>
#include <cstddef>
#include <vector>

using TitleMouthPose = std::array<float, 5>;

class TitleLipSync
{
public:
    enum Shape { automatic = -1, closed, a, i, u, e, o };
    static constexpr float framesPerSecond = 100.0f;
    bool readFrames(std::istream& input, float seconds);
    void writeFrames(std::ostream& output) const;
    void analyze(const std::vector<unsigned char>& pcm, unsigned int rate);
    TitleMouthPose sample(float seconds, float strength) const;
    const std::vector<float>& envelope() const { return levels; }
    const std::vector<int>& automaticShapes() const { return shapes; }
    std::vector<int> overrides;
    float duration = 0;

private:
    std::vector<float> levels;
    std::vector<int> shapes;
};
