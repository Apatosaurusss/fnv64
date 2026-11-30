#pragma once

#include <atomic>
#include <cstdint>
#include <exception>
#include <limits>

namespace fnv64
{
// Native counterpart of the reference NiRefObject. Its layout is process-local.
class NiRefObject
{
public:
    NiRefObject() noexcept { liveObjects_.fetch_add(1, std::memory_order_relaxed); }
    NiRefObject(const NiRefObject&) = delete;
    NiRefObject& operator=(const NiRefObject&) = delete;

    void IncRefCount() noexcept
    {
        if (references_.fetch_add(1, std::memory_order_relaxed) == std::numeric_limits<std::uint32_t>::max())
            std::terminate();
    }

    void DecRefCount() noexcept
    {
        const auto previous = references_.fetch_sub(1, std::memory_order_acq_rel);
        if (previous == 0)
            std::terminate();
        if (previous == 1)
            DeleteThis();
    }

    std::uint32_t GetRefCount() const noexcept { return references_.load(std::memory_order_relaxed); }
    static std::uint32_t LiveObjectCount() noexcept { return liveObjects_.load(std::memory_order_relaxed); }

protected:
    virtual ~NiRefObject() { liveObjects_.fetch_sub(1, std::memory_order_relaxed); }
    virtual void DeleteThis() noexcept { delete this; }

private:
    std::atomic<std::uint32_t> references_{0};
    inline static std::atomic<std::uint32_t> liveObjects_{0};
};
}
