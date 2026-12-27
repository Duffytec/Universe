#pragma once
#include "Hud.h"
namespace tide::palette {
using Color = Hud::Color;
// Every illuminated accent carries one purpose: an active instrument, a
// command or manoeuvre, or a time-critical warning. Text stays near white.
inline constexpr Color white{.926f, .959f, .984f, 1};
inline constexpr Color muted{.652f, .737f, .808f, 1};
inline constexpr Color ice{.502f, .85f, 1.f, 1};
inline constexpr Color amber{1.f, .751f, .465f, 1};
inline constexpr Color alarm{1.f, .459f, .368f, 1};
inline constexpr Color violet{.768f, .672f, 1.f, 1};
inline constexpr Color night{.025f, .049f, .084f, 1};
inline constexpr Color panel{.042f, .073f, .110f, .939f};
inline constexpr Color glass{.025f, .056f, .09f, .815f};
inline constexpr Color key{.082f, .137f, .194f, .956f};
inline constexpr Color selected{.12f, .244f, .332f, .983f};
inline constexpr Color rule{.565f, .776f, .934f, .243f};
inline constexpr Color grid{.397f, .623f, .768f, .303f};
inline constexpr Color fade(Color c, double k) {
    c.a *= float(k);
    return c;
}
} // namespace tide::palette
