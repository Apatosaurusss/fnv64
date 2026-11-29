#include "point3.hpp"
#include "test_support.hpp"

#include <cstring>

TEST_CASE(point3_is_three_floats)
{
    CHECK_EQ(sizeof(Point3), 12u);
    const Point3 p = make_point3(1.5f, -2.0f, 0.25f);
    CHECK_EQ(p.x, 1.5f);
    CHECK_EQ(p.y, -2.0f);
    CHECK_EQ(p.z, 0.25f);
}

TEST_CASE(point3_arithmetic_matches_component_math)
{
    const Point3 a = make_point3(1.0f, 2.0f, 3.0f);
    const Point3 b = make_point3(0.5f, -1.0f, 2.0f);

    const Point3 sum = a + b;
    CHECK_EQ(sum.x, 1.5f);
    CHECK_EQ(sum.y, 1.0f);
    CHECK_EQ(sum.z, 5.0f);

    const Point3 difference = a - b;
    CHECK_EQ(difference.x, 0.5f);
    CHECK_EQ(difference.y, 3.0f);
    CHECK_EQ(difference.z, 1.0f);

    CHECK_EQ(dot(a, b), 1.0f * 0.5f + 2.0f * -1.0f + 3.0f * 2.0f);

    const Point3 product = cross(make_point3(1.0f, 0.0f, 0.0f), make_point3(0.0f, 1.0f, 0.0f));
    CHECK_EQ(product.x, 0.0f);
    CHECK_EQ(product.y, 0.0f);
    CHECK_EQ(product.z, 1.0f);

    CHECK_EQ(length(make_point3(3.0f, 4.0f, 0.0f)), 5.0f);
    CHECK_EQ((a * 2.0f).z, 6.0f);
    CHECK_EQ((2.0f * a).z, 6.0f);
    CHECK_EQ((a / 2.0f).x, 0.5f);
}

TEST_CASE(segment_point_is_origin_plus_scaled_direction)
{
    const Point3 origin = make_point3(10.0f, -4.0f, 0.5f);
    const Point3 direction = make_point3(2.0f, 4.0f, -1.0f);

    const Point3 midpoint = segment_point(origin, direction, 0.5f);
    CHECK_EQ(midpoint.x, 11.0f);
    CHECK_EQ(midpoint.y, -2.0f);
    CHECK_EQ(midpoint.z, 0.0f);

    // The reference computes direction * s first and adds afterwards; at s = 0 the result is the origin exactly.
    const Point3 start = segment_point(origin, direction, 0.0f);
    CHECK_EQ(start.x, origin.x);
    CHECK_EQ(start.y, origin.y);
    CHECK_EQ(start.z, origin.z);
}

TEST_CASE(segment_point_rounds_like_the_two_step_reference)
{
    // 1e8f + 1.0f rounds back to 1e8f in single precision; the scaled step happens first, so this pins the order and
    // would fail if the port fused the multiply into the add.
    const Point3 origin = make_point3(1.0e8f, 0.0f, 0.0f);
    const Point3 direction = make_point3(1.0f, 0.0f, 0.0f);
    const Point3 point = segment_point(origin, direction, 1.0f);
    CHECK_EQ(point.x, 1.0e8f);
}

TEST_CASE(segment_point_keeps_negative_zero_and_values_unchanged)
{
    const Point3 origin = make_point3(-0.0f, 0.0f, 1.0f);
    const Point3 direction = make_point3(0.0f, 0.0f, 0.0f);
    const Point3 point = segment_point(origin, direction, 7.0f);

    unsigned char bits[4];
    std::memcpy(bits, &point.x, sizeof bits);
    // -0.0f + 0.0f is +0.0f in IEEE 754 round-to-nearest, which is what the reference produces too.
    CHECK_EQ(bits[3] & 0x80, 0);
    CHECK_EQ(point.z, 1.0f);
}
