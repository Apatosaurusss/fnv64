#include "tes_object_armo.hpp"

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

bool require_size(ArmoFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("ARMO ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}
} // namespace

TESObjectARMO::TESObjectARMO(ArmoFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), script_(fields.script), enchantment_(fields.enchantment),
      enchantmentAmount_(fields.enchantmentAmount), partMask_(fields.partMask), bipedFlags_(fields.bipedFlags),
      value_(fields.value), health_(fields.health), weight_(fields.weight), armorRating_(fields.armorRating),
      damageThreshold_(fields.damageThreshold), armorFlags_(fields.armorFlags), armorSubtype_(fields.armorSubtype),
      addOns_(std::move(fields.addOns)), repairList_(fields.repairList), equipType_(fields.equipType)
{
    set_form_type(kFormType);
}

ArmoFields decode_armo(const std::uint8_t* payload, std::size_t size)
{
    ArmoFields result;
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
            // Only MODL is the male biped model path. MOD2/MOD3/MOD4 hold the other models, MODT/MODD/MOSD/MODS are
            // model data and BMCT is the ragdoll constraint template; reading any of those as a string would
            // overwrite the model with binary data.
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
            // Load tests GetFormVersion() < 11: the old TESObjectARMOOldBipedModel is a uint16 slot word plus a flag
            // byte (four bytes with alignment), the current BipedModelForm is a uint32 slot word plus a flag byte
            // (eight bytes). decode_armo has no record version, so the chunk length selects the layout. Both branches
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
        }
        else if (tag == "DATA")
        {
            // Current records: TESForm::LoadData (0x004861f0) fills value, health and weight from a 12-byte block.
            // The reference's legacy branch triggers when chunkSize - GetDataSizeAdjustment() == 2 (14 bytes) and
            // reads a TESObjectARMOOldData, which is only the 2-byte rating; the memcpy copies just that word and
            // data.cFlags is cleared. The current-layout members keep whatever earlier chunks supplied.
            if (field.payloadSize == 14)
            {
                result.armorRating = read_u16(data);
                result.armorFlags = 0;
            }
            else
            {
                if (!require_size(result, tag, field.payloadSize, 12))
                    return result;
                result.value = read_s32(data);
                result.health = read_u32(data + 4);
                result.weight = read_f32(data + 8);
            }
        }
        else if (tag == "DNAM")
        {
            // ArmorData: uint16 rating, uint16 unused, float damage threshold, uint8 flags, uint8 subtype, 2 pad.
            // GetModulatesVoice (0x004bfd80) reads flags bit 0. Retail records carry a 4-byte DNAM, which the
            // reference's zero-filled GetChunkData turns into the rating word only.
            std::uint8_t block[12] = {};
            std::memcpy(block, data, field.payloadSize < sizeof(block) ? field.payloadSize : sizeof(block));
            result.armorRating = read_u16(block);
            result.damageThreshold = read_f32(block + 4);
            result.armorFlags = block[8];
            result.armorSubtype = block[9];
        }
        else if (tag == "BIPL")
        {
            // BGSBipedModelList holds one FormID pointing at an FLST of ARMA add-ons; SetBipedModelList overwrites,
            // so the last chunk wins while addOns keeps record order.
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            result.addOns.push_back(read_u32(data));
        }
        else if (tag == "REPL")
        {
            if (!require_size(result, tag, field.payloadSize, sizeof(FormId)))
                return result;
            result.repairList = read_u32(data);
        }
        else if (tag == "ETYP")
        {
            // BGSEquipType::SetEquipType takes the 32-bit value; ET_NONE (-1) is the constructor default.
            if (!require_size(result, tag, field.payloadSize, sizeof(std::int32_t)))
                return result;
            result.equipType = read_s32(data);
        }
        // DEST/DSTD, ICON/MICO/ICO2/MIC2, the other model blocks, YNAM/ZNAM and TNAM/SNAM remain with their
        // components or consumers; everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_armo_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_armo(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectARMO(std::move(fields));
}

void register_armo_form()
{
    register_form_constructor(TESObjectARMO::kFormType, sizeof(TESObjectARMO), &construct_armo_record);
}
