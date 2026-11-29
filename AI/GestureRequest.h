#pragma once
#include "../HeroineGesture.h"
#include <string>

namespace AI
{
    bool requestedGesture(const std::string& text, HeroineGestureKind& kind);
}
