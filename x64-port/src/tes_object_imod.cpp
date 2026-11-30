#include "tes_object_imod.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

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

std::int32_t read_s32(const std::uint8_t* data) noexcept
{
    return static_cast<std::int32_t>(read_u32(data));
}

// TESForm::LoadData (0x004861f0) reaches the float with memcpy, so the bit pattern is copied rather than aliased.
float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// Chunk consumers take a C string: the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool require_size(ImodFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("IMOD ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

TESObjectIMOD::TESObjectIMOD(ImodFields fields)
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      model_(std::move(fields.model)), icon_(std::move(fields.icon)), messageIcon_(std::move(fields.messageIcon)),
      script_(fields.script), hasDescription_(fields.hasDescription), pickupSound_(fields.pickupSound),
      putdownSound_(fields.putdownSound), value_(fields.value), weight_(fields.weight)
{
    set_form_type(kFormType);
}

ImodFields decode_imod(const std::uint8_t* payload, std::size_t size)
{
    ImodFields result;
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
            // TESBoundObject::LoadBoundData (0x0050e810) reads 12 bytes unconditionally, as for STAT and MISC.
            if (!require_size(result, "OBND", field.payloadSize, 12))
                return result;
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
        else if (tag == "ICON")
        {
            result.icon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MICO")
        {
            // BGSMessageIcon::LoadMessageIconChunk stores the small icon filename, as TESIcon does for ICON.
            result.messageIcon = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI" || tag == "YNAM" || tag == "ZNAM")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            const auto id = read_u32(data);
            if (tag == "SCRI")
                result.script = id;
            else if (tag == "YNAM")
                result.pickupSound = id;
            else
                result.putdownSound = id;
        }
        else if (tag == "DESC")
        {
            // TESDescription::ReadDescriptionFromFile stores TESFile::GetOffset(), not text or a pointer in DESC.
            result.hasDescription = true;
        }
        else if (tag == "DATA")
        {
            // TESForm::LoadData (0x004861f0) fills TESValueForm from the first dword and TESWeightForm from the second;
            // IMOD has both components, so a chunk that cannot supply both is malformed rather than half a record.
            if (!require_size(result, "DATA", field.payloadSize, 8))
                return result;
            result.value = read_s32(data);
            result.weight = read_f32(data + 4);
        }
        // DEST/DSTD are skipped until BGSDestructibleObjectForm is ported; the MOD* model extras are skipped because
        // this data-only object keeps no texture list or swap list. Everything else is ignored because the reference
        // switch has no default case.
    }
    return result;
}

FormBase* construct_imod_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_imod(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectIMOD(std::move(fields));
}

void register_imod_form()
{
    register_form_constructor(TESObjectIMOD::kFormType, sizeof(TESObjectIMOD), &construct_imod_record);
}
