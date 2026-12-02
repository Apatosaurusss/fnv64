#include "tes_object_arma.hpp"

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

bool require_size(ArmaFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("ARMA ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

TESObjectARMA::TESObjectARMA(ArmaFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)),
      maleModel_(std::move(fields.maleModel)), maleWorldModel_(std::move(fields.maleWorldModel)),
      femaleModel_(std::move(fields.femaleModel)), femaleWorldModel_(std::move(fields.femaleWorldModel)),
      firstPersonModel_(std::move(fields.firstPersonModel)),
      femaleFirstPersonModel_(std::move(fields.femaleFirstPersonModel)), bounds_(fields.bounds), race_(fields.race),
      addOn_(fields.addOn), partMask_(fields.partMask), bipedFlags_(fields.bipedFlags),
      bodyPartFlags_(fields.bodyPartFlags), armorRating_(fields.armorRating), armorProtection_(fields.armorProtection),
      dataFlags_(fields.dataFlags), armorSubtype_(fields.armorSubtype), value_(fields.value),
      maxCondition_(fields.maxCondition),
      weight_(fields.weight), equipType_(fields.equipType)
{
    set_form_type(kFormType);
}

ArmaFields decode_arma(const std::uint8_t* payload, std::size_t size)
{
    ArmaFields result;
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
            if (!require_size(result, tag, field.payloadSize, 12))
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
            // The male biped model. The female counterpart is MOD3; MOD2/MOD4 are the world (ground) models.
            result.maleModel = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MOD2")
        {
            result.maleWorldModel = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MOD3")
        {
            result.femaleModel = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MOD4")
        {
            result.femaleWorldModel = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MOD5")
        {
            // No FNV record writes this slot; the reference's ARMA Load has no case for it. Kept for the later ARMA
            // layout, where MOD4/MOD5 are the male/female first-person models.
            result.firstPersonModel = read_c_string(data, field.payloadSize);
        }
        else if (tag == "MOD6")
        {
            result.femaleFirstPersonModel = read_c_string(data, field.payloadSize);
        }
        else if (tag == "BMDT")
        {
            // Load tests GetFormVersion() < 11: the old TESObjectARMAOldBipedModel is a uint16 slot word plus a flag
            // byte (four bytes with alignment), the current BipedModelForm is a uint32 slot word plus a flag byte
            // (eight bytes). decode_arma has no record version, so the chunk length selects the layout. Both branches
            // clear bit 0x10 of the general flags.
            if (field.payloadSize >= 8)
            {
                result.partMask = read_u32(data);
                result.bipedFlags = data[4];
            }
            else
            {
                if (!require_size(result, tag, field.payloadSize, 4))
                    return result;
                result.partMask = read_u16(data);
                result.bipedFlags = data[2];
            }
            result.bipedFlags = static_cast<std::uint8_t>(result.bipedFlags & ~0x10u);
            // Without BOD2 the BMDT general-flags byte is the only body-part flag word in the record.
            result.bodyPartFlags = result.bipedFlags;
        }
        else if (tag == "BOD2")
        {
            // Later ARMA body template: a uint32 first-person/body-part mask. FNV does not write it.
            if (!require_size(result, tag, field.payloadSize, 4))
                return result;
            result.bodyPartFlags = read_u32(data);
        }
        else if (tag == "RNAM")
        {
            // The race link. FNV's ARMA Load switch has no case for it, but the slot is part of the record family.
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            result.race = read_u32(data);
        }
        else if (tag == "BIPL")
        {
            // A list link, not a model path; ARMA is normally the add-on rather than the owner of the list.
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            result.addOn = read_u32(data);
        }
        else if (tag == "ETYP")
        {
            // BGSEquipType::SetEquipType takes the 32-bit value; ET_NONE (-1) is the constructor default.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::int32_t)))
                return result;
            result.equipType = read_s32(data);
        }
        else if (tag == "DATA")
        {
            // TESValueForm's int32, TESHealthForm-style max condition and TESWeightForm's float.
            if (!require_size(result, tag, field.payloadSize, 12))
                return result;
            result.value = read_s32(data);
            result.maxCondition = read_u32(data + 4);
            result.weight = read_f32(data + 8);
        }
        else if (tag == "DNAM")
        {
            // 12-byte block. FNV: int16 DR, uint16 flags, float DT, four unused bytes. The later ARMA view of the same
            // width is male/female priority, two weight-slider bytes, two unknown bytes, a detection sound value, one
            // unknown byte and a float weapon adjust. Both readings are populated; the unused tail and the FO4 tail
            // share bytes by design, so each consumer reads the view its game writes.
            // ArmorData (include/ArmorData.h): uint16 rating at +0, two padding bytes, float protection at +4,
            // byte flags at +8, byte subtype at +9. The reference memsets the block first and then copies what the
            // chunk holds, so a short chunk zero-fills rather than failing.
            std::uint8_t block[12] = {};
            std::memcpy(block, data, field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block));
            result.armorRating = read_u16(block);
            result.armorProtection = read_f32(block + 4);
            result.dataFlags = block[8];
            result.armorSubtype = block[9];
        }
        // MODT/MO2T/MO3T/MO4T, MODS/MO2S/MO3S/MO4S, MODD/MOSD, ICON/ICO2/MICO/MIC2, DEST/DSTD and BMCT remain with
        // their components or consumers; everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_arma_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_arma(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectARMA(std::move(fields));
}

void register_arma_form()
{
    register_form_constructor(TESObjectARMA::kFormType, sizeof(TESObjectARMA), &construct_arma_record);
}
