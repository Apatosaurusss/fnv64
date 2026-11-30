#pragma once

#include <cstddef>

#include "fixed_pool.hpp"
#include "form_base.hpp"

// Storage for forms: allocates through the engine's allocation path, constructs in place, and destroys through the
// object's virtual destructor. It owns bytes, not identity.
//
// The engine had no placement-new path: every form was `new T`, which reached MemoryManager::Allocate with sizeof(T).
// PooledAllocator is that same routing (fixed pools first, then the heap), so the arena is the engine's allocator with
// a different address space.
class FormArena
{
public:
    // memory is at least `bytes` wide and aligned for FormBase; user is passed straight through. A factory may throw
    // (a form's strings are not POD); create catches, releases the block and returns null.
    using Factory = FormBase* (*)(void* memory, void* user);

    explicit FormArena(PooledAllocator& allocator) noexcept : allocator_(allocator) {}
    FormArena(const FormArena&) = delete;
    FormArena& operator=(const FormArena&) = delete;

    // Null when the allocation fails, or when the factory declines or throws (the block is released in both cases).
    FormBase* create(std::size_t bytes, Factory factory, void* user) noexcept;
    // Reuses object's charged block: virtual destructor, then the factory constructs the replacement there. Refuses
    // when object is null, bytes is below FormBase, or bytes exceeds the charged size (nothing is touched). A null,
    // declining or throwing factory releases the block and returns null.
    FormBase* reconstruct(FormBase* object, std::size_t bytes, Factory factory, void* user) noexcept;
    // Runs the virtual destructor and returns the block. False for null; the caller must not use the pointer after.
    bool destroy(FormBase* object) noexcept;

    // The charged size, which for a pooled block is the pool's block size.
    std::size_t bytes_of(const FormBase* object) const noexcept;

    PooledAllocator& allocator() noexcept { return allocator_; }
    const PooledAllocator& allocator() const noexcept { return allocator_; }

    std::size_t live_forms() const noexcept { return liveForms_; }
    std::size_t live_bytes() const noexcept { return liveBytes_; }
    std::size_t peak_bytes() const noexcept { return peakBytes_; }

private:
    PooledAllocator& allocator_;
    std::size_t liveForms_ = 0;
    std::size_t liveBytes_ = 0;
    std::size_t peakBytes_ = 0;
};

// The engine has one MemoryManager (0x011f6238); this is its counterpart. Constructed on first use.
PooledAllocator& process_allocator() noexcept;
