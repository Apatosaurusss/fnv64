#pragma once

#include <cstdint>
#include <string>
#include <vector>

// WP6, step one: prove that this machine can drive a D3D9 device offscreen before the renderer depends on one. The probe
// never shows a window and never presents; it draws one red triangle into a 64x64 render target and reads the pixels
// back, so a failure means "no usable device here" rather than "the renderer is wrong".
struct ProbeImage
{
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    // Tightly packed rows of R, G, B, A bytes, top row first.
    std::vector<std::uint8_t> rgba;
};

// Renders the triangle and fills `image`. Returns false and sets `error` when the window or any D3D9 object cannot be
// created; callers treat that as "no GPU here".
bool render_offscreen_triangle(ProbeImage& image, std::string& error);

// True when the image is at least 2x2 and complete, the centre pixel is (255, 0, 0) and the top-left corner is (0, 0, 0).
bool probe_centre_is_red(const ProbeImage& image);
