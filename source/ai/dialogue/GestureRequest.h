#pragma once
#include "heroine/HeroineGesture.h"
#include <string>

namespace AI
{
    bool requestedGesture(const std::string& text, HeroineGestureKind& kind);
}
