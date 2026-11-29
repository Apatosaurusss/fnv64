#include "collision.hpp"
#include "test_support.hpp"

#include <limits>

namespace
{
// Unit triangle in the z = 0 plane, wound so that a ray pointing down -z hits the front face.
const Point3 kVertex0 = make_point3(0.0f, 0.0f, 0.0f);
const Point3 kVertex1 = make_point3(1.0f, 0.0f, 0.0f);
const Point3 kVertex2 = make_point3(0.0f, 1.0f, 0.0f);
const Point3 kDown = make_point3(0.0f, 0.0f, -1.0f);
const Point3 kUp = make_point3(0.0f, 0.0f, 1.0f);
} // namespace

TEST_CASE(ray_triangle_hits_the_front_face)
{
    const auto result = intersect_ray_triangle(make_point3(0.25f, 0.25f, 1.0f), kDown, kVertex0, kVertex1, kVertex2,
                                               false);
    CHECK(result.hit);
    CHECK_EQ(result.u, 0.25f);
    CHECK_EQ(result.v, 0.25f);
    CHECK_EQ(result.t, 1.0f);
    CHECK_EQ(result.point.x, 0.25f);
    CHECK_EQ(result.point.y, 0.25f);
    CHECK_EQ(result.point.z, 0.0f);
}

TEST_CASE(ray_triangle_misses_beside_the_triangle_but_keeps_u)
{
    const auto result = intersect_ray_triangle(make_point3(1.5f, 0.25f, 1.0f), kDown, kVertex0, kVertex1, kVertex2,
                                               false);
    CHECK_EQ(result.hit, false);
    // The reference writes u before returning false, so the value is observable.
    CHECK_EQ(result.u, 1.5f);
    CHECK_EQ(result.t, 0.0f);
    CHECK_EQ(result.v, 0.0f);
}

TEST_CASE(ray_triangle_misses_when_the_ray_points_away)
{
    const Point3 origin = make_point3(0.25f, 0.25f, 1.0f);
    for (bool cull : {false, true})
    {
        const auto result = intersect_ray_triangle(origin, kUp, kVertex0, kVertex1, kVertex2, cull);
        CHECK_EQ(result.hit, false);
    }
}

TEST_CASE(ray_triangle_back_face_depends_on_cull)
{
    const Point3 origin = make_point3(0.25f, 0.25f, -1.0f);

    const auto culled = intersect_ray_triangle(origin, kUp, kVertex0, kVertex1, kVertex2, true);
    CHECK_EQ(culled.hit, false);

    const auto accepted = intersect_ray_triangle(origin, kUp, kVertex0, kVertex1, kVertex2, false);
    CHECK(accepted.hit);
    CHECK_EQ(accepted.u, 0.25f);
    CHECK_EQ(accepted.v, 0.25f);
    CHECK_EQ(accepted.t, 1.0f);
    CHECK_EQ(accepted.point.z, 0.0f);
}

TEST_CASE(ray_triangle_rejects_a_degenerate_triangle)
{
    const Point3 collinear0 = make_point3(0.0f, 0.0f, 0.0f);
    const Point3 collinear1 = make_point3(1.0f, 0.0f, 0.0f);
    const Point3 collinear2 = make_point3(2.0f, 0.0f, 0.0f);
    const auto result = intersect_ray_triangle(make_point3(0.5f, 0.5f, 1.0f), kDown, collinear0, collinear1,
                                               collinear2, false);
    CHECK_EQ(result.hit, false);
}

TEST_CASE(ray_triangle_rejects_non_finite_inputs)
{
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto result = intersect_ray_triangle(make_point3(nan, 0.25f, 1.0f), kDown, kVertex0, kVertex1, kVertex2,
                                               false);
    CHECK_EQ(result.hit, false);
    CHECK_EQ(result.t, 0.0f);
    CHECK_EQ(result.u, 0.0f);
    CHECK_EQ(result.v, 0.0f);
}

TEST_CASE(ray_triangle_hit_point_follows_the_ray)
{
    // Same triangle, ray started higher: t must grow with the distance and the hit stays in the plane.
    const auto result = intersect_ray_triangle(make_point3(0.5f, 0.25f, 4.0f), kDown, kVertex0, kVertex1, kVertex2,
                                               false);
    CHECK(result.hit);
    CHECK_EQ(result.t, 4.0f);
    CHECK_EQ(result.point.z, 0.0f);
    CHECK_EQ(result.point.x, 0.5f);
    CHECK_EQ(result.point.y, 0.25f);
}
