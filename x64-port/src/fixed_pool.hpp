#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "heap_arena.hpp"
#include "virtual_pages.hpp"

// Fixed-size pools, the fast path of MemoryManager::Allocate (0x00aa3e40).
//
// The engine maps a request to a pool by `DAT_011f67b8[size >> 2]` after rounding to 4 bytes, and the table itself is
// built by MemoryManager::SpecifyPools (0x00866770) through 37 calls to CreateMemoryPool (0x00aa3cc0). The table below
// is those calls, read from the retail image by disassembly of 0x00866770; the sizes are the pushed block sizes and
// the reserves are the pushed pool sizes.
struct PoolSpec
{
    std::uint32_t blockSize;
    std::uint32_t reserveBytes;
};

// 8, 12, 16 ... 596. CreateMemoryPool rejects anything below 8, which is also the width of a free-list link on x64.
//
// reserveBytes is the pool's page budget, not a hard allocation limit: the reference commits pages from it until it is
// spent and then spills the request to the general heap (MemoryManager::Allocate, 0x00aa3e40), so the table below is
// copied verbatim and the port does the same.
inline constexpr std::size_t kPoolCount = 37;
inline constexpr PoolSpec kPoolSpecs[kPoolCount] = {
    {8, 0x600000},    {12, 0x500000},   {16, 0x400000},   {20, 0x400000},   {24, 0x800000},
    {28, 0x400000},   {32, 0x800000},   {36, 0x300000},   {40, 0x200000},   {44, 0x400000},
    {48, 0x200000},   {52, 0x300000},   {56, 0x100000},   {64, 0x200000},   {72, 0xd00000},
    {76, 0x100000},   {80, 0x300000},   {92, 0x200000},   {96, 0xf00000},   {100, 0x100000},
    {104, 0x400000},  {120, 0x400000},  {128, 0x100000},  {160, 0x200000},  {192, 0x200000},
    {200, 0x300000},  {208, 0x300000},  {240, 0x300000},  {256, 0x100000},  {272, 0x200000},
    {288, 0x300000},  {400, 0x100000},  {448, 0x100000},  {480, 0x400000},  {508, 0x400000},
    {576, 0x200000},  {596, 0x100000},
};

// One pool: a page-granular reservation committed on demand, carved into blocks of one size.
//
// The free list overlays the blocks themselves, as it does in the engine, so a free block costs nothing extra. The
// engine found a block's pool with `ptr >> 24` over 256 slots at 256 MiB intervals; on x64 the pool answers that by
// comparing against its own committed range, which keeps the lookup O(1) without an address-space layout.
class FixedPool
{
public:
    explicit FixedPool(PoolSpec spec);
    ~FixedPool();
    FixedPool(const FixedPool&) = delete;
    FixedPool& operator=(const FixedPool&) = delete;

    // Null when every block of the reservation has been handed out.
    void* allocate() noexcept;
    // False when the pointer does not belong to this pool, which the engine's Size() would have accepted silently.
    bool release(void* block) noexcept;

    bool owns(const void* block) const noexcept;
    bool is_allocated(const void* block) const noexcept;
    // The charged size, which is the reference's block size.
    std::uint32_t block_size() const noexcept { return spec_.blockSize; }
    // On x64 the carving stride is rounded up to the free-list link width (8), so a 12-byte block occupies 16.
    std::size_t block_stride() const noexcept { return stride_; }
    std::size_t blocks_per_page() const noexcept { return blocksPerPage_; }
    std::size_t committed_pages() const noexcept { return committedPages_; }
    std::size_t block_capacity() const noexcept { return committedPages_ * blocksPerPage_; }
    std::size_t blocks_in_use() const noexcept { return block_capacity() - freeCount_; }

private:
    struct FreeBlock
    {
        FreeBlock* next;
    };

    static constexpr std::size_t kAlignment = 8;   // the width of a free-list link on x64

    bool grow() noexcept;
    bool slot_index(const void* block, std::size_t& index) const noexcept;

    PoolSpec spec_;
    VirtualPages pages_;
    std::size_t stride_ = 0;
    std::size_t blocksPerPage_ = 0;
    std::size_t committedPages_ = 0;
    std::size_t freeCount_ = 0;
    FreeBlock* freeHead_ = nullptr;
    std::vector<std::uint64_t> allocatedBits_;
};

// Routes a request as MemoryManager::Allocate does: round to four bytes, take an exact pool if the table has one, then
// try MemoryPool::GetPoolForSize (0x00aa4960) — round to 16, then 32 between 300 and 512, and the 576-byte pool between
// 512 and 576. Anything left falls to HeapArena.
class PooledAllocator
{
public:
    PooledAllocator();
    // Test seam: build the routing table from a caller-supplied set, so a small pool can be exhausted without the
    // six-megabyte reserve the shipped table uses.
    PooledAllocator(const PoolSpec* specs, std::size_t count);
    ~PooledAllocator();
    PooledAllocator(const PooledAllocator&) = delete;
    PooledAllocator& operator=(const PooledAllocator&) = delete;

    void* allocate(std::size_t bytes) noexcept;
    bool deallocate(void* memory) noexcept;

    // The rounded size the allocation was charged, or 0 for a pointer this allocator does not own.
    std::size_t size_of(const void* memory) const noexcept;
    bool from_pool(const void* memory) const noexcept;

    FixedPool* pool_for(std::size_t bytes) noexcept;

    static std::size_t round_size(std::size_t bytes) noexcept;

private:
    static constexpr std::size_t kLargestPooledSize = 596;
    // size >> 2 covers the largest pooled size; an entry is null where the engine has no pool.
    FixedPool* by_size_[kLargestPooledSize / 4 + 1] = {};
    std::vector<FixedPool*> pools_;
    // The heap behind the sizes the pool table does not cover, as MemoryManager falls back to its heaps.
    HeapArena heap_;
};
