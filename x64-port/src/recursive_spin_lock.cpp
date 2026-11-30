#include "recursive_spin_lock.hpp"

#define NOMINMAX
#include <Windows.h>
#include <exception>
#include <limits>

bool RecursiveSpinLock::try_lock(std::uint32_t thread) noexcept
{
    if (owner_.load(std::memory_order_relaxed) == thread)
    {
        if (depth_ == std::numeric_limits<std::uint32_t>::max())
            std::terminate();
        ++depth_;
        return true;
    }
    std::uint32_t expected = 0;
    if (!owner_.compare_exchange_strong(expected, thread, std::memory_order_acquire, std::memory_order_relaxed))
        return false;
    depth_ = 1;
    return true;
}

bool RecursiveSpinLock::try_lock() noexcept
{
    return try_lock(GetCurrentThreadId());
}

void RecursiveSpinLock::lock() noexcept
{
    // BSSpinLock::Lock (0x0040fbf0) yields before switching to a 1 ms wait.
    const auto thread = GetCurrentThreadId();
    unsigned attempts = 0;
    while (!try_lock(thread))
    {
        if (attempts <= 10000)
            ++attempts;
        Sleep(attempts > 10000 ? 1 : 0);
    }
}

void RecursiveSpinLock::unlock() noexcept
{
    if (owner_.load(std::memory_order_relaxed) != GetCurrentThreadId())
        std::terminate();
    if (--depth_ == 0)
        owner_.store(0, std::memory_order_release);
}
