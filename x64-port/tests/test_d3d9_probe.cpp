#include "d3d9_probe.hpp"

#include "test_support.hpp"

#include <cstddef>
#include <iostream>
#include <string>

// A machine without a usable D3D9 device is a skip, not a failure: the caller will use that answer to choose a backend.
TEST_CASE(d3d9_offscreen_triangle_is_red)
{
    ProbeImage image;
    std::string error;
    if (!render_offscreen_triangle(image, error))
    {
        std::cout << "skip d3d9_offscreen_triangle_is_red: " << error << "\n";
        return;
    }

    CHECK_EQ(image.width, 64u);
    CHECK_EQ(image.height, 64u);
    CHECK_EQ(image.rgba.size(), static_cast<std::size_t>(64) * 64 * 4);

    const std::size_t centre = (static_cast<std::size_t>(image.height / 2) * image.width + image.width / 2) * 4;
    CHECK_EQ(static_cast<int>(image.rgba[centre + 0]), 255);
    CHECK_EQ(static_cast<int>(image.rgba[centre + 1]), 0);
    CHECK_EQ(static_cast<int>(image.rgba[centre + 2]), 0);

    const std::size_t corner = 0;
    CHECK_EQ(static_cast<int>(image.rgba[corner + 0]), 0);
    CHECK_EQ(static_cast<int>(image.rgba[corner + 1]), 0);
    CHECK_EQ(static_cast<int>(image.rgba[corner + 2]), 0);

    CHECK(probe_centre_is_red(image));
}
