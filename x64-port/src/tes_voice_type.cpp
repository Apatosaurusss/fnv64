#include "tes_voice_type.hpp"

#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

BGSVoiceType::BGSVoiceType(VoiceTypeFields fields) : data_(fields.data)
{
    set_form_type(kFormType);
}

VoiceTypeFields decode_voice_type(const std::uint8_t* payload, std::size_t size)
{
    VoiceTypeFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }
    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        if (tag == "DNAM")
        {
            if (field.payloadSize < 1)
            {
                result.error = "VTYP DNAM is shorter than 1 byte";
                return result;
            }
            result.data = payload[field.payloadOffset];
        }
        else if (tag == "OBND" && field.payloadSize < 12)
        {
            result.error = "VTYP OBND is shorter than 12 bytes";
            return result;
        }
        // EDID is registered outside the object; other tags have no case in BGSVoiceType::Load.
    }
    return result;
}

FormBase* construct_voice_type_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_voice_type(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSVoiceType(std::move(fields));
}

void register_voice_type_form()
{
    register_form_constructor(BGSVoiceType::kFormType, sizeof(BGSVoiceType), &construct_voice_type_record);
}
