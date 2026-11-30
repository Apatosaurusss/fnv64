#include "bs_random.hpp"
#include "recursive_spin_lock.hpp"
#include <Windows.h>
#include <mutex>

namespace
{
// Retail data 0x0101ff40 and 0x0101e5a0 use pi rounded to a float, widened to double.
constexpr double enginePi = 0x1.921fb6p+1;
constexpr double angleScale = 0x1.921fb6p-30;
}

void BsRandom::seed(std::uint32_t value) noexcept
{
    state_[0] = value;
    for (std::size_t i = 1; i < state_.size(); ++i)
        state_[i] = state_[i - 1] * 0x10dcdu;
    cursor_ = state_.size();
}

void BsRandom::refill() noexcept
{
    constexpr std::size_t shift = 397;
    const auto count = state_.size();
    // The original updates in place, so wrapped indices read the newly updated state.
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto word = (state_[i] & 0x80000000u) | (state_[(i + 1) % count] & 0x7fffffffu);
        const auto twist = (word & 1u) ? 0x9908b0dfu : 0u;
        state_[i] = (word >> 1) ^ state_[(i + shift) % count] ^ twist;
    }
    cursor_ = 0;
}

std::uint32_t BsRandom::next(std::uint32_t bound) noexcept
{
    if (bound == 0)
        return 0;
    if (cursor_ > state_.size())
        seed(GetTickCount());
    if (cursor_ == state_.size())
        refill();
    const auto word = state_[cursor_++];
    // GetRandomUInt(bound) at 0x00aa5230 returns the untempered word.
    return bound == 0xffffffffu || bound == 0x7fffu ? word & bound : word % bound;
}

float BsRandom::unit_float() noexcept
{
    return static_cast<float>(next() * (1.0 / 4294967296.0));
}

float BsRandom::range_float(float low, float high) noexcept
{
    // Retail 0x00476b90 keeps the range and draw in x87 precision until the final float store.
    const double range = static_cast<double>(high) - static_cast<double>(low);
    const double scaled = range * static_cast<double>(next()) / 4294967296.0;
    return static_cast<float>(scaled + static_cast<double>(low));
}

bool BsRandom::chance(float probability) noexcept
{
    return probability >= unit_float();
}

float BsRandom::signed_unit_float() noexcept
{
    return static_cast<float>(static_cast<double>(next()) * 0x1p-31 - 1.0);
}

float BsRandom::angle_two_pi() noexcept
{
    return static_cast<float>(static_cast<double>(next()) * angleScale);
}

float BsRandom::signed_angle_pi() noexcept
{
    return static_cast<float>(static_cast<double>(next()) * angleScale - enginePi);
}

namespace
{
// BSRandom::QInstance at 0x00476c00 owns a function-local generator.
struct SharedRandom
{
    RecursiveSpinLock lock;
    BsRandom generator;
};

SharedRandom& shared_random() noexcept
{
    static SharedRandom state;
    return state;
}
}

void seed_shared_bs_random(std::uint32_t value) noexcept
{
    auto& state = shared_random();
    const std::lock_guard<RecursiveSpinLock> guard(state.lock);
    state.generator.seed(value);
}

float random_float(float low, float high) noexcept
{
    auto& state = shared_random();
    const std::lock_guard<RecursiveSpinLock> guard(state.lock);
    return state.generator.range_float(low, high);
}

float random_unit_float() noexcept
{
    auto& state = shared_random();
    const std::lock_guard<RecursiveSpinLock> guard(state.lock);
    return state.generator.unit_float();
}

bool random_boolean(float probability) noexcept
{
    auto& state = shared_random();
    const std::lock_guard<RecursiveSpinLock> guard(state.lock);
    return state.generator.chance(probability);
}
