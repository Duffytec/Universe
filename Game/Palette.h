#pragma once
#include "Hud.h"
namespace tide::palette {
using Color = Hud::Color;
// Every illuminated accent carries one purpose: an active instrument, a
// command or manoeuvre, or a time-critical warning. Text stays near white.
inline constexpr Color white{.959f, .970f, .969f, 1};
inline constexpr Color muted{.711f, .772f, .789f, 1};
inline constexpr Color ice{.469f, .932f, .877f, 1};
inline constexpr Color amber{1.f, .722f, .391f, 1};
inline constexpr Color alarm{1.f, .413f, .333f, 1};
inline constexpr Color violet{.771f, .708f, 1.f, 1};
inline constexpr Color night{.019f, .031f, .047f, 1};
inline constexpr Color panel{.051f, .076f, .088f, .974f};
inline constexpr Color glass{.021f, .038f, .054f, .855f};
inline constexpr Color key{.099f, .139f, .151f, .975f};
inline constexpr Color selected{.084f, .244f, .235f, .988f};
inline constexpr Color rule{.626f, .770f, .760f, .258f};
inline constexpr Color grid{.423f, .716f, .743f, .303f};
inline constexpr Color fade(Color c, double k) {
    c.a *= float(k);
    return c;
}
} // namespace tide::palette
