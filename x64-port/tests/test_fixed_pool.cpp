#include "fixed_pool.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <limits>
#include <set>
#include <vector>

TEST_CASE(pool_specs_match_the_shipped_table)
{
    // MemoryManager::SpecifyPools (0x00866770) makes 37 CreateMemoryPool (0x00aa3cc0) calls; these are their block
    // sizes in call order. A divergence here changes which requests take the fast path, so the list is pinned.
    const std::uint32_t expected[] = {
        8,   12,  16,  20,  24,  28,  32,  36,  40,  44,  48,  52,  56,  64,  72,  76,  80,  92,  96,
        100, 104, 120, 128, 160, 192, 200, 208, 240, 256, 272, 288, 400, 448, 480, 508, 576, 596,
    };
    CHECK_EQ(kPoolCount, sizeof(expected) / sizeof(expected[0]));
    for (std::size_t i = 0; i < kPoolCount; ++i)
    {
        CHECK_EQ(kPoolSpecs[i].blockSize, expected[i]);
        CHECK_EQ(kPoolSpecs[i].blockSize % 4, 0u);
        CHECK(kPoolSpecs[i].blockSize >= 8u);           // CreateMemoryPool rejects smaller blocks
        CHECK(kPoolSpecs[i].reserveBytes % 4096u == 0);
        if (i > 0)
            CHECK(kPoolSpecs[i].blockSize > kPoolSpecs[i - 1].blockSize);
    }
    CHECK_EQ(kPoolSpecs[0].reserveBytes, 0x600000u);     // the eight-byte pool is reserved at 6 MiB
}

TEST_CASE(fixed_pool_rounds_its_stride_to_the_link_width)
{
    // The reference carves at the block size because its free-list link is 4 bytes. On x64 the link is a pointer, so a
    // 12-byte block must occupy 16 or half of them would be 4-byte aligned.
    FixedPool pool({12, 0x1000});
    CHECK_EQ(pool.block_size(), 12u);
    CHECK_EQ(pool.block_stride(), 16u);
    CHECK_EQ(pool.blocks_per_page(), 256u);

    std::set<void*> seen;
    for (int i = 0; i < 200; ++i)
    {
        auto* block = pool.allocate();
        CHECK(block != nullptr);
        CHECK_EQ(reinterpret_cast<std::uintptr_t>(block) % 8, 0u);
        CHECK(seen.insert(block).second);
    }
}

TEST_CASE(fixed_pool_reuses_the_last_freed_block)
{
    FixedPool pool({16, 0x1000});   // one page, 256 blocks
    CHECK_EQ(pool.blocks_per_page(), 256u);

    auto* first = pool.allocate();
    auto* second = pool.allocate();
    CHECK(first != nullptr);
    CHECK(second != nullptr);
    CHECK(first != second);
    CHECK(pool.is_allocated(first));
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(first) % 16, 0u);
    // The blocks are usable as memory, not just as links.
    *static_cast<std::uint64_t*>(second) = 0x1122334455667788ull;
    CHECK_EQ(*static_cast<std::uint64_t*>(second), 0x1122334455667788ull);

    CHECK(pool.release(first));
    CHECK_EQ(pool.release(first), false);  // duplicate frees cannot link the same block twice
    CHECK_EQ(pool.is_allocated(first), false);
    CHECK_EQ(pool.allocate(), first);
    CHECK(pool.is_allocated(first));
    CHECK_EQ(pool.blocks_in_use(), 2u);
}

TEST_CASE(fixed_pool_grows_page_by_page_until_the_reservation_ends)
{
    FixedPool pool({8, 2 * 4096});   // two pages, 512 eight-byte blocks each
    CHECK_EQ(pool.committed_pages(), 0u);

    std::vector<void*> blocks;
    for (std::size_t i = 0; i < 1024; ++i)
    {
        auto* block = pool.allocate();
        CHECK(block != nullptr);
        blocks.push_back(block);
    }
    CHECK_EQ(pool.committed_pages(), 2u);
    CHECK_EQ(pool.block_capacity(), 1024u);
    CHECK(pool.allocate() == nullptr);   // the whole reservation is committed and handed out

    std::set<void*> distinct(blocks.begin(), blocks.end());
    CHECK_EQ(distinct.size(), blocks.size());

    for (auto* block : blocks)
        CHECK(pool.release(block));
    CHECK_EQ(pool.blocks_in_use(), 0u);
    CHECK(pool.allocate() != nullptr);
}

TEST_CASE(fixed_pool_rejects_a_pointer_it_does_not_own)
{
    FixedPool pool({32, 0x1000});
    std::uint64_t onTheStack = 0;
    CHECK_EQ(pool.release(&onTheStack), false);
    CHECK_EQ(pool.owns(&onTheStack), false);

    auto* block = pool.allocate();
    CHECK(pool.owns(block));
    CHECK(pool.owns(static_cast<char*>(block) + 31));
    CHECK_EQ(pool.release(static_cast<char*>(block) + 31), false);
    CHECK(pool.release(block));
}

TEST_CASE(pooled_allocator_rounds_like_the_engine)
{
    // MemoryManager::Allocate raises anything up to 8 to 8, keeps eight-byte multiples, and rounds the rest to four.
    CHECK_EQ(PooledAllocator::round_size(0), 8u);
    CHECK_EQ(PooledAllocator::round_size(1), 8u);
    CHECK_EQ(PooledAllocator::round_size(8), 8u);
    CHECK_EQ(PooledAllocator::round_size(9), 12u);
    CHECK_EQ(PooledAllocator::round_size(12), 12u);
    CHECK_EQ(PooledAllocator::round_size(596), 596u);
    CHECK_EQ(PooledAllocator::round_size(597), 600u);
}

TEST_CASE(pooled_allocator_rounding_rejects_size_t_overflow)
{
    constexpr auto max = std::numeric_limits<std::size_t>::max();
    CHECK_EQ(PooledAllocator::round_size(max), max);
    CHECK_EQ(PooledAllocator::round_size(max - 1), max);
    CHECK_EQ(PooledAllocator::round_size(max - 3), max - 3);

    PooledAllocator allocator;
    CHECK_EQ(allocator.allocate(max), nullptr);
    CHECK_EQ(allocator.allocate(max - 1), nullptr);
}

TEST_CASE(pooled_allocator_routes_a_request_to_the_matching_pool)
{
    PooledAllocator allocator;

    // 9 rounds to 12, which has a pool exactly.
    auto* twelve = allocator.allocate(9);
    CHECK(twelve != nullptr);
    CHECK(allocator.from_pool(twelve));
    CHECK_EQ(allocator.size_of(twelve), 12u);

    // 60 has no pool of its own, but MemoryPool::GetPoolForSize rounds it to 64 and that pool exists.
    auto* rounded = allocator.allocate(60);
    CHECK(rounded != nullptr);
    CHECK(allocator.from_pool(rounded));
    CHECK_EQ(allocator.size_of(rounded), 64u);
    CHECK_EQ(allocator.pool_for(60)->block_size(), 64u);

    // 88 (TESObjectSTAT's reference size) rounds to 96, which is a pool.
    CHECK_EQ(allocator.pool_for(88)->block_size(), 96u);

    // 112 has no exact pool and no 16-byte neighbour; below 300 the engine stops after the 16-byte attempt.
    auto* unpooled = allocator.allocate(112);
    CHECK(unpooled != nullptr);
    CHECK_EQ(allocator.from_pool(unpooled), false);
    CHECK_EQ(allocator.size_of(unpooled), 112u);
    CHECK(allocator.pool_for(112) == nullptr);

    // Between 300 and 512 a 32-byte boundary is tried as well: 392 finds the 400-byte pool.
    CHECK_EQ(allocator.pool_for(392)->block_size(), 400u);

    // 512..575 use the 576-byte pool.
    CHECK_EQ(allocator.pool_for(520)->block_size(), 576u);

    auto* largest = allocator.allocate(596);
    CHECK(largest != nullptr);
    CHECK(allocator.from_pool(largest));
    CHECK_EQ(allocator.size_of(largest), 596u);

    CHECK(allocator.deallocate(twelve));
    CHECK(allocator.deallocate(rounded));
    CHECK(allocator.deallocate(unpooled));
    CHECK(allocator.deallocate(largest));
    CHECK_EQ(allocator.size_of(twelve), 0u);
}

TEST_CASE(pooled_allocator_spills_to_the_heap_when_a_pool_budget_is_spent)
{
    // MemoryManager::Allocate (0x00aa3e40) treats the pool as a budget: once its pages are handed out the request goes
    // to the general heap. A whole-master load depends on this; without it, load fails at 8,192 cells or 161,280 refs.
    const PoolSpec tiny[] = {{8, 4096}};   // one page: 512 eight-byte blocks
    PooledAllocator allocator(tiny, 1);

    std::vector<void*> live;
    for (int i = 0; i < 512; ++i)
    {
        auto* block = allocator.allocate(8);
        CHECK(block != nullptr);
        CHECK(allocator.from_pool(block));
        live.push_back(block);
    }
    CHECK_EQ(allocator.pool_for(8)->committed_pages(), 1u);

    // The page is spent, so the next request must come from the heap and still be a valid, sized, releasable block.
    auto* spilled = allocator.allocate(8);
    CHECK(spilled != nullptr);
    CHECK_EQ(allocator.from_pool(spilled), false);
    // HeapArena's smallest payload is 16, so size_of reports 16 for an eight-byte request (see heap_arena.hpp).
    CHECK_EQ(allocator.size_of(spilled), 16u);
    *static_cast<std::uint64_t*>(spilled) = 0x0123456789abcdefull;
    CHECK_EQ(*static_cast<std::uint64_t*>(spilled), 0x0123456789abcdefull);

    CHECK(allocator.deallocate(spilled));
    for (auto* block : live)
        CHECK(allocator.deallocate(block));
}

TEST_CASE(pooled_allocator_steadies_after_a_warm_up)
{
    // Allocation and release repeatedly at the same size must stop asking the system for pages.
    PooledAllocator allocator;
    auto* pool = allocator.pool_for(24);
    CHECK(pool != nullptr);

    std::vector<void*> live;
    for (std::size_t round = 0; round < 4; ++round)
    {
        for (std::size_t i = 0; i < 512; ++i)
        {
            auto* block = allocator.allocate(24);
            CHECK(block != nullptr);
            live.push_back(block);
        }
        for (auto* block : live)
            CHECK(allocator.deallocate(block));
        live.clear();
    }
    const auto settled = pool->committed_pages();
    CHECK(settled > 0u);

    for (std::size_t round = 0; round < 4; ++round)
    {
        for (std::size_t i = 0; i < 512; ++i)
            live.push_back(allocator.allocate(24));
        for (auto* block : live)
            allocator.deallocate(block);
        live.clear();
    }
    CHECK_EQ(pool->committed_pages(), settled);
}
