#include "virtual_pages.hpp"

#define NOMINMAX
#include <Windows.h>

#include <limits>
#include <cstdint>
#include <algorithm>

namespace
{
constexpr std::size_t scratchInitialCommit = 0x10000;
}

PageScratch& thread_scrap_heap() noexcept
{
    // MemoryManager::GetGeneralAllocator (0x00aa42e0) supplies one heap per thread.
    thread_local PageScratch scratch(0x800000);
    return scratch;
}

VirtualPages::VirtualPages(std::size_t bytes) noexcept
{
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    pageSize_ = info.dwPageSize;
    if (bytes == 0 || pageSize_ == 0 ||
        bytes > std::numeric_limits<std::size_t>::max() - (pageSize_ - 1))
        return;

    const auto rounded = ((bytes + pageSize_ - 1) / pageSize_) * pageSize_;
    base_ = static_cast<std::byte*>(VirtualAlloc(nullptr, rounded, MEM_RESERVE, PAGE_NOACCESS));
    if (base_)
        size_ = rounded;
}

VirtualPages::~VirtualPages()
{
    if (base_)
        VirtualFree(base_, 0, MEM_RELEASE);
}

bool VirtualPages::valid_range(std::size_t offset, std::size_t bytes) const noexcept
{
    return base_ && bytes != 0 && offset <= size_ && bytes <= size_ - offset &&
           offset % pageSize_ == 0 && bytes % pageSize_ == 0;
}

std::byte* VirtualPages::commit(std::size_t offset, std::size_t bytes) noexcept
{
    if (!valid_range(offset, bytes))
        return nullptr;
    return static_cast<std::byte*>(VirtualAlloc(base_ + offset, bytes, MEM_COMMIT, PAGE_READWRITE));
}

bool VirtualPages::decommit(std::size_t offset, std::size_t bytes) noexcept
{
    return valid_range(offset, bytes) && VirtualFree(base_ + offset, bytes, MEM_DECOMMIT) != 0;
}

void* PageScratch::allocate(std::size_t bytes, std::size_t alignment) noexcept
{
    const auto page = pages_.page_size();
    const auto capacity = pages_.capacity();
    if (bytes == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0 || !pages_.base_)
        return nullptr;

    // Use the actual cursor address, including for alignments larger than a page.
    const auto address = reinterpret_cast<std::uintptr_t>(pages_.base_ + used_);
    const auto padding = (alignment - (address & (alignment - 1))) & (alignment - 1);
    if (padding > capacity - used_ || bytes > capacity - used_ - padding)
        return nullptr;
    const auto offset = used_ + padding;
    const auto end = offset + bytes;
    auto* addressOut = pages_.base_ + offset;
    try
    {
        allocations_.push_back({addressOut, end, false});
    }
    catch (...)
    {
        return nullptr;
    }
    if (end > committed_)
    {
        const auto initial = std::max(scratchInitialCommit, page);
        auto commitEnd = committed_ ? committed_ : std::min(initial, capacity);
        // ScrapHeap::Allocate (0x00aa54a0) grows committed space geometrically.
        while (commitEnd < end)
            commitEnd += std::min(commitEnd, capacity - commitEnd);
        if (!pages_.commit(committed_, commitEnd - committed_))
        {
            allocations_.pop_back();
            return nullptr;
        }
        committed_ = commitEnd;
    }
    used_ = end;
    return addressOut;
}

void PageScratch::deallocate(void* memory) noexcept
{
    if (!memory)
        return;
    const auto allocation = std::find_if(allocations_.rbegin(), allocations_.rend(),
        [memory](const auto& entry) { return entry.address == memory; });
    if (allocation == allocations_.rend() || allocation->released)
        return;
    allocation->released = true;
    // ScrapHeap rewinds only when released blocks reach the allocation tail.
    while (!allocations_.empty() && allocations_.back().released)
        allocations_.pop_back();
    used_ = allocations_.empty() ? 0 : allocations_.back().end;
    // ScrapHeap::Deallocate (0x00aa5610) releases half the committed tail.
    const auto half = committed_ / 2;
    if (committed_ > scratchInitialCommit && committed_ - used_ > half)
    {
        const auto page = pages_.page_size();
        // A reservation capped between growth steps can produce a non-power-of-two
        // extent. Preserve the reference's initial committed floor when trimming it.
        const auto releasable = std::min(half, committed_ - scratchInitialCommit);
        const auto release = releasable - releasable % page;
        const auto retained = committed_ - release;
        if (release != 0 && pages_.decommit(retained, release))
            committed_ = retained;
    }
}
