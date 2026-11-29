#pragma once

#include "point3.hpp"

// NiPosData::ComputePositionAtTime (0x004a3760) exists in two overloads, and build/units.json binds both to the same
// address. The pointer-out one has a source body in src/gamebryo2.2/corelibs/nianimation/niposdata.inl:
//
//     pOut->Set(fTime * pIn->x, fTime * pIn->y, fTime * pIn->z);
//
// Identical address means identical code, so the by-value overload is the same multiplication.
inline Point3 position_at_time(float time, const Point3& direction) noexcept
{
    return Point3{time * direction.x, time * direction.y, time * direction.z};
}

struct RayTriangleResult
{
    bool hit = false;
    Point3 point{};
    // The reference writes these before each early return, so on a miss they hold the last computed value rather than
    // zero. Callers that only test `hit` can ignore them.
    float t = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
};

// RayTriangleIntersector::IntersectRayTriangle (0x00eadb90, 926 bytes). The branch structure, the tolerance, the
// condition directions and the point at which each output is written are the reference's; the comparisons are kept as
// written so that a NaN determinant falls through to the same "no hit" path.
RayTriangleResult intersect_ray_triangle(const Point3& origin, const Point3& direction, const Point3& vertex0,
                                         const Point3& vertex1, const Point3& vertex2, bool cull) noexcept;
