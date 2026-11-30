#pragma once

#include <cstddef>
#include <vector>

class VirtualPages
{
public:
    explicit VirtualPages(std::size_t bytes) noexcept;
    ~VirtualPages();
    VirtualPages(const VirtualPages&) = delete;
    VirtualPages& operator=(const VirtualPages&) = delete;

    std::size_t page_size() const { return pageSize_; }
    std::size_t capacity() const { return size_; }
    std::byte* base() const noexcept { return base_; }
    std::byte* commit(std::size_t offset, std::size_t bytes) noexcept;
    bool decommit(std::size_t offset, std::size_t bytes) noexcept;

private:
    friend class PageScratch;
    bool valid_range(std::size_t offset, std::size_t bytes) const noexcept;

    std::byte* base_ = nullptr;
    std::size_t size_ = 0;
    std::size_t pageSize_ = 0;
};

// The owner releases any remaining allocations when the reservation ends.
class PageScratch
{
public:
    explicit PageScratch(std::size_t capacity) noexcept : pages_(capacity) {}
    void* allocate(std::size_t bytes, std::size_t alignment) noexcept;
    void deallocate(void* memory) noexcept;

private:
    VirtualPages pages_;
    struct Allocation
    {
        void* address;
        std::size_t end;
        bool released;
    };
    std::vector<Allocation> allocations_;
    std::size_t used_ = 0;
    std::size_t committed_ = 0;
};

PageScratch& thread_scrap_heap() noexcept;
