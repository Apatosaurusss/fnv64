#pragma once

#include <cstddef>
#include <cstdint>

#include "form_store.hpp"

// The engine's TESForm fields, 64-bit-safe. There is no stored vtable address and no packed layout to preserve; the
// only things a caller can observe are the 32-bit FormID, the type byte, the flag word and the two source-file slots.
//
// TESForm.h records the reference shape as vptr + type + flags + id + two TESFile pointers. The port keeps the values
// and replaces the pointers with load-order indices, because a TESFile* cannot be carried and nothing in the save
// format depends on it.
class FormBase
{
public:
    FormBase() = default;
    virtual ~FormBase() = default;
    FormBase(const FormBase&) = delete;
    FormBase& operator=(const FormBase&) = delete;

    // Forms are placement-constructed inside FormArena blocks, so a delete-expression exists only to reach the
    // most-derived destructor through the vtable. The storage itself belongs to the arena, never to operator delete.
    static void operator delete(void*) noexcept {}
    static void operator delete(void*, std::size_t) noexcept {}

    FormId form_id() const noexcept { return id_; }
    std::uint8_t form_type() const noexcept { return form_type_; }
    std::uint32_t form_flags() const noexcept { return flags_; }
    // Slot 0 is the plugin that defined the form, slot 1 the last one that changed it; 0xff means none.
    std::uint8_t source_file(std::size_t slot) const noexcept { return slot == 0 ? source0_ : source1_; }

    // TESForm::SetFormID. Writing zero unregisters, which is the first step of the engine's deletion sequence.
    void set_form_id(FormId id) noexcept { id_ = id; }
    void set_form_type(std::uint8_t type) noexcept { form_type_ = type; }
    void set_form_flags(std::uint32_t flags) noexcept { flags_ = flags; }
    void set_source_file(std::size_t slot, std::uint8_t load_index) noexcept
    {
        (slot == 0 ? source0_ : source1_) = load_index;
    }

private:
    FormId id_ = 0;
    std::uint32_t flags_ = 0;
    std::uint8_t form_type_ = 0;
    std::uint8_t source0_ = 0xff;
    std::uint8_t source1_ = 0xff;
};
