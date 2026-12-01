#include "heap_arena.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <random>
#include <vector>

TEST_CASE(heap_arena_aligns_and_rounds_like_base_allocate)
{
    HeapArena heap(64 * 1024, 4096);
    CHECK_EQ(heap.committed_bytes(), 4096u);

    auto* one = heap.allocate(1);
    CHECK(one != nullptr);
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(one) % 8, 0u);
    CHECK_EQ(heap.size_of(one), 16u);       // the smallest payload that can hold a free-list link

    auto* seventeen = heap.allocate(17);
    CHECK_EQ(heap.size_of(seventeen), 24u); // (17 + 7) & ~7

    CHECK_EQ(heap.size_of(nullptr), 0u);
    std::uint64_t foreign = 0;
    CHECK_EQ(heap.owns(&foreign), false);
    CHECK(heap.check_chain());
}

TEST_CASE(heap_arena_splits_a_free_block)
{
    HeapArena heap(64 * 1024, 4096);
    auto* large = heap.allocate(1024);
    CHECK_EQ(heap.size_of(large), 1024u);
    const auto committed = heap.committed_bytes();
    CHECK(heap.deallocate(large));
    CHECK(heap.check_chain());

    auto* small = heap.allocate(64);
    CHECK_EQ(heap.size_of(small), 64u);
    // The remainder was kept as a free block, so the chain did not have to grow.
    CHECK_EQ(heap.committed_bytes(), committed);
    CHECK(heap.check_chain());
}

TEST_CASE(heap_arena_does_not_leave_a_remainder_that_cannot_link)
{
    // A 784-byte block asked for 768 leaves 16 bytes of slack, which is exactly one header: there is no room for a
    // free block behind it, so the whole block is handed out instead of splitting.
    HeapArena heap(64 * 1024, 4096);
    auto* first = heap.allocate(784);
    CHECK_EQ(heap.size_of(first), 784u);
    auto* guard = heap.allocate(64);
    CHECK(heap.deallocate(first));
    CHECK(heap.check_chain());

    auto* reused = heap.allocate(768);
    CHECK_EQ(reused, first);
    CHECK_EQ(heap.size_of(reused), 784u);   // no split, so the caller gets the slack
    CHECK(heap.deallocate(guard));
    CHECK(heap.check_chain());
}

TEST_CASE(heap_arena_coalesces_neighbouring_free_blocks)
{
    HeapArena heap(64 * 1024, 4096);
    auto* first = heap.allocate(64);
    auto* second = heap.allocate(64);
    auto* third = heap.allocate(64);
    auto* guard = heap.allocate(64);   // keeps the merged block off the tail, so it stays a free block
    CHECK_EQ(heap.committed_bytes(), 4096u);

    CHECK(heap.deallocate(first));
    CHECK(heap.deallocate(second));
    CHECK(heap.deallocate(third));

    // Three 64-byte payloads with two headers between them merge into one block. The x64 header is a full pointer plus
    // flags, so it is 16 bytes where the engine's was 8: 64 + 16 + 64 + 16 + 64.
    CHECK_EQ(heap.largest_free_block(), 224u);
    auto* merged = heap.allocate(224);
    CHECK(merged != nullptr);
    CHECK_EQ(heap.size_of(merged), 224u);
    CHECK_EQ(heap.committed_bytes(), 4096u);
    CHECK(heap.check_chain());

    CHECK(heap.deallocate(guard));
    CHECK(heap.check_chain());
}

TEST_CASE(heap_arena_gives_the_free_tail_back_to_the_reservation)
{
    HeapArena heap(1024 * 1024, 4096);
    CHECK_EQ(heap.committed_bytes(), 4096u);

    std::vector<void*> blocks;
    for (int i = 0; i < 50; ++i)
        blocks.push_back(heap.allocate(4096));
    CHECK(heap.committed_bytes() > 4096u);
    CHECK(heap.high_water_bytes() >= heap.committed_bytes() / 2);
    CHECK(heap.check_chain());

    // Freeing in any order coalesces the whole chain, and CleanEnd returns every page above the initial commit.
    for (auto* block : blocks)
        CHECK(heap.deallocate(block));
    CHECK_EQ(heap.committed_bytes(), 4096u);
    CHECK_EQ(heap.largest_free_block(), 0u);
    CHECK(heap.check_chain());
}

TEST_CASE(heap_arena_stops_at_the_reservation)
{
    HeapArena heap(64 * 1024, 4096);
    std::vector<void*> blocks;
    while (true)
    {
        auto* block = heap.allocate(4096);
        if (!block)
            break;
        CHECK_EQ(reinterpret_cast<std::uintptr_t>(block) % 8, 0u);
        blocks.push_back(block);
    }
    CHECK_EQ(blocks.empty(), false);
    CHECK(heap.committed_bytes() <= 64 * 1024u);
    CHECK_EQ(heap.allocate(4096), nullptr);   // nothing left that could hold another block of this size
    CHECK(heap.check_chain());
    for (auto* block : blocks)
        CHECK(heap.deallocate(block));
    CHECK_EQ(heap.committed_bytes(), 4096u);
}

TEST_CASE(heap_arena_accepts_payloads_above_the_x86_28_bit_limit)
{
    constexpr std::size_t largePayload = (std::size_t{1} << 28) + 8;
    HeapArena heap(largePayload + 1024 * 1024, 4096);
    auto* block = heap.allocate(largePayload);
    CHECK(block != nullptr);
    CHECK_EQ(heap.size_of(block), largePayload);
    CHECK(heap.check_chain());
    CHECK(heap.deallocate(block));
    CHECK_EQ(heap.committed_bytes(), heap.initial_bytes());
    CHECK(heap.check_chain());
}

TEST_CASE(heap_arena_rejects_a_pointer_it_does_not_own)
{
    HeapArena heap(64 * 1024, 4096);
    std::uint64_t onTheStack = 0;
    CHECK_EQ(heap.deallocate(&onTheStack), false);

    auto* block = heap.allocate(32);
    CHECK(heap.owns(block));
    CHECK(heap.deallocate(block));
    CHECK_EQ(heap.deallocate(block), false);   // double free is refused, not silently accepted
    CHECK(heap.check_chain());
}

TEST_CASE(heap_arena_rejects_interior_and_stale_payload_pointers)
{
    HeapArena heap(64 * 1024, 4096);
    auto* block = static_cast<std::uint8_t*>(heap.allocate(32));
    CHECK(block != nullptr);
    CHECK(heap.owns(block + 1));  // inside reserved heap range, but not an allocation start
    CHECK_EQ(heap.deallocate(block + 1), false);
    CHECK_EQ(heap.size_of(block + 1), 0u);
    CHECK_EQ(heap.size_of(block), 32u);
    CHECK(heap.check_chain());

    CHECK(heap.deallocate(block));
    CHECK_EQ(heap.size_of(block), 0u);
    CHECK(heap.check_chain());
}

TEST_CASE(heap_arena_survives_a_random_workload)
{
    HeapArena heap(64 * 1024 * 1024, 64 * 1024);
    std::mt19937 generator(0x5eed1234u);
    std::vector<std::pair<void*, std::size_t>> live;
    std::size_t operations = 0;

    for (int step = 0; step < 40000; ++step)
    {
        if (live.empty() || (generator() & 1u) == 0)
        {
            const std::size_t bytes = 8 + generator() % 2048;
            auto* block = heap.allocate(bytes);
            CHECK(block != nullptr);
            CHECK_EQ(reinterpret_cast<std::uintptr_t>(block) % 8, 0u);
            CHECK(heap.size_of(block) >= bytes);
            // The payload must be writable end to end; a split that overlapped would trip this.
            auto* bytesOut = static_cast<std::uint8_t*>(block);
            bytesOut[0] = 0xa5;
            bytesOut[heap.size_of(block) - 1] = 0x5a;
            live.emplace_back(block, bytes);
            ++operations;
        }
        else
        {
            const std::size_t index = generator() % live.size();
            CHECK(heap.deallocate(live[index].first));
            live[index] = live.back();
            live.pop_back();
            ++operations;
        }
        CHECK(heap.check_chain());
    }
    CHECK(operations > 30000u);

    for (const auto& entry : live)
        CHECK(heap.deallocate(entry.first));
    CHECK_EQ(heap.committed_bytes(), heap.initial_bytes());
    CHECK(heap.check_chain());
}
