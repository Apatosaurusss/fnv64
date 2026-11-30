#include "form_arena.hpp"

#include <new>

FormBase* FormArena::create(std::size_t bytes, Factory factory, void* user) noexcept
{
    if (!factory || bytes < sizeof(FormBase))
        return nullptr;
    void* memory = allocator_.allocate(bytes);
    if (!memory)
        return nullptr;

    FormBase* object = nullptr;
    try
    {
        object = factory(memory, user);
    }
    catch (...)
    {
        allocator_.deallocate(memory);
        return nullptr;
    }
    if (!object)
    {
        allocator_.deallocate(memory);
        return nullptr;
    }

    ++liveForms_;
    liveBytes_ += allocator_.size_of(object);
    peakBytes_ = liveBytes_ > peakBytes_ ? liveBytes_ : peakBytes_;
    return object;
}

FormBase* FormArena::reconstruct(FormBase* object, std::size_t bytes, Factory factory, void* user) noexcept
{
    if (!object || bytes < sizeof(FormBase))
        return nullptr;
    const std::size_t charged = allocator_.size_of(object);
    if (charged == 0 || bytes > charged)
        return nullptr;                     // no growth; the old object and its block are untouched
    void* memory = static_cast<void*>(object);
    object->~FormBase();
    FormBase* replacement = nullptr;
    if (factory)
    {
        try
        {
            replacement = factory(memory, user);
        }
        catch (...)
        {
            replacement = nullptr;
        }
    }
    // The factory must construct in the provided block. Anything else would leave the old block unaccounted and put a
    // foreign allocation behind this handle, so it is treated as a failed rebuild.
    if (replacement == static_cast<FormBase*>(memory))
        return replacement;
    allocator_.deallocate(memory);
    --liveForms_;
    liveBytes_ -= charged;
    return nullptr;
}

bool FormArena::destroy(FormBase* object) noexcept
{
    if (!object)
        return false;
    // Read the charged size while the block is still ours, then dispatch the destructor of the most derived type and
    // return the block to the same allocator that produced it.
    const std::size_t bytes = allocator_.size_of(object);
    // An explicit destructor call through a FormBase* IS a virtual call when the destructor is virtual, so the
    // most-derived destructor runs while the storage stays with the allocator.
    object->~FormBase();
    const bool released = allocator_.deallocate(object);

    --liveForms_;
    liveBytes_ -= bytes;
    return released;
}

std::size_t FormArena::bytes_of(const FormBase* object) const noexcept
{
    return object ? allocator_.size_of(object) : 0;
}

PooledAllocator& process_allocator() noexcept
{
    static PooledAllocator allocator;
    return allocator;
}
