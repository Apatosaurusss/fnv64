#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "tes_object_acti.hpp"

// TESFurniture (FURN, form type 39). The record uses ACTI's shared data plus MNAM's 32-bit marker mask;
// this x64 model does not inherit the reference class's 0x94-byte layout.
struct FurnitureFields
{
    ActiFields activator;
    std::uint32_t markerMask = 0;
    std::string error;
};

FurnitureFields decode_furniture(const std::uint8_t* payload, std::size_t size);

class TESFurniture final : public TESObjectACTI
{
public:
    static constexpr std::uint8_t kFormType = 39;
    explicit TESFurniture(FurnitureFields fields);

    std::uint32_t marker_mask() const noexcept { return markerMask_; }
    bool can_sit_on() const noexcept { return (markerMask_ & 0x40000000u) != 0; }
    bool can_sleep_on() const noexcept { return (markerMask_ & 0x80000000u) != 0; }
    bool is_marker_enabled(std::uint32_t marker) const noexcept
    {
        return marker < 32 && (markerMask_ & (std::uint32_t{1} << marker)) != 0;
    }

private:
    std::uint32_t markerMask_ = 0;
};

FormBase* construct_furniture_record(void* memory, const void* record, std::size_t recordBytes);
void register_furniture_form();
