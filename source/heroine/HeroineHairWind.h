#pragma once
#include <array>
#include <string>

class AnimationModel;

struct HeroineHairWindSettings
{
    bool enabled = true;
    bool paused = false;
    float strength = 18.0f;
    float direction = 0.0f;
    float frequency = 0.75f;
    float gust = 0.65f;
    float tipMotion = 0.75f;
    float tipDelay = 0.24f;

    bool valid() const;
};

class HeroineHairWind
{
public:
    HeroineHairWindSettings settings{ false };
    void setDirectionReference(float degrees) { directionReference = degrees; }
    void bind(const AnimationModel& model);
    void update(float seconds);
    void apply(AnimationModel& model) const;
    unsigned int boneCount() const { return available; }

private:
    struct Strand
    {
        std::array<std::string, 4> bones;
        unsigned int count = 0;
    };
    std::array<Strand, 12> strands;
    unsigned int available = 0;
    double cycles = 0.0;
    float strength = 0.0f;
    float directionReference = 0.0f;
};
