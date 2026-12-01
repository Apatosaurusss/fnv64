#include "fixed_pool.hpp"

#include <limits>

FixedPool::FixedPool(PoolSpec spec)
    : spec_(spec), pages_(spec.reserveBytes)
{
    // The reference carves at the block size because a free-list link is 4 bytes there. On x64 the link is 8 bytes, so
    // a 12-byte block would put an 8-byte pointer at 12, 24, 36 ... and leave every odd block 4-byte aligned. The
    // stride is rounded up to the link width; the block is still charged its requested size.
    stride_ = (spec_.blockSize + kAlignment - 1) & ~(kAlignment - 1);
    if (stride_ < kAlignment)
        stride_ = kAlignment;

    blocksPerPage_ = pages_.page_size() / stride_;
    if (blocksPerPage_ == 0)
        blocksPerPage_ = 1;

    const std::size_t reservedPages = pages_.page_size() ? pages_.capacity() / pages_.page_size() : 0;
    const std::size_t reservedBlocks = reservedPages * blocksPerPage_;
    allocatedBits_.resize((reservedBlocks + 63) / 64);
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

    // Push the page's blocks so the first allocation is the lowest address.
    for (std::size_t i = blocksPerPage_; i-- > 0;)
    {
        auto* block = reinterpret_cast<FreeBlock*>(page + i * stride_);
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
    std::size_t index = 0;
    if (!slot_index(block, index))
    {
        block->next = freeHead_;
        freeHead_ = block;
        ++freeCount_;
        return nullptr;
    }
    const auto bit = std::uint64_t{1} << (index % 64);
    auto& word = allocatedBits_[index / 64];
    if (word & bit)
    {
        block->next = freeHead_;
        freeHead_ = block;
        ++freeCount_;
        return nullptr;
    }
    word |= bit;
    return block;
}

bool FixedPool::release(void* block) noexcept
{
    std::size_t index = 0;
    if (!slot_index(block, index))
        return false;
    const auto bit = std::uint64_t{1} << (index % 64);
    auto& word = allocatedBits_[index / 64];
    if ((word & bit) == 0)
        return false;
    word &= ~bit;
    auto* node = static_cast<FreeBlock*>(block);
    node->next = freeHead_;
    freeHead_ = node;
    ++freeCount_;
    return true;
}

bool FixedPool::owns(const void* block) const noexcept
{
    if (!block || !pages_.base())
        return false;
    const auto base = reinterpret_cast<std::uintptr_t>(pages_.base());
    const auto address = reinterpret_cast<std::uintptr_t>(block);
    if (address < base)
        return false;
    // Pages are committed in order from the base, so the committed range is contiguous.
    return address - base < committedPages_ * pages_.page_size();
}

bool FixedPool::slot_index(const void* block, std::size_t& index) const noexcept
{
    if (!owns(block) || stride_ == 0 || pages_.page_size() == 0)
        return false;
    const auto base = reinterpret_cast<std::uintptr_t>(pages_.base());
    const auto address = reinterpret_cast<std::uintptr_t>(block);
    const auto offset = address - base;
    const auto pageOffset = offset % pages_.page_size();
    if (pageOffset >= blocksPerPage_ * stride_ || pageOffset % stride_ != 0)
        return false;
    index = (offset / pages_.page_size()) * blocksPerPage_ + pageOffset / stride_;
    return index / 64 < allocatedBits_.size();
}

bool FixedPool::is_allocated(const void* block) const noexcept
{
    std::size_t index = 0;
    if (!slot_index(block, index))
        return false;
    return (allocatedBits_[index / 64] & (std::uint64_t{1} << (index % 64))) != 0;
}

PooledAllocator::PooledAllocator() : PooledAllocator(kPoolSpecs, kPoolCount) {}

PooledAllocator::PooledAllocator(const PoolSpec* specs, std::size_t count)
    : heap_(512 * 1024 * 1024, 1024 * 1024)
{
    // The heap reserves address space and commits pages on demand, so the reservation is not resident memory. It has to
    // be this large because a whole master spills tens of megabytes of references and cells past their pool budgets.
    for (std::size_t i = 0; i < count; ++i)
    {
        auto* pool = new FixedPool(specs[i]);
        pools_.push_back(pool);
        if (specs[i].blockSize / 4 <= kLargestPooledSize / 4)
            by_size_[specs[i].blockSize / 4] = pool;
    }
}

PooledAllocator::~PooledAllocator()
{
    for (auto* pool : pools_)
        delete pool;
}

std::size_t PooledAllocator::round_size(std::size_t bytes) noexcept
{
    // MemoryManager::Allocate: anything up to 8 is raised to 8, an eight-byte multiple is kept, and the rest is
    // rounded up to four.
    if (bytes <= 8)
        return 8;
    if ((bytes & 7u) == 0)
        return bytes;
    // Do not let four-byte rounding wrap a huge request into a small pool allocation.
    if (bytes > std::numeric_limits<std::size_t>::max() - 3)
        return std::numeric_limits<std::size_t>::max();
    return (bytes + 3u) & ~std::size_t{3};
}

FixedPool* PooledAllocator::pool_for(std::size_t bytes) noexcept
{
    const auto rounded = round_size(bytes);
    if (rounded > kLargestPooledSize)
        return nullptr;

    // The fast path MemoryManager::Allocate takes first: an exact entry in the size table.
    if (FixedPool* exact = by_size_[rounded / 4])
        return exact;

    // MemoryPool::GetPoolForSize (0x00aa4960): round to 16, then (below 300 only) stop; between 300 and 512 try 32 as
    // well; between 512 and 576 use the 576-byte pool. Above that there is no pool.
    auto at = [this](std::size_t size) -> FixedPool* {
        return size <= kLargestPooledSize ? by_size_[size / 4] : nullptr;
    };
    if (rounded < 0x12c)
        return at((rounded + 15) & ~std::size_t{15});
    if (rounded < 0x200)
    {
        if (FixedPool* first = at((rounded + 15) & ~std::size_t{15}))
            return first;
        return at((rounded + 0x1f) & ~std::size_t{0x1f});
    }
    if (rounded < 0x240)
        return at(576);
    return nullptr;
}

void* PooledAllocator::allocate(std::size_t bytes) noexcept
{
    if (FixedPool* pool = pool_for(bytes))
        if (void* block = pool->allocate())
            return block;

    // The reference pool is a budget, not a limit: when its pages are spent MemoryManager::Allocate (0x00aa3e40)
    // hands the request to the general heap, which is why a whole master can be loaded without over-reserving pools.
    return heap_.allocate(round_size(bytes));
}

bool PooledAllocator::deallocate(void* memory) noexcept
{
    if (!memory)
        return false;
    for (auto* pool : pools_)
        if (pool->owns(memory))
            return pool->release(memory);
    return heap_.deallocate(memory);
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
            return pool->is_allocated(memory) ? pool->block_size() : 0;
    return heap_.size_of(memory);
}
