#include "tes_object_misc.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_sound.hpp"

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
} // namespace

TESObjectMISC::TESObjectMISC(MiscFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), value_(fields.value), weight_(fields.weight),
      loopingSound_(fields.loopingSound), pickupSound_(fields.pickupSound), putdownSound_(fields.putdownSound)
{
    set_form_type(kFormType);
}

MiscSoundResolution TESObjectMISC::resolve_sound_references(const FormRegistry& registry)
{
    MiscSoundResolution result;
    FormId* sounds[] = {&loopingSound_, &pickupSound_, &putdownSound_};
    for (auto* id : sounds)
        if (*id != 0 && registry.find_as<TESSound>(*id) == nullptr)
        {
            *id = 0;
            ++result.missingSounds;
        }
    return result;
}

MiscFields decode_misc(const std::uint8_t* payload, std::size_t size)
{
    MiscFields result;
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
            // TESBoundObject::LoadBoundData (0x0050e810) reads 12 bytes unconditionally, as for STAT.
            if (field.payloadSize < 12)
            {
                result.error = "MISC OBND is shorter than 12 bytes";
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
            // MODT/MODD/MOSD/MODS are a texture list, flags and the swap list, not paths; only MODL is a model path.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // TESForm::LoadData (0x004861f0) fills TESValueForm from the first dword and TESWeightForm from the second;
            // MISC has both components, so a chunk that cannot supply both is malformed rather than half a record.
            if (field.payloadSize < 8)
            {
                result.error = "MISC DATA is shorter than 8 bytes";
                return result;
            }
            result.value = read_s32(data);
            result.weight = read_f32(data + 4);
        }
        else if (tag == "RNAM")
        {
            if (field.payloadSize >= 4)
                result.loopingSound = read_u32(data);
        }
        else if (tag == "YNAM")
        {
            if (field.payloadSize >= 4)
                result.pickupSound = read_u32(data);
        }
        else if (tag == "ZNAM")
        {
            if (field.payloadSize >= 4)
                result.putdownSound = read_u32(data);
        }
        // ICON/MICO, SCRI, DEST/DSTD and the MOD* model extras are skipped until their consumers exist.
    }
    return result;
}

FormBase* construct_misc_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_misc(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectMISC(std::move(fields));
}

void register_misc_form()
{
    register_form_constructor(31, sizeof(TESObjectMISC), &construct_misc_record);
}
