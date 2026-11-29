#include "test_support.hpp"
#include "zlib_decode.hpp"

#include <array>
#include <cstring>
#include <string>
#include <vector>

namespace
{
std::vector<Bytef> deflate(const std::string& text)
{
    uLongf size = compressBound(static_cast<uLong>(text.size()));
    std::vector<Bytef> compressed(size);
    const auto status = compress2(compressed.data(), &size, reinterpret_cast<const Bytef*>(text.data()),
                                  static_cast<uLong>(text.size()), Z_BEST_COMPRESSION);
    if (status != Z_OK)
        throw std::runtime_error("compress2 failed");
    compressed.resize(size);
    return compressed;
}
} // namespace

TEST_CASE(zlib_round_trips_compressed_text)
{
    const std::string text = "Fallout: New Vegas byte-match port, x64 slice, zlib 1.2.1";
    const auto compressed = deflate(text);
    std::vector<Bytef> decoded(text.size() + 1, 0);

    CHECK(decode_zlib(compressed.data(), static_cast<uInt>(compressed.size()), decoded.data(),
                      static_cast<uInt>(decoded.size()), static_cast<uLong>(text.size())));
    CHECK_EQ(std::memcmp(decoded.data(), text.data(), text.size()), 0);
}

TEST_CASE(zlib_rejects_a_wrong_expected_size)
{
    const std::string text = "1234";
    const auto compressed = deflate(text);
    std::array<Bytef, 16> decoded{};
    CHECK(!decode_zlib(compressed.data(), static_cast<uInt>(compressed.size()), decoded.data(),
                       static_cast<uInt>(decoded.size()), static_cast<uLong>(text.size() + 1)));
}

TEST_CASE(zlib_rejects_a_target_that_is_too_small)
{
    const std::string text = "0123456789";
    const auto compressed = deflate(text);
    std::array<Bytef, 4> decoded{};
    CHECK(!decode_zlib(compressed.data(), static_cast<uInt>(compressed.size()), decoded.data(),
                       static_cast<uInt>(decoded.size()), static_cast<uLong>(text.size())));
}

TEST_CASE(zlib_rejects_corrupt_input)
{
    // Truncation loses the stream end, and a broken zlib header is rejected before any output is produced.
    const auto compressed = deflate("some entry payload");
    std::array<Bytef, 64> decoded{};

    CHECK(!decode_zlib(compressed.data(), static_cast<uInt>(compressed.size() - 5), decoded.data(),
                       static_cast<uInt>(decoded.size()), 18));

    auto badHeader = compressed;
    badHeader[0] = 0xff;
    badHeader[1] = 0xff;
    CHECK(!decode_zlib(badHeader.data(), static_cast<uInt>(badHeader.size()), decoded.data(),
                       static_cast<uInt>(decoded.size()), 18));
}
