#include <cstdio>
#include <cstring>

#ifdef FNV_SCRAP_REFERENCE
#include "scrap_reference_slice.hpp"

static ScrapHeapManager* manager;
ScrapHeapManager& ScrapHeapManager::Instance() { return *manager; }
void ScrapHeapManager::ReleaseBufferContents(char* base, unsigned int offset, unsigned int size)
{
    VirtualAlloc(base + offset, size, 0x1000, 4);
}
void ScrapHeapManager::FreeTailOfBlock(char* base, unsigned int offset, unsigned int size)
{
    VirtualFree(base + offset - size, size, 0x4000);
}

class Heap
{
    union
    {
        FUN_00aa54a0_s allocation;
        SHStub release;
    } state;
public:
    Heap()
    {
        // Only the initial reservation and OS page calls are supplied by the driver.
        state.allocation.pBase = static_cast<char*>(VirtualAlloc(0, 0x800000u, 0x2000u, 4u));
        state.allocation.pCurrent = state.allocation.pBase;
        state.allocation.pCommitEnd = state.allocation.pBase + 0x10000;
        state.allocation.pLast = 0;
        VirtualAlloc(state.allocation.pBase, 0x10000u, 0x1000u, 4u);
    }
    ~Heap() { VirtualFree(state.allocation.pBase, 0, 0x8000); }
    void* allocate(unsigned size, unsigned alignment)
    {
        return state.allocation.ScrapHeap_Allocate(size, alignment);
    }
    void deallocate(void* value) { state.release.ScrapHeap_Deallocate(value); }
    unsigned committed(const void*) const
    {
        return static_cast<unsigned>(state.allocation.pCommitEnd - state.allocation.pBase);
    }
};
#else
#define NOMINMAX
#include <Windows.h>
#include "virtual_pages.hpp"
class Heap : public PageScratch
{
public:
    Heap() : PageScratch(0x800000) {}
    std::size_t committed(const void* first) const
    {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(first, &region, sizeof(region)) || region.State != MEM_COMMIT)
            return 0;
        return region.RegionSize;
    }
};
#endif

int main()
{
#ifdef FNV_SCRAP_REFERENCE
    // The stubbed manager methods never read manager state.
    ScrapHeapManager instance = {};
    manager = &instance;
#endif
    Heap heap;
    unsigned char* first = static_cast<unsigned char*>(heap.allocate(32, 16));
    unsigned char* second = static_cast<unsigned char*>(heap.allocate(96 * 1024, 16));
    unsigned char* third = static_cast<unsigned char*>(heap.allocate(160 * 1024, 16));
    if (!first || !second || !third)
        return 1;
    std::memset(second, 0x5a, 96 * 1024);
    std::memset(third, 0xa5, 160 * 1024);
    const std::size_t peak = heap.committed(first);
    heap.deallocate(first);
    const bool preserved = second[0] == 0x5a && third[0] == 0xa5;
    std::printf("out-of-order free preserves live buffers: %d\n", preserved);
    heap.deallocate(third);
    const std::size_t afterTail = heap.committed(first);
    heap.deallocate(second);
    const std::size_t afterEmpty = heap.committed(first);
    void* reused = heap.allocate(32, 16);
    std::printf("tail rewind reuses first allocation: %d\n", reused == first);
    void* regrown = heap.allocate(400 * 1024, 16);
    std::printf("commit regrowth succeeds: %d\n", regrown != 0);
    const bool pagesMatch = peak == 512 * 1024 && afterTail == 256 * 1024 &&
                            afterEmpty == 128 * 1024 && heap.committed(first) == peak;
    std::printf("commit shrinks by half twice and returns to peak: %d\n", pagesMatch);
    return preserved && reused == first && regrown && pagesMatch ? 0 : 1;
}
