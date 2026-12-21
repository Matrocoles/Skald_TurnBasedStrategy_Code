#pragma once
#include "SkaldTypes.h"

namespace SkaldWorks {
inline const TCHAR* Label(int Command) {
    switch (Command) {
        case Ladders: return TEXT("Scaling ladders  ×3");
        case Pair: return TEXT("Scaling ladders  ×2");
        case Single: return TEXT("Scaling ladder  ×1");
        case Ram: return TEXT("Battering ram");
        case Tower: return TEXT("Siege tower");
        case Trebuchet: return TEXT("Mobile trebuchet");
        case Boat: return TEXT("Boat");
        case FixedTrebuchet: return TEXT("Defensive trebuchet");
        case Ballista: return TEXT("Ballista");
        case Gate: return TEXT("Gate reinforcement");
        case Emplace: return TEXT("Emplace trebuchet");
        case Mobilize: return TEXT("Mobilize trebuchet");
        default: return TEXT("Unknown order");
    }
}
inline const TCHAR* Blocked(Issue Result) {
    switch (Result) {
        case Issue::Ok: return TEXT("");
        case Issue::Full: return TEXT("At capacity");
        case Issue::NeedMobile: return TEXT("Requires a mobile trebuchet");
        case Issue::NeedFixed: return TEXT("Requires a defensive trebuchet");
        default: return TEXT("Invalid engineering order");
    }
}
}
