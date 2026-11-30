#include "fixed_pool.hpp"
#include "test_support.hpp"

#include <cstdint>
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

TEST_CASE(fixed_pool_reuses_the_last_freed_block)
{
    FixedPool pool({16, 0x1000});   // one page, 256 blocks
    CHECK_EQ(pool.blocks_per_page(), 256u);

    auto* first = pool.allocate();
    auto* second = pool.allocate();
    CHECK(first != nullptr);
    CHECK(second != nullptr);
    CHECK(first != second);
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(first) % 16, 0u);
    // The blocks are usable as memory, not just as links.
    *static_cast<std::uint64_t*>(second) = 0x1122334455667788ull;
    CHECK_EQ(*static_cast<std::uint64_t*>(second), 0x1122334455667788ull);

    CHECK(pool.release(first));
    CHECK_EQ(pool.allocate(), first);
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
}

TEST_CASE(pooled_allocator_rounds_like_the_engine)
{
    // MemoryManager::Allocate keeps eight-byte multiples and rounds everything else up to four.
    CHECK_EQ(PooledAllocator::round_size(0), 0u);
    CHECK_EQ(PooledAllocator::round_size(1), 4u);
    CHECK_EQ(PooledAllocator::round_size(8), 8u);
    CHECK_EQ(PooledAllocator::round_size(9), 12u);
    CHECK_EQ(PooledAllocator::round_size(12), 12u);
    CHECK_EQ(PooledAllocator::round_size(596), 596u);
    CHECK_EQ(PooledAllocator::round_size(597), 600u);
}

TEST_CASE(pooled_allocator_routes_a_request_to_the_matching_pool)
{
    PooledAllocator allocator;

    // 9 rounds to 12, which has a pool; 60 rounds to 60, which the shipped table does not contain.
    auto* twelve = allocator.allocate(9);
    CHECK(twelve != nullptr);
    CHECK(allocator.from_pool(twelve));
    CHECK_EQ(allocator.size_of(twelve), 12u);

    auto* unpooled = allocator.allocate(60);
    CHECK(unpooled != nullptr);
    CHECK_EQ(allocator.from_pool(unpooled), false);
    // MemoryManager rounds to 4, then AbstractHeap rounds again to its 8-byte alignment, so 60 is charged 64.
    CHECK_EQ(allocator.size_of(unpooled), 64u);

    auto* largest = allocator.allocate(596);
    CHECK(largest != nullptr);
    CHECK(allocator.from_pool(largest));
    CHECK_EQ(allocator.size_of(largest), 596u);
    CHECK_EQ(allocator.pool_for(596)->block_size(), 596u);
    CHECK(allocator.pool_for(60) == nullptr);

    CHECK(allocator.deallocate(twelve));
    CHECK(allocator.deallocate(unpooled));
    CHECK(allocator.deallocate(largest));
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
