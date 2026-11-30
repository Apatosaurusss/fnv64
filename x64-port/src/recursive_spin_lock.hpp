#pragma once

#include <atomic>
#include <cstdint>

class RecursiveSpinLock
{
public:
    void lock() noexcept;
    bool try_lock() noexcept;
    void unlock() noexcept;

private:
    bool try_lock(std::uint32_t thread) noexcept;

    std::atomic<std::uint32_t> owner_{0};
    std::uint32_t depth_ = 0;
};
