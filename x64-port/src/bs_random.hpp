#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// An unseeded instance takes its Windows tick seed on the first nonzero draw.
class BsRandom
{
public:
    BsRandom() noexcept = default;
    explicit BsRandom(std::uint32_t value) noexcept { seed(value); }
    void seed(std::uint32_t value) noexcept;
    std::uint32_t next(std::uint32_t bound) noexcept;
    std::uint32_t next() noexcept { return next(0xffffffffu); }
    float unit_float() noexcept;
    float range_float(float low, float high) noexcept;
    float signed_unit_float() noexcept;
    float angle_two_pi() noexcept;
    float signed_angle_pi() noexcept;
    bool chance(float probability) noexcept;

private:
    void refill() noexcept;
    std::array<std::uint32_t, 624> state_{};
    std::size_t cursor_ = state_.size() + 1;
};

// These entry points share a sequence and serialize access.
void seed_shared_bs_random(std::uint32_t value) noexcept;
float random_float(float low, float high) noexcept;
float random_unit_float() noexcept;
bool random_boolean(float probability) noexcept;
