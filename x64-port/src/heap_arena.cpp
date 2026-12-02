#include "heap_arena.hpp"

#include <algorithm>

namespace
{
// Index of the lowest set bit. The engine used sub-bucket counters; a bitmap needs only this, and a de Bruijn table
// keeps it portable instead of depending on an instruction-set extension.
std::size_t lowest_set_bit(std::uint64_t bits) noexcept
{
    static constexpr unsigned char table[64] = {
        0,  1,  2,  53, 3,  7,  54, 27, 4,  38, 41, 8,  34, 55, 48, 28, 62, 5,  39, 46, 44, 42, 22, 9,
        24, 35, 59, 56, 49, 18, 29, 11, 63, 52, 6,  26, 37, 40, 33, 47, 61, 45, 43, 21, 23, 58, 17, 10,
        51, 25, 36, 32, 60, 20, 57, 16, 50, 31, 19, 15, 30, 14, 13, 12,
    };
    return table[((bits & (~bits + 1)) * 0x022fdd63cc95386dull) >> 58];
}
} // namespace

HeapArena::HeapArena(std::size_t reserveBytes, std::size_t initialBytes) noexcept
    : pages_(reserveBytes)
{
    reserve_ = pages_.capacity();
    page_ = pages_.page_size() ? pages_.page_size() : 4096;
    if (reserve_ == 0)
        return;

    initial_ = std::min(std::max(initialBytes, page_), reserve_);
    const std::size_t initialRemainder = initial_ % page_;
    if (initialRemainder)
    {
        const std::size_t padding = page_ - initialRemainder;
        initial_ = padding > reserve_ - initial_ ? reserve_ : initial_ + padding;
    }

    if (!pages_.commit(0, initial_))
        return;
    extent_ = initial_;
}

HeapArena::~HeapArena() = default;

std::size_t HeapArena::payload_of(const Header* header) noexcept
{
    return header->sizeAndFlags & kPayloadMask;
}

std::size_t HeapArena::total_of(const Header* header) noexcept
{
    return payload_of(header) + kHeaderSize;
}

HeapArena::Header* HeapArena::next_of(Header* header) noexcept
{
    return reinterpret_cast<Header*>(reinterpret_cast<std::byte*>(header) + total_of(header));
}

std::size_t HeapArena::bucket_of(std::size_t payload) noexcept
{
    const std::size_t bucket = payload / kAlignment - 1;
    return bucket < kBucketCount ? bucket : kBucketCount;
}

void HeapArena::mark_non_empty(std::size_t bucket) noexcept
{
    if (bucket < kBucketCount)
        bucketBits_[bucket / 64] |= std::uint64_t{1} << (bucket % 64);
}

void HeapArena::insert_free(Header* block) noexcept
{
    block->sizeAndFlags |= kFreeFlag;
    auto* node = reinterpret_cast<FreeNode*>(reinterpret_cast<std::byte*>(block) + kHeaderSize);
    node->next = nullptr;
    node->previous = nullptr;

    const std::size_t bucket = bucket_of(payload_of(block));
    FreeNode** list = bucket < kBucketCount ? &buckets_[bucket] : &large_;
    node->next = *list;
    if (*list)
        (*list)->previous = node;
    *list = node;
    mark_non_empty(bucket);
}

void HeapArena::remove_free(Header* block) noexcept
{
    auto* node = reinterpret_cast<FreeNode*>(reinterpret_cast<std::byte*>(block) + kHeaderSize);
    const std::size_t bucket = bucket_of(payload_of(block));
    FreeNode** list = bucket < kBucketCount ? &buckets_[bucket] : &large_;

    if (node->previous)
        node->previous->next = node->next;
    else
        *list = node->next;
    if (node->next)
        node->next->previous = node->previous;
    block->sizeAndFlags &= ~kFreeFlag;
}

HeapArena::Header* HeapArena::find_free(std::size_t payload) noexcept
{
    const std::size_t first = payload / kAlignment - 1;

    // The bitmap answers "which bucket has a block at least this big" in one scan of the 16 words.
    if (first < kBucketCount)
    {
        for (std::size_t word = first / 64; word < kBucketCount / 64; ++word)
        {
            std::uint64_t bits = bucketBits_[word];
            if (word == first / 64)
                bits &= ~std::uint64_t{0} << (first % 64);
            while (bits)
            {
                const auto bit = lowest_set_bit(bits);
                const std::size_t bucket = word * 64 + bit;
                if (FreeNode* node = buckets_[bucket])
                    return reinterpret_cast<Header*>(reinterpret_cast<std::byte*>(node) - kHeaderSize);
                // The bit can outlive its list when the last block of a bucket is removed.
                bucketBits_[word] &= ~(std::uint64_t{1} << bit);
                bits &= bits - 1;
            }
        }
    }

    // Large blocks are a first-fit list because their sizes vary.
    for (FreeNode* node = large_; node; node = node->next)
    {
        auto* block = reinterpret_cast<Header*>(reinterpret_cast<std::byte*>(node) - kHeaderSize);
        if (payload_of(block) >= payload)
            return block;
    }
    return nullptr;
}

bool HeapArena::grow(std::size_t needed) noexcept
{
    if (needed > std::numeric_limits<std::size_t>::max() - used_)
        return false;
    const std::size_t required = used_ + needed;
    if (required <= extent_)
        return true;
    if (required > reserve_)
        return false;

    std::size_t target = required;
    const std::size_t remainder = target % page_;
    if (remainder)
    {
        const std::size_t padding = page_ - remainder;
        target = padding > reserve_ - target ? reserve_ : target + padding;
    }
    if (!pages_.commit(extent_, target - extent_))
        return false;
    extent_ = target;
    return true;
}

std::size_t HeapArena::largest_free_block() const noexcept
{
    for (std::size_t bucket = kBucketCount; bucket-- > 0;)
    {
        std::size_t largest = 0;
        for (const FreeNode* node = buckets_[bucket]; node; node = node->next)
        {
            auto* block = reinterpret_cast<const Header*>(reinterpret_cast<const std::byte*>(node) - kHeaderSize);
            largest = std::max(largest, payload_of(block));
        }
        if (largest)
            return largest;
    }
    std::size_t largest = 0;
    for (const FreeNode* node = large_; node; node = node->next)
    {
        auto* block = reinterpret_cast<const Header*>(reinterpret_cast<const std::byte*>(node) - kHeaderSize);
        largest = std::max(largest, payload_of(block));
    }
    return largest;
}

void* HeapArena::allocate(std::size_t bytes) noexcept
{
    if (bytes > kPayloadMask - (kAlignment - 1))
        return nullptr;
    std::size_t payload = bytes <= kMinimumBlock ? kMinimumBlock : (bytes + kAlignment - 1) & ~(kAlignment - 1);
    if (payload > kPayloadMask)
        return nullptr;

    if (Header* block = find_free(payload))
    {
        const std::size_t available = payload_of(block);
        remove_free(block);
        // A split leaves a free block behind, so the remainder must cover its own header and two links.
        if (available >= payload && available - payload >= kHeaderSize + kMinimumSplit)
        {
            auto* remainder = reinterpret_cast<Header*>(reinterpret_cast<std::byte*>(block) + kHeaderSize + payload);
            remainder->previous = block;
            remainder->sizeAndFlags = available - payload - kHeaderSize;
            block->sizeAndFlags = payload | (block->sizeAndFlags & kFlagMask);

            if (block == tail_)
                tail_ = remainder;
            else
                next_of(remainder)->previous = remainder;
            insert_free(remainder);
        }
        highWater_ = std::max(highWater_, used_);
        return reinterpret_cast<std::byte*>(block) + kHeaderSize;
    }

    const std::size_t total = payload + kHeaderSize;
    if (!grow(total))
        return nullptr;

    auto* block = reinterpret_cast<Header*>(pages_.base() + used_);
    block->previous = tail_;
    block->sizeAndFlags = payload;
    if (!head_)
        head_ = block;
    tail_ = block;
    used_ += total;
    highWater_ = std::max(highWater_, used_);
    return reinterpret_cast<std::byte*>(block) + kHeaderSize;
}

bool HeapArena::deallocate(void* memory) noexcept
{
    Header* block = find_block(memory);
    if (!block)
        return false;
    if (block->sizeAndFlags & kFreeFlag)
        return false;

    // Coalesce with the following block first, then with the previous one, as MergeFreeBlocks does. used_ does not
    // change: the absorbed block's header becomes payload of the survivor, so the chain still covers the same bytes.
    Header* next = block == tail_ ? nullptr : next_of(block);
    if (next && (next->sizeAndFlags & kFreeFlag))
    {
        remove_free(next);
        block->sizeAndFlags = (payload_of(block) + kHeaderSize + payload_of(next)) |
                              (block->sizeAndFlags & kFlagMask);
        if (next == tail_)
            tail_ = block;
        else
            next_of(block)->previous = block;
    }

    if (Header* previous = block->previous)
    {
        if (previous->sizeAndFlags & kFreeFlag)
        {
            remove_free(previous);
            previous->sizeAndFlags = (payload_of(previous) + kHeaderSize + payload_of(block)) |
                                     (previous->sizeAndFlags & kFlagMask);
            if (block == tail_)
                tail_ = previous;
            else
                next_of(previous)->previous = previous;
            block = previous;
        }
    }

    insert_free(block);

    // CleanEnd: give back every free block at the tail, then decommit pages above the initial commit.
    while (tail_ && (tail_->sizeAndFlags & kFreeFlag))
    {
        remove_free(tail_);
        used_ -= total_of(tail_);
        tail_ = tail_->previous;
        if (!tail_)
            head_ = nullptr;
    }
    release_pages();
    return true;
}

void HeapArena::release_pages() noexcept
{
    if (extent_ <= initial_)
        return;
    std::size_t needed = used_;
    const std::size_t remainder = needed % page_;
    if (remainder)
    {
        const std::size_t padding = page_ - remainder;
        needed = padding > reserve_ - needed ? reserve_ : needed + padding;
    }
    needed = std::max(initial_, needed);
    if (needed >= extent_)
        return;
    if (!pages_.decommit(needed, extent_ - needed))
        return;
    extent_ = needed;
}

bool HeapArena::owns(const void* memory) const noexcept
{
    if (!memory || !pages_.base())
        return false;
    const auto base = reinterpret_cast<std::uintptr_t>(pages_.base());
    const auto address = reinterpret_cast<std::uintptr_t>(memory);
    if (address < base)
        return false;
    const auto offset = address - base;
    return offset >= kHeaderSize && offset < used_;
}

HeapArena::Header* HeapArena::find_block(const void* memory) const noexcept
{
    if (!owns(memory))
        return nullptr;
    const auto address = reinterpret_cast<std::uintptr_t>(memory);
    for (Header* block = head_; block;)
    {
        const auto payload = reinterpret_cast<std::uintptr_t>(block) + kHeaderSize;
        if (payload == address)
            return block;
        if (block == tail_)
            break;
        block = next_of(block);
    }
    return nullptr;
}

bool HeapArena::check_chain() const noexcept
{
    std::size_t sum = 0;
    const Header* block = head_;
    const Header* last = nullptr;
    while (block)
    {
        sum += total_of(block);
        last = block;
        if (block == tail_)
            break;
        block = next_of(const_cast<Header*>(block));
    }
    return sum == used_ && last == tail_ &&
           (!tail_ || next_of(const_cast<Header*>(tail_)) == reinterpret_cast<const Header*>(pages_.base() + used_));
}

std::size_t HeapArena::size_of(const void* memory) const noexcept
{
    const Header* block = find_block(memory);
    if (!block || (block->sizeAndFlags & kFreeFlag))
        return 0;
    return payload_of(block);
}
