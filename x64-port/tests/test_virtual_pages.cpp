#include "test_support.hpp"
#include "virtual_pages.hpp"
#include "scrap_array.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

#define NOMINMAX
#include <Windows.h>

TEST_CASE(virtual_pages_reports_a_page_aligned_reservation)
{
    VirtualPages pages(100 * 1024);
    CHECK(pages.page_size() >= 4096);
    CHECK_EQ(pages.page_size() % 4096, 0);
    CHECK(pages.capacity() >= 100 * 1024);
    CHECK_EQ(pages.capacity() % pages.page_size(), 0);
}

TEST_CASE(virtual_pages_commit_and_decommit_round_trip)
{
    VirtualPages pages(4 * 4096);
    const auto page = pages.page_size();
    auto* block = pages.commit(0, page);
    CHECK(block != nullptr);
    std::memset(block, 0xab, page);
    CHECK_EQ(static_cast<unsigned char>(block[0]), 0xab);
    CHECK(pages.decommit(0, page));

    // A fresh commit of the same range is zero-filled; the old contents are gone.
    auto* again = pages.commit(0, page);
    CHECK(again != nullptr);
    CHECK_EQ(static_cast<unsigned char>(again[page - 1]), 0);
}

TEST_CASE(virtual_pages_commit_above_four_gib)
{
    const std::uint64_t high = 0x100000000ull;   // 4 GiB
    VirtualPages pages(static_cast<std::size_t>(high) + 0x1000);
    const auto page = pages.page_size();
    auto* low = pages.commit(0, page);
    auto* upper = pages.commit(static_cast<std::size_t>(high), page);
    CHECK(low != nullptr);
    CHECK(upper != nullptr);
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(upper) - reinterpret_cast<std::uintptr_t>(low), high);

    std::memset(upper, 0x5a, page);
    CHECK(pages.decommit(static_cast<std::size_t>(high), page));
    CHECK_EQ(static_cast<unsigned char>(low[0]), 0);   // the low page is untouched by the high decommit

    auto* recommitted = pages.commit(static_cast<std::size_t>(high), page);
    CHECK(recommitted != nullptr);
    CHECK_EQ(static_cast<unsigned char>(recommitted[0]), 0);
}

TEST_CASE(virtual_pages_reject_invalid_ranges)
{
    VirtualPages pages(2 * 4096);
    const auto page = pages.page_size();
    CHECK_EQ(pages.commit(0, 0), nullptr);
    CHECK_EQ(pages.commit(1, page), nullptr);
    CHECK_EQ(pages.commit(0, page + 1), nullptr);
    CHECK_EQ(pages.commit(pages.capacity(), page), nullptr);
    CHECK_EQ(pages.commit(0, pages.capacity() + page), nullptr);
    CHECK_EQ(pages.decommit(0, 1), false);
}

TEST_CASE(page_scratch_honours_alignment_and_reuses_freed_space)
{
    auto& heap = thread_scrap_heap();
    const std::size_t alignment = 1 << 20;   // 1 MiB
    void* first = heap.allocate(4096, alignment);
    CHECK(first != nullptr);
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(first) % alignment, 0);
    std::memset(first, 0x11, 4096);

    void* second = heap.allocate(4096, alignment);
    CHECK(second != nullptr);
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(second) % alignment, 0);
    CHECK(second != first);

    // Releasing out of order keeps the earlier block valid, and the space becomes reusable.
    heap.deallocate(first);
    heap.deallocate(second);
    void* reused = heap.allocate(4096, alignment);
    CHECK(reused != nullptr);
    CHECK_EQ(reused, first);
    heap.deallocate(reused);
}

TEST_CASE(page_scratch_rejects_bad_requests)
{
    auto& heap = thread_scrap_heap();
    CHECK_EQ(heap.allocate(0, 4096), nullptr);
    CHECK_EQ(heap.allocate(4096, 0), nullptr);
    CHECK_EQ(heap.allocate(4096, 3), nullptr);           // not a power of two
    CHECK_EQ(heap.allocate(64ull << 20, 4096), nullptr); // larger than the reservation
}

TEST_CASE(scrap_pointer_array_preserves_pointers_across_growth)
{
    PageScratch heap(64 * 1024);
    auto* start = heap.allocate(1, 1);
    CHECK(start != nullptr);
    heap.deallocate(start);
    {
        int values[65]{};
        ScrapPointerArray<int*> pointers(heap);
        for (auto& value : values)
            CHECK(pointers.push_back(&value));
        CHECK_EQ(pointers.size(), 65u);
        for (std::size_t i = 0; i < pointers.size(); ++i)
            CHECK_EQ(pointers[i], &values[i]);
    }
    auto* reused = heap.allocate(1, 1);
    CHECK_EQ(reused, start);
}

TEST_CASE(scrap_pointer_array_keeps_entries_when_growth_fails)
{
    PageScratch heap(4096);
    ScrapPointerArray<int*> pointers(heap);
    int values[512]{};
    std::size_t count = 0;
    while (count < 512 && pointers.push_back(&values[count]))
        ++count;
    CHECK(count > 0);
    CHECK(count < 512);
    CHECK_EQ(pointers.size(), count);
    CHECK_EQ(pointers.push_back(nullptr), false);
    for (std::size_t i = 0; i < count; ++i)
        CHECK_EQ(pointers[i], &values[i]);
}

TEST_CASE(page_scratch_trims_capped_reservation_to_initial_commit)
{
    constexpr std::size_t initialCommit = 64 * 1024;
    PageScratch heap(96 * 1024);
    auto* block = static_cast<std::byte*>(heap.allocate(80 * 1024, 1));
    CHECK(block != nullptr);
    auto* tail = block + initialCommit;
    MEMORY_BASIC_INFORMATION region{};
    CHECK(VirtualQuery(tail, &region, sizeof(region)) != 0);
    CHECK_EQ(region.State, MEM_COMMIT);

    heap.deallocate(block);
    CHECK(VirtualQuery(block, &region, sizeof(region)) != 0);
    CHECK_EQ(region.State, MEM_COMMIT);
    CHECK_EQ(region.RegionSize, initialCommit);
    CHECK(VirtualQuery(tail, &region, sizeof(region)) != 0);
    CHECK_EQ(region.State, MEM_RESERVE);
}
