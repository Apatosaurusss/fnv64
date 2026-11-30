#include "tes_object_creature.hpp"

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

float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("CREA ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}

bool read_f32_tag(const std::uint8_t* data, std::size_t size, float& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("CREA ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_f32(data);
    return true;
}

bool read_u32_tag(const std::uint8_t* data, std::size_t size, std::uint32_t& out, const char* tag,
                  std::string& error)
{
    if (size < 4)
    {
        error = std::string("CREA ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}

void parse_acbs(const std::uint8_t* data, CreatureActorBaseData& out) noexcept
{
    out.flags = read_u32(data);
    out.fatigue = read_u16(data + 4);
    // +0x06 is cleared by the reference after loading and is not exposed.
    out.level = read_u16(data + 8);
    out.calcLevelMin = read_u16(data + 10);
    out.calcLevelMax = read_u16(data + 12);
    out.speedMultiplier = read_u16(data + 14);
    out.karma = read_f32(data + 16);
    out.disposition = read_u16(data + 20);
    out.templateFlags = read_u16(data + 22);
}
} // namespace

TESCreature::TESCreature(CreatureFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), model_(std::move(fields.model)),
      bounds_(fields.bounds), data_(fields.data), acbs_(fields.acbs), actorBase_(fields.actorBase),
      attackReach_(fields.attackReach),
      baseScale_(fields.baseScale), footWeight_(fields.footWeight), turnSpeed_(fields.turnSpeed),
      bloodImpactMaterial_(fields.bloodImpactMaterial), soundLevel_(fields.soundLevel), script_(fields.script),
      unarmedAttackEffect_(fields.unarmedAttackEffect), unarmedAttackAnimation_(fields.unarmedAttackAnimation),
      combatStyle_(fields.combatStyle), bodyPartData_(fields.bodyPartData), impactDataSet_(fields.impactDataSet),
      meleeWeaponList_(fields.meleeWeaponList), soundCreature_(fields.soundCreature), deathItem_(fields.deathItem),
      voiceType_(fields.voiceType), templateForm_(fields.templateForm), actorSpells_(std::move(fields.actorSpells)),
      factions_(std::move(fields.factions)), sounds_(std::move(fields.sounds))
{
    set_form_type(kFormType);
}

CreatureFields decode_creature(const std::uint8_t* payload, std::size_t size)
{
    CreatureFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // CSDT selects the type for the following CSDI/CSDC pairs; CSDC belongs to the preceding CSDI.
    std::int32_t currentSoundType = -1;
    bool pendingSound = false;
    std::size_t pendingSoundIndex = 0;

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
                result.error = "CREA OBND is shorter than 12 bytes";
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
            // MODT is the texture list, MODD/MOSD are model flags and MODS is the texture-swap list, not paths.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI")
        {
            if (!read_form_id(data, field.payloadSize, result.script, "SCRI", result.error))
                return result;
        }
        else if (tag == "SPLO")
        {
            FormId spell = 0;
            if (!read_form_id(data, field.payloadSize, spell, "SPLO", result.error))
                return result;
            result.actorSpells.push_back(spell);
        }
        else if (tag == "EITM")
        {
            if (!read_form_id(data, field.payloadSize, result.unarmedAttackEffect, "EITM", result.error))
                return result;
        }
        else if (tag == "EAMT")
        {
            // Unarmed attack animation is a uint16 (TESFile::GetChunkData(&touchAmount)).
            if (field.payloadSize < 2)
            {
                result.error = "CREA EAMT is shorter than 2 bytes";
                return result;
            }
            result.unarmedAttackAnimation = read_u16(data);
        }
        else if (tag == "SNAM")
        {
            // CreatureFactionEntry is eight bytes: FormId, rank, one byte, one uint16.
            if (field.payloadSize < 8)
            {
                result.error = "CREA SNAM is shorter than 8 bytes";
                return result;
            }
            CreatureFaction faction;
            faction.faction = read_u32(data);
            faction.rank = data[4];
            faction.unknown05 = data[5];
            faction.unknown06 = read_u16(data + 6);
            result.factions.push_back(faction);
        }
        else if (tag == "INAM")
        {
            if (!read_form_id(data, field.payloadSize, result.deathItem, "INAM", result.error))
                return result;
        }
        else if (tag == "VTCK")
        {
            if (!read_form_id(data, field.payloadSize, result.voiceType, "VTCK", result.error))
                return result;
        }
        else if (tag == "TPLT")
        {
            if (!read_form_id(data, field.payloadSize, result.templateForm, "TPLT", result.error))
                return result;
        }
        else if (tag == "ACBS")
        {
            // The reference reads 0x18 bytes; a longer chunk keeps only the first 0x18, as the retail read does.
            if (field.payloadSize < kCreatureAcbsBytes)
            {
                result.error = "CREA ACBS is shorter than 24 bytes";
                return result;
            }
            std::memcpy(result.acbs.data(), data, kCreatureAcbsBytes);
            parse_acbs(data, result.actorBase);
        }
        else if (tag == "DATA")
        {
            // The reference reads the four-byte TypedData prefix; the remaining 13 documented bytes are not mirrored.
            if (field.payloadSize < CreatureData::kWireSize)
            {
                result.error = "CREA DATA is shorter than 4 bytes";
                return result;
            }
            result.data.type = data[0];
            result.data.combatSkill = data[1];
            result.data.magicSkill = data[2];
            result.data.stealthSkill = data[3];
        }
        else if (tag == "RNAM")
        {
            // Attack reach: one byte, or the four-byte legacy spelling read as a uint32 and truncated.
            if (field.payloadSize < 1)
            {
                result.error = "CREA RNAM is shorter than 1 byte";
                return result;
            }
            result.attackReach = data[0];
        }
        else if (tag == "ZNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.combatStyle, "ZNAM", result.error))
                return result;
        }
        else if (tag == "PNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.bodyPartData, "PNAM", result.error))
                return result;
        }
        else if (tag == "TNAM")
        {
            if (!read_f32_tag(data, field.payloadSize, result.turnSpeed, "TNAM", result.error))
                return result;
        }
        else if (tag == "BNAM")
        {
            if (!read_f32_tag(data, field.payloadSize, result.baseScale, "BNAM", result.error))
                return result;
        }
        else if (tag == "WNAM")
        {
            if (!read_f32_tag(data, field.payloadSize, result.footWeight, "WNAM", result.error))
                return result;
        }
        else if (tag == "NAM4")
        {
            if (!read_u32_tag(data, field.payloadSize, result.bloodImpactMaterial, "NAM4", result.error))
                return result;
        }
        else if (tag == "NAM5")
        {
            std::uint32_t level = 1;
            if (!read_u32_tag(data, field.payloadSize, level, "NAM5", result.error))
                return result;
            // The reference clamps anything above 3 to the default sound level 1.
            result.soundLevel = level > 3u ? 1u : level;
        }
        else if (tag == "CSCR")
        {
            if (!read_form_id(data, field.payloadSize, result.soundCreature, "CSCR", result.error))
                return result;
        }
        else if (tag == "CSDT")
        {
            if (field.payloadSize < 4)
            {
                result.error = "CREA CSDT is shorter than 4 bytes";
                return result;
            }
            // Applies to the CSDI/CSDC pairs that follow, until another CSDT replaces it.
            currentSoundType = static_cast<std::int32_t>(read_u32(data));
        }
        else if (tag == "CSDI")
        {
            FormId sound = 0;
            if (!read_form_id(data, field.payloadSize, sound, "CSDI", result.error))
                return result;
            result.sounds.push_back({currentSoundType, sound, 0});
            pendingSound = true;
            pendingSoundIndex = result.sounds.size() - 1;
        }
        else if (tag == "CSDC")
        {
            if (field.payloadSize < 1)
            {
                result.error = "CREA CSDC is shorter than 1 byte";
                return result;
            }
            if (pendingSound)
            {
                result.sounds[pendingSoundIndex].chance = data[0];
                pendingSound = false;
            }
        }
        else if (tag == "CNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.impactDataSet, "CNAM", result.error))
                return result;
        }
        else if (tag == "LNAM")
        {
            if (!read_form_id(data, field.payloadSize, result.meleeWeaponList, "LNAM", result.error))
                return result;
        }
        // CNTO/COED, AIAD, PKID, KFFZ, NIFZ/NIFT, DEST/DSTD and NAM0/NAM1 belong to components outside this data
        // class and are skipped. The reference switch also has no default case, so unknown tags are ignored.
    }
    return result;
}

FormBase* construct_creature_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_creature(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESCreature(std::move(fields));
}

void register_creature_form()
{
    register_form_constructor(43, sizeof(TESCreature), &construct_creature_record);
}
