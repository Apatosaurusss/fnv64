#pragma once

#include "virtual_pages.hpp"

#include <limits>
#include <algorithm>
#include <new>
#include <type_traits>

// Storage operations from BSScrapArray's pointer specialization (0x006cfc20).
// The heap must outlive the array, and both belong to the same thread.
template <class Pointer>
class ScrapPointerArray
{
    static_assert(std::is_pointer_v<Pointer>);

public:
    explicit ScrapPointerArray(PageScratch& heap = thread_scrap_heap()) noexcept : heap_(heap) {}
    ~ScrapPointerArray() { heap_.deallocate(data_); }
    ScrapPointerArray(const ScrapPointerArray&) = delete;
    ScrapPointerArray& operator=(const ScrapPointerArray&) = delete;

    bool push_back(Pointer value)
    {
        if (size_ == capacity_ && !grow())
            return false;
        data_[size_++] = value;
        return true;
    }

    std::size_t size() const noexcept { return size_; }
    Pointer back() const noexcept { return data_[size_ - 1]; }
    Pointer operator[](std::size_t index) const noexcept { return data_[index]; }

private:
    bool grow()
    {
        constexpr auto maxCount = std::numeric_limits<std::size_t>::max() / sizeof(Pointer);
        if (capacity_ > maxCount / 2)
            return false;
        const std::size_t nextCapacity = capacity_ ? capacity_ * 2 : 16;
        auto* storage = heap_.allocate(nextCapacity * sizeof(Pointer), alignof(Pointer));
        if (!storage)
            return false;
        auto* next = ::new (storage) Pointer[nextCapacity];
        if (size_ != 0)
            std::copy_n(data_, size_, next);
        heap_.deallocate(data_);
        data_ = next;
        capacity_ = nextCapacity;
        return true;
    }

    PageScratch& heap_;
    Pointer* data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;
};
