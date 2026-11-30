#include "tes_eyes.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

TESEyes::TESEyes(EyesFields fields)
    : fullName_(std::move(fields.fullName)), icon_(std::move(fields.icon)), flags_(fields.flags)
{
    set_form_type(kFormType);
}

EyesFields decode_eyes(const std::uint8_t* payload, std::size_t size)
{
    EyesFields result;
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
        if (tag == "FULL")
            result.fullName = read_c_string(data, field.payloadSize);
        else if (tag == "ICON")
            result.icon = read_c_string(data, field.payloadSize);
        else if (tag == "DATA")
        {
            if (field.payloadSize < 1)
            {
                result.error = "EYES DATA is shorter than 1 byte";
                return result;
            }
            result.flags = data[0];
        }
        else if (tag == "OBND" && field.payloadSize < 12)
        {
            // TESForm::readOBNDSubRecord owns this tag; TESEyes has no OBND member in its 0x34 layout.
            result.error = "EYES OBND is shorter than 12 bytes";
            return result;
        }
        // EDID is indexed by FormRegistry. Other tags match the reference switch's no-default behavior.
    }
    return result;
}

FormBase* construct_eyes_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_eyes(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESEyes(std::move(fields));
}

void register_eyes_form()
{
    register_form_constructor(TESEyes::kFormType, sizeof(TESEyes), &construct_eyes_record);
}
