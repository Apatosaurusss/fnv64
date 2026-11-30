#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

// A serialized FormID is 32 bits on disk: an 8-bit plugin index (0xff marks an ID created in a save) and a 24-bit
// local id. It is data, never a pointer, and it keeps its disk width in the port.
using FormId = std::uint32_t;

// A reference to a live form. The engine handed out FormID-keyed lookups and raw pointers; the port keeps a stable
// 32-bit handle instead, so a store that grows cannot leave a dangling pointer in caller code.
using FormHandle = std::uint32_t;

constexpr FormId kLocalIdMask = 0x00ffffffu;
constexpr std::uint8_t kCreatedPlugin = 0xff;
constexpr FormHandle kInvalidHandle = 0;

static_assert(sizeof(FormId) == 4, "serialized FormIDs keep their on-disk width");
static_assert(sizeof(FormHandle) == 4, "handles stay 32 bits so no address is ever narrowed into one");

constexpr std::uint8_t form_id_plugin(FormId id) noexcept
{
    return static_cast<std::uint8_t>(id >> 24);
}

constexpr FormId form_id_local(FormId id) noexcept
{
    return id & kLocalIdMask;
}

constexpr FormId make_form_id(std::uint8_t plugin, FormId local) noexcept
{
    return (static_cast<FormId>(plugin) << 24) | (local & kLocalIdMask);
}

constexpr bool is_created_form_id(FormId id) noexcept
{
    return form_id_plugin(id) == kCreatedPlugin;
}

// Owns one live entry per FormId. Slot indices and generations are packed into the handle, so removing an entry and
// reusing its slot cannot make an old handle resolve to the new entry.
class FormStore
{
public:
    // Replaces any live entry with the same id, as a later plugin in the load order overrides an earlier one.
    // formType is the record-type index from form_type.hpp; it travels with the entry because the engine stores the
    // type in the object itself and every loader dispatches on it.
    FormHandle add(FormId id, std::uint8_t formType, void* form);
    // flags is the iFormFlags word (form_flags.hpp). A replacement carries its own flags, so add() resets them.
    FormHandle add(FormId id, std::uint8_t formType, std::uint32_t flags, void* form);
    std::uint32_t flags_of(FormHandle handle) const;
    // Mutates the stored word only; it does not validate against form_flags::Flag.
    bool set_flags(FormHandle handle, std::uint32_t flags);
    bool remove(FormHandle handle);
    // Re-keys a live entry, as TESForm::SetFormID does: the old key is removed and the new one inserted. An id already
    // held by another entry displaces it - the engine's SetAt overwrites the key, leaving that form alive but
    // unreachable by id. Renaming to 0 unregisters, which is what the deletion path uses.
    bool rename(FormHandle handle, FormId newId);
    void* get(FormHandle handle) const;
    std::optional<std::uint8_t> type(FormHandle handle) const;
    std::optional<FormHandle> find(FormId id) const;

    std::size_t size() const noexcept { return by_id_.size(); }
    std::vector<FormId> ids() const;   // sorted, only live entries

private:
    struct Slot
    {
        FormId id = 0;
        std::uint32_t flags = 0;
        std::uint8_t formType = 0;
        std::uint8_t generation = 1;
        void* form = nullptr;
        bool live = false;
    };

    static FormHandle make_handle(std::size_t index, std::uint8_t generation) noexcept;
    static std::size_t handle_index(FormHandle handle) noexcept;
    static std::uint8_t handle_generation(FormHandle handle) noexcept;

    std::vector<Slot> slots_;
    std::vector<std::size_t> free_slots_;
    std::unordered_map<FormId, std::size_t> by_id_;
};
