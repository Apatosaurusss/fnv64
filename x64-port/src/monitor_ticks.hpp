#pragma once

#include <cstdint>
#ifdef _MSC_VER
#include <intrin.h>
#else
#include <x86intrin.h>
#endif

// The x86 monitor stores EAX after RDTSC, so this field wraps at 32 bits.
// Use it for monitor diagnostics, not as a simulation clock.
inline std::uint32_t read_monitor_ticks() noexcept
{
    return static_cast<std::uint32_t>(__rdtsc());
}

constexpr std::uint32_t monitor_tick_delta(std::uint32_t start, std::uint32_t end) noexcept
{
    return end - start;
}

static_assert(monitor_tick_delta(0xfffffff0u, 0x10u) == 32u);
