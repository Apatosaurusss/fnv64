#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "form_arena.hpp"
#include "form_store.hpp"

// The engine's form lifecycle over the port's index and arena.
//
// Identity and lifetime mirror the engine: the index is only a lookup, a form is created with a FormID, and deletion
// is explicit and caller-driven. Storage belongs to the arena, which is the part the engine could not give us.
class FormRegistry
{
public:
    explicit FormRegistry(PooledAllocator& allocator = process_allocator()) noexcept : arena_(allocator) {}

    // Constructs a form and registers it. A live id is an override: the handle stays, the type and pointer change, and
    // the displaced object is destroyed. On failure nothing changes.
    FormHandle create(FormId id, std::uint8_t formType, std::uint32_t flags, std::size_t bytes,
                      FormArena::Factory factory, void* user);

    // The engine's sequence: SetFormID(0) -> remove from the index -> virtual destructor -> free.
    bool destroy(FormHandle handle);
    bool destroy_by_id(FormId id);

    FormBase* get(FormHandle handle) const;
    FormBase* find(FormId id) const;
    std::optional<FormHandle> handle_of(FormId id) const;

    // TESForm::SetFormID on a live form: the object and the index move together.
    bool rename(FormHandle handle, FormId newId);
    // Keeps the index copy and the object's field in step.
    bool set_flags(FormHandle handle, std::uint32_t flags);

    std::size_t live_forms() const noexcept { return store_.size(); }
    std::vector<FormId> ids() const { return store_.ids(); }

    const FormStore& index() const noexcept { return store_; }
    FormArena& arena() noexcept { return arena_; }
    const FormArena& arena() const noexcept { return arena_; }

    // True when the object and the index agree about id, type and flags. A form's fields are the engine's source of
    // truth for code that holds a pointer, so a divergence is a bug in the registry rather than in the caller.
    bool matches_index(FormHandle handle) const;

private:
    FormStore store_;
    FormArena arena_;
};
