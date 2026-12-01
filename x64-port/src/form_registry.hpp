#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "form_arena.hpp"
#include "form_store.hpp"

// The engine's form lifecycle over the port's index and arena.
//
// Identity and lifetime mirror the engine: the index is only a lookup, a form is created with a FormID, an override
// mutates the object that already owns that FormID, and deletion is explicit and caller-driven. Storage belongs to the
// arena, which is the part the engine could not give us.

// An override is not a re-creation: TESDataHandler::ConstructObject clears the live object (ClearData,
// ClearFormData, InitializeComponent) and then TESFile::LoadForm applies the later record to it. The two steps are
// type-specific, so the caller supplies them.
struct FormOverride
{
    // Not noexcept: a reload copies the record's strings, which can allocate.
    void (*clear)(FormBase* form);
    void (*reload)(FormBase* form, void* user);
};

class FormRegistry
{
public:
    explicit FormRegistry(PooledAllocator& allocator = process_allocator()) noexcept : arena_(allocator) {}

    // Constructs a form and registers it. A live id is refused: the engine would have found it first and overridden it
    // instead, and doing that here would destroy an object other callers still point at.
    FormHandle create(FormId id, std::uint8_t formType, std::uint32_t flags, std::size_t bytes,
                      FormArena::Factory factory, void* user);

    // Applies a later record to the live object, which keeps its handle and address. A different form type is refused
    // before anything is touched, as ConstructObject refuses it.
    bool override_form(FormHandle handle, std::uint8_t formType, std::uint32_t flags, const FormOverride& ops,
                       void* user);

    // In-place rebuild: same handle, address and editor-ID key. Every check runs before the destructor; if the factory
    // declines or throws, the handle is retired rather than left pointing at freed storage.
    bool reconstruct(FormHandle handle, std::uint8_t formType, std::uint32_t flags, std::size_t bytes,
                     FormArena::Factory factory, void* user);

    // The engine's deletion, in two parts. queue_delete is SetFormID(0), removal from the index and editor-ID map, and
    // the form goes on the deferred list; flush_deletions runs the deleting destructor and frees. destroy does both.
    bool queue_delete(FormHandle handle);

// A plugin record's deletion flag (0x20) is not a removal: the form keeps its FormID, index slot and editor ID and
// stays resolvable, exactly as TESDataHandler::ConstructObject leaves it. No queue, no destructor.
bool mark_deleted(FormHandle handle);
    std::size_t flush_deletions();
    bool destroy(FormHandle handle);
    bool destroy_by_id(FormId id);

    std::size_t queued_deletions() const noexcept { return deferred_.size(); }

    FormBase* get(FormHandle handle) const;
    FormBase* find(FormId id) const;
    // TESObjectREFR::Load resolves NAME and accepts the result only when it derives from TESBoundObject.
    FormBase* find_bound_object(FormId id) const;
    // Resolve a serialized 32-bit FormID to a live object without treating the ID as an address.
    template <class T>
    T* find_as(FormId id) const noexcept
    {
        auto* form = find(id);
        return form && form->form_type() == T::kFormType ? static_cast<T*>(form) : nullptr;
    }
    std::optional<FormHandle> handle_of(FormId id) const;

    // TESForm::SetFormID on a live form: the object and the index move together.
    bool rename(FormHandle handle, FormId newId);
    // Keeps the index copy and the object's field in step.
    bool set_flags(FormHandle handle, std::uint32_t flags);

    // SetEditorID / LookupFormByEditorID (0x00483a00). The map is case-insensitive and one string names one form; an
    // empty id clears the entry. The engine keeps the string as the map key, which is why no form field holds it.
    bool set_editor_id(FormHandle handle, std::string_view editorId);
    FormBase* find_by_editor_id(std::string_view editorId) const;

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
    // TESSaveLoadGame::m_DeferredDeleteList: unregistered forms waiting for the destructor.
    std::vector<FormBase*> deferred_;
    // ms_pEditorIDMap: case-folded key -> handle, plus the handle's key so deletion can erase it in O(1).
    std::unordered_map<std::string, FormHandle> editorIds_;
    std::unordered_map<FormHandle, std::string> editorIdByHandle_;
};
