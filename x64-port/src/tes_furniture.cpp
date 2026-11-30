#include "tes_furniture.hpp"

#include <new>
#include <string>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}
} // namespace

FurnitureFields decode_furniture(const std::uint8_t* payload, std::size_t size)
{
    FurnitureFields result;
    result.activator = decode_acti(payload, size);
    if (!result.activator.error.empty())
    {
        result.error = std::move(result.activator.error);
        return result;
    }

    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }
    for (const auto& field : index.fields)
    {
        if (std::string_view(field.type.data(), field.type.size()) != "MNAM")
            continue;
        if (field.payloadSize < 4)
        {
            result.error = "FURN MNAM is shorter than 4 bytes";
            return result;
        }
        result.markerMask = read_u32(payload + field.payloadOffset);
    }
    return result;
}

TESFurniture::TESFurniture(FurnitureFields fields)
    : TESObjectACTI(std::move(fields.activator)), markerMask_(fields.markerMask)
{
    set_form_type(kFormType);
}

FormBase* construct_furniture_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_furniture(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESFurniture(std::move(fields));
}

void register_furniture_form()
{
    register_form_constructor(TESFurniture::kFormType, sizeof(TESFurniture), &construct_furniture_record);
}
