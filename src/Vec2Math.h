#pragma once

#include "raylib.h"
#include <cmath>

namespace Vec2 {

inline Vector2 Add(Vector2 a, Vector2 b) {
    return Vector2{a.x + b.x, a.y + b.y};
}

inline Vector2 Sub(Vector2 a, Vector2 b) {
    return Vector2{a.x - b.x, a.y - b.y};
}

inline Vector2 Scale(Vector2 v, float s) {
    return Vector2{v.x * s, v.y * s};
}

inline float LengthSq(Vector2 v) {
    return v.x * v.x + v.y * v.y;
}

inline float Length(Vector2 v) {
    return std::sqrt(LengthSq(v));
}

inline float Distance(Vector2 a, Vector2 b) {
    return Length(Sub(a, b));
}

inline Vector2 SafeNormalize(Vector2 v, Vector2 fallback) {
    const float lenSq = LengthSq(v);
    if (lenSq <= 0.0001f) {
        return fallback;
    }
    return Scale(v, 1.0f / std::sqrt(lenSq));
}

inline Vector2 Rotate(Vector2 v, float angleRadians) {
    const float c = std::cos(angleRadians);
    const float s = std::sin(angleRadians);
    return Vector2{v.x * c - v.y * s, v.x * s + v.y * c};
}

} // namespace Vec2
