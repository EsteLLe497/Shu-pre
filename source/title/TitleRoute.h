#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

struct TitleRouteSettings
{
    float fields = 30.0f;
    float coast = 22.0f;
    float tunnel = 5.0f;
    float exit = 3.0f;

    bool valid() const
    {
        return fields >= 2 && fields <= 180 && coast >= 2 && coast <= 180
            && tunnel >= 1 && tunnel <= 30 && exit >= 0.5f && exit <= 10;
    }
};

class TitleRoute
{
public:
    enum class Section { fields, tunnel, exit, lake };

    Section section() const
    {
        constexpr Section sections[] = { Section::fields, Section::tunnel, Section::exit,
            Section::lake, Section::tunnel, Section::exit };
        return sections[stage];
    }

    double duration() const
    {
        switch (section())
        {
        case Section::fields: return settings.fields;
        case Section::lake: return settings.coast;
        case Section::tunnel: return settings.tunnel;
        case Section::exit: return settings.exit;
        }
        return 1;
    }
    double elapsedSeconds() const { return elapsed; }
    float progress() const { return static_cast<float>(elapsed / duration()); }
    bool towardCoast() const { return stage < 3; }
    void configure(const TitleRouteSettings& value)
    {
        if (!value.valid()) return;
        const double oldDuration = duration();
        settings = value;
        if (oldDuration != duration()) elapsed *= duration() / oldDuration;
    }
    void advance(double delta)
    {
        if (!(delta > 0 && delta <= 1)) return;
        elapsed += delta;
        while (elapsed >= duration())
        {
            elapsed -= duration();
            stage = (stage + 1) % 6;
        }
    }
    void jumpTo(Section target, bool toCoast = true)
    {
        constexpr std::array<std::size_t, 4> stages{ 0, 1, 2, 3 };
        stage = stages[static_cast<std::size_t>(target)];
        if (!toCoast && (target == Section::tunnel || target == Section::exit)) stage += 3;
        elapsed = 0;
    }

private:
    TitleRouteSettings settings;
    std::size_t stage = 0;
    double elapsed = 0;
};
