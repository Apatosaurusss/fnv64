#include "form_store.hpp"

#include <algorithm>
#include <limits>

FormHandle FormStore::make_handle(std::size_t index, std::uint8_t generation) noexcept
{
    // Index 0 is stored as 1, so a live handle is never kInvalidHandle.
    return (static_cast<FormHandle>(generation) << 24) | static_cast<FormHandle>(index + 1);
}

std::size_t FormStore::handle_index(FormHandle handle) noexcept
{
    return static_cast<std::size_t>((handle & kLocalIdMask) - 1);
}

std::uint8_t FormStore::handle_generation(FormHandle handle) noexcept
{
    return static_cast<std::uint8_t>(handle >> 24);
}

FormHandle FormStore::add(FormId id, std::uint8_t formType, void* form)
{
    return add(id, formType, 0, form);
}

FormHandle FormStore::add(FormId id, std::uint8_t formType, std::uint32_t flags, void* form)
{
    if (const auto existing = by_id_.find(id); existing != by_id_.end())
    {
        auto& slot = slots_[existing->second];
        slot.form = form;
        slot.formType = formType;
        slot.flags = flags;
        return make_handle(existing->second, slot.generation);
    }

    std::size_t index;
    const bool reuse = !free_slots_.empty();
    if (reuse)
    {
        index = free_slots_.back();
    }
    else
    {
        // The slot index is stored as index + 1 in 24 bits.
        if (slots_.size() >= kLocalIdMask)
            return kInvalidHandle;
        index = slots_.size();
        slots_.emplace_back();
    }

    try
    {
        by_id_.emplace(id, index);
    }
    catch (...)
    {
        if (!reuse)
            slots_.pop_back();
        throw;
    }
    if (reuse)
        free_slots_.pop_back();

    auto& slot = slots_[index];
    slot.id = id;
    slot.form = form;
    slot.formType = formType;
    slot.flags = flags;
    slot.live = true;
    return make_handle(index, slot.generation);
}

bool FormStore::remove(FormHandle handle)
{
    if (handle == kInvalidHandle)
        return false;
    const auto index = handle_index(handle);
    if (index >= slots_.size())
        return false;
    auto& slot = slots_[index];
    if (!slot.live || slot.generation != handle_generation(handle))
        return false;

    // Reserve the free-list entry before changing the live slot or ID map.
    const bool retire = slot.generation == std::numeric_limits<std::uint8_t>::max();
    if (!retire)
        free_slots_.push_back(index);
    by_id_.erase(slot.id);
    slot.live = false;
    slot.form = nullptr;
    slot.id = 0;
    slot.formType = 0;
    slot.flags = 0;
    // Retire the slot instead of wrapping: an old handle must never become valid again.
    if (retire)
        slot.generation = 0;
    else
        ++slot.generation;
    return true;
}

bool FormStore::rename(FormHandle handle, FormId newId)
{
    if (handle == kInvalidHandle)
        return false;
    const auto index = handle_index(handle);
    if (index >= slots_.size())
        return false;
    auto& slot = slots_[index];
    if (!slot.live || slot.generation != handle_generation(handle))
        return false;

    if (newId == 0)
        return remove(handle);
    if (newId == slot.id)
        return true;

    // Another entry at the new id is displaced: SetAt overwrites the key, so that form stays alive but can no longer
    // be found by id.
    if (const auto other = by_id_.find(newId); other != by_id_.end() && other->second != index)
    {
        auto& displaced = slots_[other->second];
        displaced.live = false;
        displaced.form = nullptr;
        displaced.formType = 0;
        displaced.id = 0;
        const bool retire = displaced.generation == std::numeric_limits<std::uint8_t>::max();
        if (retire)
            displaced.generation = 0;
        else
            ++displaced.generation;
        if (!retire)
            free_slots_.push_back(other->second);
        by_id_.erase(other);
    }

    const FormId previous = slot.id;
    by_id_.erase(previous);
    try
    {
        by_id_.emplace(newId, index);
    }
    catch (...)
    {
        by_id_.emplace(previous, index);
        throw;
    }
    slot.id = newId;
    return true;
}

void* FormStore::get(FormHandle handle) const
{
    if (handle == kInvalidHandle)
        return nullptr;
    const auto index = handle_index(handle);
    if (index >= slots_.size())
        return nullptr;
    const auto& slot = slots_[index];
    if (!slot.live || slot.generation != handle_generation(handle))
        return nullptr;
    return slot.form;
}

std::uint32_t FormStore::flags_of(FormHandle handle) const
{
    if (handle == kInvalidHandle)
        return 0;
    const auto index = handle_index(handle);
    if (index >= slots_.size())
        return 0;
    const auto& slot = slots_[index];
    if (!slot.live || slot.generation != handle_generation(handle))
        return 0;
    return slot.flags;
}

bool FormStore::set_flags(FormHandle handle, std::uint32_t flags)
{
    if (handle == kInvalidHandle)
        return false;
    const auto index = handle_index(handle);
    if (index >= slots_.size())
        return false;
    auto& slot = slots_[index];
    if (!slot.live || slot.generation != handle_generation(handle))
        return false;
    slot.flags = flags;
    return true;
}

std::optional<std::uint8_t> FormStore::type(FormHandle handle) const
{
    if (handle == kInvalidHandle)
        return std::nullopt;
    const auto index = handle_index(handle);
    if (index >= slots_.size())
        return std::nullopt;
    const auto& slot = slots_[index];
    if (!slot.live || slot.generation != handle_generation(handle))
        return std::nullopt;
    return slot.formType;
}

std::optional<FormHandle> FormStore::find(FormId id) const
{
    const auto entry = by_id_.find(id);
    if (entry == by_id_.end())
        return std::nullopt;
    const auto& slot = slots_[entry->second];
    return make_handle(entry->second, slot.generation);
}

std::vector<FormId> FormStore::ids() const
{
    std::vector<FormId> result;
    result.reserve(by_id_.size());
    for (const auto& entry : by_id_)
        result.push_back(entry.first);
    std::sort(result.begin(), result.end());
    return result;
}
