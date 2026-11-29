#include "collision.hpp"

RayTriangleResult intersect_ray_triangle(const Point3& origin, const Point3& direction, const Point3& vertex0,
                                         const Point3& vertex1, const Point3& vertex2, bool cull) noexcept
{
    constexpr float kTolerance = 0.00001f;

    const auto finite = [](const Point3& point) {
        return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
    };
    if (!finite(origin) || !finite(direction) || !finite(vertex0) || !finite(vertex1) || !finite(vertex2))
        return {};

    const Point3 edge1 = vertex1 - vertex0;
    const Point3 edge2 = vertex2 - vertex0;
    const Point3 pVec = cross(direction, edge2);
    const float det = dot(edge1, pVec);

    RayTriangleResult result;
    if (det >= kTolerance)
    {
        const Point3 sVec = origin - vertex0;
        result.u = dot(sVec, pVec);
        if (result.u < 0.0f || result.u > det)
            return result;

        const Point3 qVec = cross(sVec, edge1);
        result.v = dot(direction, qVec);
        if (result.v < 0.0f || result.u + result.v > det)
            return result;

        result.t = dot(edge2, qVec);
        if (result.t < 0.0f)
            return result;
    }
    else if (det <= -kTolerance && !cull)
    {
        const Point3 sVec = origin - vertex0;
        result.u = dot(sVec, pVec);
        if (result.u > 0.0f || result.u < det)
            return result;

        const Point3 qVec = cross(sVec, edge1);
        result.v = dot(direction, qVec);
        if (result.v > 0.0f || result.u + result.v < det)
            return result;

        result.t = dot(edge2, qVec);
        if (result.t > 0.0f)
            return result;
    }
    else
    {
        return result;
    }

    const float invDet = 1.0f / det;
    result.u *= invDet;
    result.v *= invDet;
    result.t *= invDet;
    result.point = origin + position_at_time(result.t, direction);
    result.hit = true;
    return result;
}
