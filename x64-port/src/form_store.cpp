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

FormHandle FormStore::add(FormId id, void* form)
{
    if (const auto existing = by_id_.find(id); existing != by_id_.end())
    {
        auto& slot = slots_[existing->second];
        slot.form = form;
        return make_handle(existing->second, slot.generation);
    }

    std::size_t index;
    if (!free_slots_.empty())
    {
        index = free_slots_.back();
        free_slots_.pop_back();
    }
    else
    {
        // The slot index is stored as index + 1 in 24 bits.
        if (slots_.size() >= kLocalIdMask)
            return kInvalidHandle;
        index = slots_.size();
        slots_.emplace_back();
    }

    auto& slot = slots_[index];
    slot.id = id;
    slot.form = form;
    slot.live = true;
    by_id_.emplace(id, index);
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

    by_id_.erase(slot.id);
    slot.live = false;
    slot.form = nullptr;
    slot.id = 0;
    // Retire the slot instead of wrapping: an old handle must never become valid again.
    if (slot.generation == std::numeric_limits<std::uint8_t>::max())
        slot.generation = 0;
    else
    {
        ++slot.generation;
        free_slots_.push_back(index);
    }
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
