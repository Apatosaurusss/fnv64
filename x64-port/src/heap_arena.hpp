#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "virtual_pages.hpp"

// The engine's general-purpose heap, the one MemoryManager falls back to when no pool matches.
//
// AbstractHeap (0x00aa8f50 BaseAllocate, 0x00aa98f0 BaseFree) keeps a header per block with the payload size in the low
// 28 bits and flags above it, splits a block when the remainder can hold another header and free-list links, coalesces
// neighbours on free, commits pages as the block chain grows, and gives pages back when the tail is free. Its
// configured minima are 8 bytes of alignment, a minimum allocation of 8 bytes and a free-list link of two pointers.
//
// The port keeps that contract and replaces the layout: the header holds a full pointer plus the size/flag word, so it
// is 16 bytes where the engine's was 8. Nothing is packed into a narrower type than it needs, and no address
// arithmetic survives the port. The 1024-slot free list is located through a bitmap instead of the engine's
// sub-bucket counters, which changes nothing a caller observes.
class HeapArena
{
public:
    // initialBytes is committed up front and kept committed; the rest of reserveBytes is committed on demand.
    HeapArena(std::size_t reserveBytes, std::size_t initialBytes) noexcept;
    ~HeapArena();
    HeapArena(const HeapArena&) = delete;
    HeapArena& operator=(const HeapArena&) = delete;

    void* allocate(std::size_t bytes) noexcept;
    bool deallocate(void* memory) noexcept;

    bool owns(const void* memory) const noexcept;
    // The block's payload size, which can exceed the requested size when no split was possible.
    std::size_t size_of(const void* memory) const noexcept;

    std::size_t reserve_bytes() const noexcept { return reserve_; }
    std::size_t committed_bytes() const noexcept { return extent_; }
    std::size_t initial_bytes() const noexcept { return initial_; }
    std::size_t high_water_bytes() const noexcept { return highWater_; }
    std::size_t largest_free_block() const noexcept;

    // Walks the chain and checks it against the accounting. Used by the tests to catch a bad merge at its source.
    bool check_chain() const noexcept;

private:
    // A full pointer plus pointer-sized size/flags: 16 bytes on x64, where MemoryBlockHeader was 8. Four high bits are
    // reserved for flags; the remaining bits hold the payload size, so a block occupies size + 16.
    struct Header
    {
        Header* previous;
        std::size_t sizeAndFlags;
    };
    struct FreeNode
    {
        FreeNode* next;
        FreeNode* previous;
    };

    static constexpr std::size_t kSizeBits = std::numeric_limits<std::size_t>::digits;
    static constexpr std::size_t kFlagBits = 4;
    static constexpr std::size_t kFlagMask = (~std::size_t{0}) << (kSizeBits - kFlagBits);
    static constexpr std::size_t kFreeFlag = std::size_t{1} << (kSizeBits - 2);
    static constexpr std::size_t kPayloadMask = ~kFlagMask;
    static constexpr std::size_t kHeaderSize = sizeof(Header);
    // BaseAllocate raises anything <= 8 to 8, but a freed block must carry the engine's two free-list links, so the
    // port's smallest usable payload is 16; `size_of` then reports 16 where the engine reported 8.
    static constexpr std::size_t kMinimumBlock = 16;
    static constexpr std::size_t kMinimumSplit = 16;     // a freed block must hold two links
    static constexpr std::size_t kAlignment = 8;         // iDefaultAlignment
    static constexpr std::size_t kBucketCount = 1024;    // payload / 8 - 1, as GetFreeList sizes it

    static std::size_t bucket_of(std::size_t payload) noexcept;
    static std::size_t payload_of(const Header* header) noexcept;
    static std::size_t total_of(const Header* header) noexcept;
    static Header* next_of(Header* header) noexcept;

    Header* find_block(const void* memory) const noexcept;
    Header* find_free(std::size_t payload) noexcept;
    void insert_free(Header* block) noexcept;
    void remove_free(Header* block) noexcept;
    void mark_non_empty(std::size_t bucket) noexcept;
    bool grow(std::size_t needed) noexcept;
    void release_pages() noexcept;

    VirtualPages pages_;
    std::size_t reserve_ = 0;
    std::size_t initial_ = 0;
    std::size_t page_ = 4096;
    std::size_t extent_ = 0;      // committed, page-aligned
    std::size_t used_ = 0;        // bytes covered by the block chain
    std::size_t highWater_ = 0;
    Header* head_ = nullptr;
    Header* tail_ = nullptr;
    // Small free lists by payload size; payloads above the table go to the large list.
    std::array<FreeNode*, kBucketCount> buckets_{};
    std::uint64_t bucketBits_[kBucketCount / 64] = {};
    FreeNode* large_ = nullptr;
};
