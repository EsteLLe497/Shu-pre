#include "ai/dialogue/GestureRequest.h"

bool AI::requestedGesture(const std::string& text, HeroineGestureKind& kind)
{
    // Only explicit requests for the two implemented gestures. Quoted examples are not commands.
    if (text.find(u8"「") != std::string::npos || text.find('"') != std::string::npos
        || text.find(u8"意味") != std::string::npos || text.find(u8"例えば") != std::string::npos) return false;
    bool mentionsGesture = false;
    for (const auto* word : { u8"うなず", u8"頷", u8"首かしげ", u8"首をかしげ", u8"首傾げ", u8"首を傾げ" })
        if (text.find(word) != std::string::npos) mentionsGesture = true;
    if (mentionsGesture)
        for (const auto* negative : { u8"ないで", u8"やめて", u8"しなくて", u8"不要" })
            if (text.find(negative) != std::string::npos) { kind = HeroineGestureKind::none; return true; }
    for (const auto* request : { u8"首かしげて", u8"首をかしげて", u8"首傾げて", u8"首を傾げて", u8"首をかしげる仕草", u8"首を傾げる仕草" })
        if (text.find(request) != std::string::npos) { kind = HeroineGestureKind::tilt; return true; }
    for (const auto* request : { u8"うなずいて", u8"頷いて", u8"うなずく仕草", u8"頷く仕草" })
        if (text.find(request) != std::string::npos) { kind = HeroineGestureKind::nod; return true; }
    return false;
}
