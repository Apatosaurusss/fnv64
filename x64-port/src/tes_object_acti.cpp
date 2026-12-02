#include "tes_object_acti.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_script_form.hpp"
#include "tes_sound.hpp"
#include "tes_water_form.hpp"

namespace
{
std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::int16_t read_s16(const std::uint8_t* data) noexcept
{
    return static_cast<std::int16_t>(read_u16(data));
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// Load reads these through GetChunkData(&value); a chunk that cannot supply the word is malformed.
bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("ACTI ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

TESObjectACTI::TESObjectACTI(ActiFields fields)
    : model_(std::move(fields.model)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)), script_(fields.script),
      loopingSound_(fields.loopingSound), activateSound_(fields.activateSound), radioTemplate_(fields.radioTemplate),
      waterForm_(fields.waterForm), radioStation_(fields.radioStation),
      activationPrompt_(std::move(fields.activationPrompt))
{
    set_form_type(kFormType);
}

ActiReferenceResolution TESObjectACTI::resolve_sound_and_water_references(const FormRegistry& registry)
{
    ActiReferenceResolution result;
    if (script_ != 0 && registry.find_as<Script>(script_) == nullptr)
    {
        script_ = 0;
        result.missingScript = true;
    }
    FormId* sounds[] = {&loopingSound_, &activateSound_, &radioTemplate_};
    for (auto* id : sounds)
        if (*id != 0 && registry.find_as<TESSound>(*id) == nullptr)
        {
            *id = 0;
            ++result.missingSounds;
        }
    if (waterForm_ != 0 && registry.find_as<TESWaterForm>(waterForm_) == nullptr)
    {
        waterForm_ = 0;
        ++result.missingWaterForms;
    }
    return result;
}

ActiFields decode_acti(const std::uint8_t* payload, std::size_t size)
{
    ActiFields result;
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
        else if (tag == "OBND")
        {
            // LoadBoundData reads 12 bytes unconditionally; a shorter chunk is a malformed record, not a default.
            if (field.payloadSize < 12)
            {
                result.error = "ACTI OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MODL")
        {
            // MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the count-prefixed
            // texture-swap list (TESModel::LoadModelData). Reading any of those as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI")
        {
            if (!read_form_id(data, field.payloadSize, result.script, "SCRI", result.error))
                return result;
        }
        else if (tag == "SNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.loopingSound, "SNAM", result.error))
                return result;
        }
        else if (tag == "VNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.activateSound, "VNAM", result.error))
                return result;
        }
        else if (tag == "INAM")
        {
            if (!read_form_id(data, field.payloadSize, result.radioTemplate, "INAM", result.error))
                return result;
        }
        else if (tag == "WNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.waterForm, "WNAM", result.error))
                return result;
        }
        else if (tag == "RNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.radioStation, "RNAM", result.error))
                return result;
        }
        else if (tag == "XATO")
        {
            // Load only replaces the prompt when the chunk is larger than one byte; a lone terminator keeps the empty
            // default from ResetFormData (g_emptyTopicInfoPrompt).
            if (field.payloadSize > 1)
                result.activationPrompt = read_c_string(data, field.payloadSize);
        }
        // DEST/DSTD are skipped until BGSDestructibleObjectForm is ported; everything else is ignored because the
        // reference switch has no default case.
    }
    return result;
}

FormBase* construct_acti_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_acti(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectACTI(std::move(fields));
}

void register_acti_form()
{
    register_form_constructor(21, sizeof(TESObjectACTI), &construct_acti_record);
}
