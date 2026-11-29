#pragma once

#include <cmath>

// NiPoint3 is three floats (include/NiPoint3.h, 0xc bytes). Positions stay 32-bit floats in the port because they are
// serialized that way and compared against the reference's results.
struct Point3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

static_assert(sizeof(Point3) == 12, "NiPoint3 is three floats");

constexpr Point3 make_point3(float x, float y, float z) noexcept
{
    return Point3{x, y, z};
}

inline Point3 operator+(const Point3& a, const Point3& b) noexcept
{
    return Point3{a.x + b.x, a.y + b.y, a.z + b.z};
}

inline Point3 operator-(const Point3& a, const Point3& b) noexcept
{
    return Point3{a.x - b.x, a.y - b.y, a.z - b.z};
}

inline Point3 operator-(const Point3& a) noexcept
{
    return Point3{-a.x, -a.y, -a.z};
}

inline Point3 operator*(const Point3& a, float scalar) noexcept
{
    return Point3{a.x * scalar, a.y * scalar, a.z * scalar};
}

inline Point3 operator*(float scalar, const Point3& a) noexcept
{
    return a * scalar;
}

inline Point3 operator/(const Point3& a, float scalar) noexcept
{
    return Point3{a.x / scalar, a.y / scalar, a.z / scalar};
}

inline float dot(const Point3& a, const Point3& b) noexcept
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Point3 cross(const Point3& a, const Point3& b) noexcept
{
    return Point3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float length(const Point3& a) noexcept
{
    return std::sqrt(dot(a, a));
}

// OriginDirectionPair::NiSegment_GetPoint (0x00eb6090): origin + direction * s, with the same operation order as the
// reference so the float rounding matches.
inline Point3 segment_point(const Point3& origin, const Point3& direction, float s) noexcept
{
    const Point3 scaled{direction.x * s, direction.y * s, direction.z * s};
    return Point3{origin.x + scaled.x, origin.y + scaled.y, origin.z + scaled.z};
}
