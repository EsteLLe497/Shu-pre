#pragma once
#include <array>
#include <string>
class AnimationModel;

// Authored sitting correction, not cloth simulation. Shared by preview and game.
class HeroineSkirt
{
public:
    struct Settings
    {
        bool enabled = true;
        std::array<float, 3> upper{ 65, 35, 0 }; // Front, side, back. Degrees toward the front.
        std::array<float, 3> lower{ -25, -15, 0 };
        float strength = 1;
        bool valid() const;
    } settings;
    void bind(AnimationModel& model, const std::string& modelPath);
    void apply(AnimationModel& model, float seatedWeight) const;
    bool load();
    bool save();
    void changed() { ++m_revision; }
    unsigned int revision() const { return m_revision; }
    unsigned int available() const { return m_available; }
    bool hasCorrectiveMorph() const { return m_correctiveMorph; }
    const std::string& status() const { return m_status; }
    const std::string& path() const { return m_path; }
private:
    unsigned int m_revision = 0, m_available = 0;
    bool m_correctiveMorph = false;
    std::string m_path, m_status;
};
namespace HeroineSkirtPanel { void draw(HeroineSkirt& skirt); }
