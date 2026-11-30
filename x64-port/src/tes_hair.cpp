#include "tes_hair.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

TESHair::TESHair(HairFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), model_(std::move(fields.model)),
      icon_(std::move(fields.icon)), flags_(fields.flags)
{
    set_form_type(kFormType);
}

HairFields decode_hair(const std::uint8_t* payload, std::size_t size)
{
    HairFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MODL")
        {
            // MODT is the model's texture list and MODD/MOSD are one-byte model flags (TESModel::LoadModelData);
            // reading them as strings would overwrite the model path.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ICON")
        {
            result.icon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Load does GetChunkData(&cFlags, 1); without the byte ResetFormData's 0 is all the record can mean.
            if (field.payloadSize < 1)
            {
                result.error = "HAIR DATA is shorter than 1 byte";
                return result;
            }
            result.flags = data[0];
        }
        else if (tag == "OBND" && field.payloadSize < 12)
        {
            // readOBNDSubRecord reads 12 bytes unconditionally, but the reference TESHair has no bound-data member;
            // validate the wire size without inventing storage for the generic handler.
            result.error = "HAIR OBND is shorter than 12 bytes";
            return result;
        }
        // MODT/MODD/MOSD and everything else are ignored, as the reference switch has no default case.
    }
    return result;
}

FormBase* construct_hair_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_hair(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESHair(std::move(fields));
}

void register_hair_form()
{
    register_form_constructor(TESHair::kFormType, sizeof(TESHair), &construct_hair_record);
}
