#include "tes_object_clot.hpp"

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

bool require_size(ClotFields& result, std::string_view name, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("CLOT ") + std::string(name) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

TESObjectCLOT::TESObjectCLOT(ClotFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), script_(fields.script), enchantment_(fields.enchantment),
      enchantmentAmount_(fields.enchantmentAmount), partMask_(fields.partMask), bipedFlags_(fields.bipedFlags),
      value_(fields.value), weight_(fields.weight)
{
    set_form_type(kFormType);
}

ClotFields decode_clot(const std::uint8_t* payload, std::size_t size)
{
    ClotFields result;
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
            // Only MODL is a path. Reading MODT (24-byte texture entries), MODD/MOSD (flags) or MODS (swap list) as a
            // string would overwrite the model with binary data.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            result.script = read_u32(data);
        }
        else if (tag == "EITM" || tag == "ENAM")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            result.enchantment = read_u32(data);
        }
        else if (tag == "EAMT" || tag == "ANAM")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(std::uint16_t)))
                return result;
            result.enchantmentAmount = read_u16(data);
        }
        else if (tag == "BMDT")
        {
            // Load picks the old layout when GetFormVersion() < 11 and BipedModelForm otherwise (ARMO's twin at
            // 0x00512e10 shows the same test). decode_clot has no record version, so the chunk length selects the same
            // two layouts: 4 bytes are the old uint16 slots + uint8 flags, 8 bytes are the slots dword + flags byte.
            if (field.payloadSize >= 8)
            {
                result.partMask = read_u32(data);
                result.bipedFlags = data[4];
            }
            else
            {
                if (!require_size(result, "BMDT", field.payloadSize, 4))
                    return result;
                result.partMask = read_u16(data);
                result.bipedFlags = data[2];
            }
            // Load clears 0x10 from the general flags in both branches.
            result.bipedFlags = static_cast<std::uint8_t>(result.bipedFlags & ~0x10u);
        }
        else if (tag == "DATA")
        {
            // TESForm::LoadData (0x004861f0) fills TESValueForm from the first dword and TESWeightForm from the second.
            // CLOT has both components and no ArmorData, so the chunk is exactly value + weight.
            if (!require_size(result, "DATA", field.payloadSize, 8))
                return result;
            result.value = read_s32(data);
            result.weight = read_f32(data + 4);
        }
        // ICON/MICO, the MOD* model extras, SCRI's other components, DEST/DSTD and ETYP are skipped until their
        // consumers exist; everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_clot_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_clot(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectCLOT(std::move(fields));
}

void register_clot_form()
{
    register_form_constructor(26, sizeof(TESObjectCLOT), &construct_clot_record);
}
