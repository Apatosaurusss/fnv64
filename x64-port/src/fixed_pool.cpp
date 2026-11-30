#include "fixed_pool.hpp"

#include <cstdlib>
#include <cstring>

namespace
{
// The fallback block's header: the rounded size, then the caller's bytes. Eight bytes keeps the payload aligned.
struct FallbackHeader
{
    std::size_t size;
};
} // namespace

FixedPool::FixedPool(PoolSpec spec) noexcept : spec_(spec), pages_(spec.reserveBytes)
{
    // 0x1000 / blockSize, the engine's entries per page. The tail of a page is unusable when the size does not divide
    // it, which is why a 596-byte block wastes 520 bytes per page in the original too.
    blocksPerPage_ = pages_.page_size() / spec_.blockSize;
    if (blocksPerPage_ == 0)
        blocksPerPage_ = 1;
}

FixedPool::~FixedPool() = default;

bool FixedPool::grow() noexcept
{
    const std::size_t offset = committedPages_ * pages_.page_size();
    if (offset >= pages_.capacity())
        return false;
    auto* page = pages_.commit(offset, pages_.page_size());
    if (!page)
        return false;
    ++committedPages_;

    // Push the page's blocks in address order, so the first allocation is the lowest address.
    for (std::size_t i = blocksPerPage_; i-- > 0;)
    {
        auto* block = reinterpret_cast<FreeBlock*>(page + i * spec_.blockSize);
        block->next = freeHead_;
        freeHead_ = block;
        ++freeCount_;
    }
    return true;
}

void* FixedPool::allocate() noexcept
{
    if (!freeHead_ && !grow())
        return nullptr;
    FreeBlock* block = freeHead_;
    freeHead_ = block->next;
    --freeCount_;
    return block;
}

bool FixedPool::release(void* block) noexcept
{
    if (!owns(block))
        return false;
    auto* node = static_cast<FreeBlock*>(block);
    node->next = freeHead_;
    freeHead_ = node;
    ++freeCount_;
    return true;
}

bool FixedPool::owns(const void* block) const noexcept
{
    if (!block)
        return false;
    const auto* bytes = static_cast<const std::byte*>(block);
    // Pages are committed in order from the base, so the committed range is contiguous.
    return bytes >= pages_.base() && bytes < pages_.base() + committedPages_ * pages_.page_size();
}

PooledAllocator::PooledAllocator()
{
    for (std::size_t i = 0; i < kPoolCount; ++i)
    {
        auto* pool = new FixedPool(kPoolSpecs[i]);
        pools_.push_back(pool);
        by_size_[kPoolSpecs[i].blockSize / 4] = pool;
    }
}

PooledAllocator::~PooledAllocator()
{
    for (auto* pool : pools_)
        delete pool;
}

std::size_t PooledAllocator::round_size(std::size_t bytes) noexcept
{
    // MemoryManager::Allocate: an eight-byte multiple is kept, anything else is rounded up to four.
    return (bytes & 7u) == 0 ? bytes : (bytes + 3u) & ~std::size_t{3};
}

FixedPool* PooledAllocator::pool_for(std::size_t bytes) noexcept
{
    const auto rounded = round_size(bytes);
    if (rounded > kLargestPooledSize)
        return nullptr;
    return by_size_[rounded / 4];
}

void* PooledAllocator::allocate(std::size_t bytes) noexcept
{
    const auto rounded = round_size(bytes);
    if (auto* pool = rounded <= kLargestPooledSize ? by_size_[rounded / 4] : nullptr)
        return pool->allocate();

    auto* memory = static_cast<std::byte*>(std::malloc(sizeof(FallbackHeader) + (rounded ? rounded : 1)));
    if (!memory)
        return nullptr;
    reinterpret_cast<FallbackHeader*>(memory)->size = rounded;
    return memory + sizeof(FallbackHeader);
}

bool PooledAllocator::deallocate(void* memory) noexcept
{
    if (!memory)
        return false;
    if (from_pool(memory))
        return pool_for(size_of(memory))->release(memory);
    std::free(static_cast<std::byte*>(memory) - sizeof(FallbackHeader));
    return true;
}

bool PooledAllocator::from_pool(const void* memory) const noexcept
{
    if (!memory)
        return false;
    for (const auto* pool : pools_)
        if (pool->owns(memory))
            return true;
    return false;
}

std::size_t PooledAllocator::size_of(const void* memory) const noexcept
{
    if (!memory)
        return 0;
    for (const auto* pool : pools_)
        if (pool->owns(memory))
            return pool->block_size();
    const auto* header = reinterpret_cast<const FallbackHeader*>(static_cast<const std::byte*>(memory) -
                                                                sizeof(FallbackHeader));
    return header->size;
}
