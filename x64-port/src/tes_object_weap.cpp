#include "tes_object_weap.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
// FNV retail records are form version 15. decode_weap has no record version, and the shared DNAM helper only
// distinguishes the legacy boundaries (<12, <14) from the current copy; 15 selects the current one.
constexpr std::uint32_t kPortFormVersion = 15;

// TESForm::LoadData's component sequence for a weapon: value, health, weight, damage, clip rounds.
constexpr std::size_t kDataSize = 15;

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

// TESForm::LoadData reaches the float with memcpy, so the bit pattern is copied rather than aliased.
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

bool require_size(WeapFields& result, std::string_view tag, std::size_t actual, std::size_t required)
{
    if (actual >= required)
        return true;
    result.error = std::string("WEAP ") + std::string(tag) + " is shorter than " + std::to_string(required) + " bytes";
    return false;
}

bool read_form_id(WeapFields& result, std::string_view tag, const std::uint8_t* data, std::size_t size, FormId& out)
{
    if (!require_size(result, tag, size, sizeof(FormId)))
        return false;
    out = read_u32(data);
    return true;
}
} // namespace

TESObjectWEAP::TESObjectWEAP(WeapFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      fullName_(std::move(fields.fullName)), script_(fields.script), value_(fields.value), health_(fields.health),
      weight_(fields.weight), damage_(fields.damage), clipRounds_(fields.clipRounds), dnam_(fields.dnam),
      critical_(fields.critical), vats_(fields.vats), ammo_(fields.ammo), scopeEffect_(fields.scopeEffect),
      impactDataSet_(fields.impactDataSet), pickupSound_(fields.pickupSound), putdownSound_(fields.putdownSound),
      attackSound_(fields.attackSound), distantAttackSound_(fields.distantAttackSound), attackSound2_(fields.attackSound2),
      attackLoopSound_(fields.attackLoopSound), attackFailSound_(fields.attackFailSound),
      meleeBlockSound_(fields.meleeBlockSound), idleSound_(fields.idleSound), equipSound_(fields.equipSound),
      unequipSound_(fields.unequipSound), modAttackSound_(fields.modAttackSound),
      modAttackSound2_(fields.modAttackSound2), modDistantAttackSound_(fields.modDistantAttackSound),
      mods_(std::move(fields.mods))
{
    set_form_type(kFormType);
}

WeapFields decode_weap(const std::uint8_t* payload, std::size_t size)
{
    WeapFields result;

    // TESObjectWEAP::ResetFormData leaves WeaponProperties at the same defaults the shared helper starts from: the two
    // semi-automatic fire delays, a grip animation of 255, a limb multiplier of 1.0, weapon skill 45 and resistance -1.
    result.dnam = decode_weapon_dnam(nullptr, 0, kPortFormVersion).data;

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
            // LoadBoundData reads 12 bytes unconditionally; a shorter chunk is malformed, not a default.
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
            // MODL is the model path. MOD2/MOD3/MOD4 are the shell casing, scope and world models and MODT/MODD/MOSD/
            // MODS are model data; reading any of those as a string would overwrite the model with binary data.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "SCRI")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.script))
                return result;
        }
        else if (tag == "NAM0")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.ammo))
                return result;
        }
        else if (tag == "DATA")
        {
            // TESForm::LoadData (0x004861f0) walks the component sequence while its cursor is inside the chunk. For a
            // weapon that is value/health/weight/damage/clip, 15 bytes. Longer chunks are accepted; the tail is unused.
            if (!require_size(result, tag, field.payloadSize, kDataSize))
                return result;
            result.value = read_s32(data);
            result.health = read_u32(data + 4);
            result.weight = read_f32(data + 8);
            result.damage = read_u16(data + 12);
            result.clipRounds = data[14];
        }
        else if (tag == "DNAM")
        {
            // TESObjectWEAP::Load memsets a local WeaponProperties, seeds the two semi-automatic fire delays (0.1 and
            // 0.5) and only then copies the chunk, so a short chunk keeps those defaults beyond its last byte. Pass the
            // real chunk size: the decoder seeds, copies min(size, 0xcc) and leaves the rest zero.
            const auto decoded = decode_weapon_dnam(data, field.payloadSize, kPortFormVersion);
            if (!decoded.error.empty())
            {
                result.error = decoded.error;
                return result;
            }
            result.dnam = decoded.data;
        }
        else if (tag == "CRDT")
        {
            if (!require_size(result, tag, field.payloadSize, WeaponCriticalBlock::kWireSize))
                return result;
            const auto decoded = decode_weapon_critical(data, field.payloadSize);
            if (!decoded.error.empty())
            {
                result.error = decoded.error;
                return result;
            }
            result.critical = decoded.data;
        }
        else if (tag == "VATS")
        {
            // copy_fixed_chunk already zero-fills and truncates; the fixed-width guard was the only blocker.
            const auto decoded = decode_weapon_vats(data, field.payloadSize);
            if (!decoded.error.empty())
            {
                result.error = decoded.error;
                return result;
            }
            result.vats = decoded.data;
        }
        else if (tag == "EFSD")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.scopeEffect))
                return result;
        }
        else if (tag == "INAM")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.impactDataSet))
                return result;
        }
        else if (tag == "YNAM")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.pickupSound))
                return result;
        }
        else if (tag == "ZNAM")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.putdownSound))
                return result;
        }
        else if (tag == "SNAM")
        {
            // Load calls SetDistantAttackSound when GetAttackSound(false) already returns a sound, otherwise
            // SetAttackSound. The first SNAM therefore fills the attack slot and a second one the distant slot.
            FormId id = 0;
            if (!read_form_id(result, tag, data, field.payloadSize, id))
                return result;
            if (result.attackSound == 0)
                result.attackSound = id;
            else
                result.distantAttackSound = id;
        }
        else if (tag == "XNAM")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.attackSound2))
                return result;
        }
        else if (tag == "NAM7")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.attackLoopSound))
                return result;
        }
        else if (tag == "TNAM")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.attackFailSound))
                return result;
        }
        else if (tag == "NAM6")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.meleeBlockSound))
                return result;
        }
        else if (tag == "UNAM")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.idleSound))
                return result;
        }
        else if (tag == "NAM9")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.equipSound))
                return result;
        }
        else if (tag == "NAM8")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.unequipSound))
                return result;
        }
        else if (tag == "WMS1")
        {
            // Load probes GetModDistantAttackSound() (WMS2's slot) before choosing SetModAttackSound2; mirror that
            // order rather than counting WMS1 chunks.
            FormId id = 0;
            if (!read_form_id(result, tag, data, field.payloadSize, id))
                return result;
            if (result.modDistantAttackSound == 0)
                result.modAttackSound = id;
            else
                result.modAttackSound2 = id;
        }
        else if (tag == "WMS2")
        {
            if (!read_form_id(result, tag, data, field.payloadSize, result.modDistantAttackSound))
                return result;
        }
        else if (tag == "WMI1" || tag == "WMI2" || tag == "WMI3")
        {
            FormId id = 0;
            if (!read_form_id(result, tag, data, field.payloadSize, id))
                return result;
            result.mods.push_back(id);
        }
        // MODD/MOSD/MODT/MODS, MOD2/MOD3/MOD4, ICON/MICO, EITM/ENAM, EAMT/ANAM, DEST/DSTD, REPL, ETYP, BIPL,
        // WNAM/WNM1-WNM7, MWD1-MWD7/MWT1-MWT7, NNAM, VANM and VNAM remain with their components or consumers;
        // everything else is ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_weap_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_weap(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectWEAP(std::move(fields));
}

void register_weap_form()
{
    register_form_constructor(TESObjectWEAP::kFormType, sizeof(TESObjectWEAP), &construct_weap_record);
}
