#include "form_factory.hpp"
#include "tes_object_weap.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
}

void put_float(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32(out, bits);
}

void put_u16_at(std::vector<std::uint8_t>& out, std::size_t offset, std::uint16_t value)
{
    out[offset] = static_cast<std::uint8_t>(value & 0xff);
    out[offset + 1] = static_cast<std::uint8_t>(value >> 8);
}

void put_u32_at(std::vector<std::uint8_t>& out, std::size_t offset, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        out[offset + shift / 8] = static_cast<std::uint8_t>(value >> shift);
}

void put_float_at(std::vector<std::uint8_t>& out, std::size_t offset, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32_at(out, offset, bits);
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

std::vector<std::uint8_t> form_id(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

// The current 15-byte TESForm::LoadData block: int32 value, uint32 health, float weight, uint16 damage, uint8 clip.
std::vector<std::uint8_t> weapon_data(std::int32_t value, std::uint32_t health, float weight, std::uint16_t damage,
                                      std::uint8_t clipRounds)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    put_u32(data, health);
    put_float(data, weight);
    put_u16(data, damage);
    data.push_back(clipRounds);
    return data;
}

std::vector<std::uint8_t> dnam_wire()
{
    std::vector<std::uint8_t> data(WeaponDnam::kWireSize, 0);
    data[0] = 3;                             // weapon type 3
    data[0x0d] = 230;                        // valid grip animation
    put_u32_at(data, 0x24, 0x0000abcdu);     // projectile FormID
    data[0x29] = 100;                        // attack animation
    data[0x2a] = 2;                          // projectile count
    put_u32_at(data, 0x68, 45);              // weapon skill (valid range is 32..45)
    put_float_at(data, 0x74, 2.5f);          // limb damage multiplier
    put_u32_at(data, 0x78, 18);              // resistance type (valid)
    put_float_at(data, 0x80, 0.2f);          // minimum semi-automatic fire delay
    put_float_at(data, 0x84, 0.6f);          // maximum semi-automatic fire delay
    return data;
}

std::vector<std::uint8_t> crdt_wire(std::uint16_t damage, float chance, std::uint8_t effectOnDeath,
                                    std::uint32_t effect)
{
    std::vector<std::uint8_t> data(WeaponCriticalBlock::kWireSize, 0);
    put_u16_at(data, 0, damage);
    put_float_at(data, 4, chance);
    data[8] = effectOnDeath;
    put_u32_at(data, 12, effect);
    return data;
}

std::vector<std::uint8_t> vats_wire(std::uint32_t spell, float skill, float multiplier, float actionPoints,
                                    std::uint8_t silent, std::uint8_t modRequired, std::uint8_t flags)
{
    std::vector<std::uint8_t> data(WeaponVatsBlock::kWireSize, 0);
    put_u32_at(data, 0, spell);
    put_float_at(data, 4, skill);
    put_float_at(data, 8, multiplier);
    put_float_at(data, 12, actionPoints);
    data[16] = silent;
    data[17] = modRequired;
    data[18] = flags;
    return data;
}
} // namespace

TEST_CASE(decode_weap_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("10mmPistol"));
    put_tag(payload, "OBND", obnd(-3, -4, -5, 6, 8, 10));
    put_tag(payload, "FULL", text("10mm Pistol"));
    put_tag(payload, "MODL", text("weapons\\1handpistol\\10mmpistol.nif"));
    put_tag(payload, "SCRI", form_id(0x00011111));
    put_tag(payload, "DATA", weapon_data(-1000, 150, 3.5f, 42, 12));
    put_tag(payload, "DNAM", dnam_wire());
    put_tag(payload, "CRDT", crdt_wire(0x1234, 1.5f, 0, 0x000abcde));
    put_tag(payload, "VATS", vats_wire(0x00098765, 10.0f, 1.0f, 5.0f, 0, 1, 0xa5));
    put_tag(payload, "NAM0", form_id(0x00022222));
    put_tag(payload, "EFSD", form_id(0x00033333));
    put_tag(payload, "INAM", form_id(0x00044444));
    put_tag(payload, "YNAM", form_id(0x00055555));
    put_tag(payload, "ZNAM", form_id(0x00066666));
    put_tag(payload, "SNAM", form_id(0x00077777));
    put_tag(payload, "SNAM", form_id(0x00088888));
    put_tag(payload, "XNAM", form_id(0x00099999));
    put_tag(payload, "NAM7", form_id(0x000aaaaa));
    put_tag(payload, "TNAM", form_id(0x000bbbbb));
    put_tag(payload, "NAM6", form_id(0x000ccccc));
    put_tag(payload, "UNAM", form_id(0x000ddddd));
    put_tag(payload, "NAM9", form_id(0x000eeeee));
    put_tag(payload, "NAM8", form_id(0x000fffff));
    put_tag(payload, "WMS1", form_id(0x00111111));
    put_tag(payload, "WMS2", form_id(0x00222222));
    put_tag(payload, "WMS1", form_id(0x00333333));
    put_tag(payload, "WMI1", form_id(0x00444444));
    put_tag(payload, "WMI2", form_id(0x00555555));
    put_tag(payload, "WMI3", form_id(0x00666666));

    const auto fields = decode_weap(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("10mmPistol"));
    CHECK_EQ(fields.fullName, std::string("10mm Pistol"));
    CHECK_EQ(fields.model, std::string("weapons\\1handpistol\\10mmpistol.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -3);
    CHECK_EQ(fields.bounds.min[2], -5);
    CHECK_EQ(fields.bounds.max[0], 6);
    CHECK_EQ(fields.bounds.max[2], 10);
    CHECK_EQ(fields.script, 0x00011111u);

    // DATA is the 15-byte value/health/weight/damage/clip block.
    CHECK_EQ(fields.value, -1000);
    CHECK_EQ(fields.health, 150u);
    CHECK_EQ(fields.weight, 3.5f);
    CHECK_EQ(fields.damage, 42u);
    CHECK_EQ(fields.clipRounds, 12u);

    // DNAM comes back through decode_weapon_dnam.
    CHECK_EQ(fields.dnam.weapon_type(), 3u);
    CHECK_EQ(fields.dnam.projectile_id(), 0x0000abcdu);
    CHECK_EQ(fields.dnam.grip_animation(), 230u);
    CHECK_EQ(fields.dnam.attack_animation(), 100u);
    CHECK_EQ(fields.dnam.projectile_count(), 2u);
    CHECK_EQ(fields.dnam.limb_damage_multiplier(), 2.5f);
    CHECK_EQ(fields.dnam.wire[0x68], 45u);
    CHECK_EQ(fields.dnam.wire[0x78], 18u);
    CHECK_EQ(fields.dnam.minimum_fire_delay(), 0.2f);
    CHECK_EQ(fields.dnam.maximum_fire_delay(), 0.6f);

    // CRDT and VATS come back through their shared decoders.
    CHECK_EQ(fields.critical.damage(), 0x1234u);
    CHECK_EQ(fields.critical.chance_multiplier(), 1.5f);
    CHECK_EQ(fields.critical.effect_on_death(), false);
    CHECK_EQ(fields.critical.effect_id(), 0x000abcdeu);
    CHECK_EQ(fields.vats.attack_spell_id(), 0x00098765u);
    CHECK_EQ(fields.vats.skill(), 10.0f);
    CHECK_EQ(fields.vats.damage_multiplier(), 1.0f);
    CHECK_EQ(fields.vats.action_point_cost(), 5.0f);
    CHECK_EQ(fields.vats.silent(), false);
    CHECK_EQ(fields.vats.mod_required(), true);
    CHECK_EQ(fields.vats.flags(), 0xa5u);

    CHECK_EQ(fields.ammo, 0x00022222u);
    CHECK_EQ(fields.scopeEffect, 0x00033333u);
    CHECK_EQ(fields.impactDataSet, 0x00044444u);
    CHECK_EQ(fields.pickupSound, 0x00055555u);
    CHECK_EQ(fields.putdownSound, 0x00066666u);
    CHECK_EQ(fields.attackSound, 0x00077777u);
    CHECK_EQ(fields.distantAttackSound, 0x00088888u);
    CHECK_EQ(fields.attackSound2, 0x00099999u);
    CHECK_EQ(fields.attackLoopSound, 0x000aaaaau);
    CHECK_EQ(fields.attackFailSound, 0x000bbbbbu);
    CHECK_EQ(fields.meleeBlockSound, 0x000cccccu);
    CHECK_EQ(fields.idleSound, 0x000dddddu);
    CHECK_EQ(fields.equipSound, 0x000eeeeeu);
    CHECK_EQ(fields.unequipSound, 0x000fffffu);
    CHECK_EQ(fields.modAttackSound, 0x00111111u);
    CHECK_EQ(fields.modDistantAttackSound, 0x00222222u);
    CHECK_EQ(fields.modAttackSound2, 0x00333333u);

    CHECK_EQ(fields.mods.size(), 3u);
    CHECK_EQ(fields.mods[0], 0x00444444u);
    CHECK_EQ(fields.mods[1], 0x00555555u);
    CHECK_EQ(fields.mods[2], 0x00666666u);
}

TEST_CASE(decode_weap_applies_the_shared_weapon_data_defaults_and_sanitization)
{
    std::vector<std::uint8_t> dnam(WeaponDnam::kWireSize, 0);
    dnam[0] = 14;          // invalid type: the helper clears it
    dnam[0x0d] = 10;       // invalid grip animation
    dnam[0x29] = 100;
    put_u32_at(dnam, 0x68, 7);   // invalid weapon skill
    put_u32_at(dnam, 0x78, 4);   // invalid resistance
    put_float_at(dnam, 0x80, 0.3f);
    put_float_at(dnam, 0x84, 0.7f);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", dnam);
    put_tag(payload, "CRDT", crdt_wire(7, 0.0f, 1, 0));
    put_tag(payload, "VATS", vats_wire(0, 0.0f, 0.0f, 0.0f, 1, 0, 0));

    const auto fields = decode_weap(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.dnam.weapon_type(), 0u);
    CHECK_EQ(fields.dnam.grip_animation(), 255u);
    CHECK_EQ(fields.dnam.limb_damage_multiplier(), 1.0f);
    CHECK_EQ(fields.dnam.wire[0x68], 45u);
    CHECK_EQ(fields.dnam.wire[0x78], 0xffu);
    CHECK_EQ(fields.dnam.minimum_fire_delay(), 0.3f);
    CHECK_EQ(fields.dnam.maximum_fire_delay(), 0.7f);

    CHECK_EQ(fields.critical.damage(), 7u);
    CHECK_EQ(fields.critical.chance_multiplier(), 0.0f);
    CHECK_EQ(fields.critical.effect_on_death(), true);
    CHECK_EQ(fields.critical.effect_id(), 0u);

    CHECK_EQ(fields.vats.attack_spell_id(), 0u);
    CHECK_EQ(fields.vats.skill(), 0.0f);
    CHECK_EQ(fields.vats.damage_multiplier(), 0.0f);
    CHECK_EQ(fields.vats.action_point_cost(), 0.0f);
    CHECK_EQ(fields.vats.silent(), true);
    CHECK_EQ(fields.vats.mod_required(), false);
    CHECK_EQ(fields.vats.flags(), 0u);
}

TEST_CASE(decode_weap_mirrors_the_snam_and_wms1_slot_order)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "SNAM", form_id(0x00010001));
        put_tag(payload, "SNAM", form_id(0x00010002));
        const auto fields = decode_weap(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.attackSound, 0x00010001u);
        CHECK_EQ(fields.distantAttackSound, 0x00010002u);
    }
    {
        // With no WMS2 both WMS1 chunks reach SetModAttackSound and the last one wins; the reference's probe is the
        // distant slot, not the second attack slot.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "WMS1", form_id(0x00020001));
        put_tag(payload, "WMS1", form_id(0x00020002));
        const auto fields = decode_weap(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.modAttackSound, 0x00020002u);
        CHECK_EQ(fields.modAttackSound2, 0u);
        CHECK_EQ(fields.modDistantAttackSound, 0u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "WMS2", form_id(0x00030001));
        put_tag(payload, "WMS1", form_id(0x00030002));
        const auto fields = decode_weap(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.modDistantAttackSound, 0x00030001u);
        CHECK_EQ(fields.modAttackSound2, 0x00030002u);
        CHECK_EQ(fields.modAttackSound, 0u);
    }
}

TEST_CASE(decode_weap_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_weap(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.value, 0);
    CHECK_EQ(fields.health, 0u);
    CHECK_EQ(fields.weight, 0.0f);
    CHECK_EQ(fields.damage, 0u);
    CHECK_EQ(fields.clipRounds, 0u);

    // ResetFormData's WeaponProperties defaults are supplied by the shared DNAM helper.
    CHECK_EQ(fields.dnam.weapon_type(), 0u);
    CHECK_EQ(fields.dnam.projectile_id(), 0u);
    CHECK_EQ(fields.dnam.grip_animation(), 255u);
    CHECK_EQ(fields.dnam.limb_damage_multiplier(), 1.0f);
    CHECK_EQ(fields.dnam.wire[0x68], 45u);
    CHECK_EQ(fields.dnam.wire[0x78], 0xffu);
    CHECK_EQ(fields.dnam.minimum_fire_delay(), 0.1f);
    CHECK_EQ(fields.dnam.maximum_fire_delay(), 0.5f);

    CHECK_EQ(fields.critical.damage(), 0u);
    CHECK_EQ(fields.critical.chance_multiplier(), 1.0f);
    CHECK_EQ(fields.critical.effect_on_death(), true);
    CHECK_EQ(fields.critical.effect_id(), 0u);
    CHECK_EQ(fields.vats.attack_spell_id(), 0u);
    CHECK_EQ(fields.vats.skill(), 0.0f);
    CHECK_EQ(fields.vats.damage_multiplier(), 0.0f);
    CHECK_EQ(fields.vats.action_point_cost(), 0.0f);
    CHECK_EQ(fields.vats.silent(), true);
    CHECK_EQ(fields.vats.mod_required(), false);

    CHECK_EQ(fields.ammo, 0u);
    CHECK_EQ(fields.scopeEffect, 0u);
    CHECK_EQ(fields.impactDataSet, 0u);
    CHECK_EQ(fields.pickupSound, 0u);
    CHECK_EQ(fields.putdownSound, 0u);
    CHECK_EQ(fields.attackSound, 0u);
    CHECK_EQ(fields.distantAttackSound, 0u);
    CHECK_EQ(fields.attackSound2, 0u);
    CHECK_EQ(fields.attackLoopSound, 0u);
    CHECK_EQ(fields.attackFailSound, 0u);
    CHECK_EQ(fields.meleeBlockSound, 0u);
    CHECK_EQ(fields.idleSound, 0u);
    CHECK_EQ(fields.equipSound, 0u);
    CHECK_EQ(fields.unequipSound, 0u);
    CHECK_EQ(fields.modAttackSound, 0u);
    CHECK_EQ(fields.modAttackSound2, 0u);
    CHECK_EQ(fields.modDistantAttackSound, 0u);
    CHECK(fields.mods.empty());
}

TEST_CASE(decode_weap_rejects_short_fixed_size_chunks)
{
    struct Case
    {
        const char* tag;
        std::vector<std::uint8_t> data;
    };
    const Case cases[] = {
        {"OBND", std::vector<std::uint8_t>(8, 0)},
        {"SCRI", std::vector<std::uint8_t>{0x01, 0x00}},
        {"NAM0", std::vector<std::uint8_t>{0x01, 0x00}},
        {"DATA", std::vector<std::uint8_t>(14, 0)},
        {"CRDT", std::vector<std::uint8_t>(WeaponCriticalBlock::kWireSize - 1, 0)},
        {"EFSD", std::vector<std::uint8_t>{0x01, 0x00}},
        {"INAM", std::vector<std::uint8_t>{0x01, 0x00}},
        {"SNAM", std::vector<std::uint8_t>{0x01, 0x00}},
        {"WMS1", std::vector<std::uint8_t>{0x01, 0x00}},
        {"WMI1", std::vector<std::uint8_t>{0x01, 0x00}},
    };

    for (const auto& chunk : cases)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, chunk.tag, chunk.data);
        const auto fields = decode_weap(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(chunk.tag) != std::string::npos);
    }

    // A longer DATA block is accepted; the extra bytes are not part of the component sequence.
    std::vector<std::uint8_t> data = weapon_data(1, 2, 3.0f, 4, 5);
    data.push_back(0xaa);
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", data);
    const auto fields = decode_weap(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.value, 1);
    CHECK_EQ(fields.clipRounds, 5u);
}

TEST_CASE(decode_weap_zero_fills_a_short_dnam)
{
    // TESFile::GetChunkData zero-fills the 0xcc-byte destination and copies min(size, 0xcc); the leading bytes decode
    // normally and the zero tail is then run through the current-version defaults.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{0x02, 0x00, 0x00, 0x00});

    const auto fields = decode_weap(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.dnam.weapon_type(), 2u);
    CHECK_EQ(fields.dnam.projectile_id(), 0u);
    CHECK_EQ(fields.dnam.projectile_count(), 0u);
    CHECK_EQ(fields.dnam.grip_animation(), 255u);
    CHECK_EQ(fields.dnam.limb_damage_multiplier(), 1.0f);
    CHECK_EQ(fields.dnam.minimum_fire_delay(), 0.1f);
    CHECK_EQ(fields.dnam.maximum_fire_delay(), 0.5f);
}

TEST_CASE(decode_weap_ignores_model_auxiliaries_and_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("weapons\\rifle.nif"));
    put_tag(payload, "MOD2", text("shellcasing.nif"));
    put_tag(payload, "MOD3", text("scope.nif"));
    put_tag(payload, "MOD4", text("world.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x5a));   // model data, not a path
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0x01});
    put_tag(payload, "MOSD", std::vector<std::uint8_t>{0x02});
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0, 0, 0, 0});
    put_tag(payload, "ICON", text("icon.dds"));
    put_tag(payload, "EITM", form_id(0x00012346));
    put_tag(payload, "ETYP", form_id(7));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));

    const auto fields = decode_weap(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("weapons\\rifle.nif"));
}

TEST_CASE(weap_constructs_through_the_factory)
{
    register_weap_form();

    // The reference's own sizeof assertion for type 40.
    const auto* entry = reference_form_type(40);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x388u);
    CHECK_EQ(port_form_size(40), sizeof(TESObjectWEAP));

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("LaserRifle"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "FULL", text("Laser Rifle"));
    put_tag(payload, "MODL", text("weapons\\rifle\\laserrifle.nif"));
    put_tag(payload, "SCRI", form_id(0x00011111));
    put_tag(payload, "DATA", weapon_data(2200, 100, 8.0f, 23, 24));
    put_tag(payload, "DNAM", dnam_wire());
    put_tag(payload, "CRDT", crdt_wire(15, 2.0f, 1, 0x000abcde));
    put_tag(payload, "VATS", vats_wire(0x00098765, 25.0f, 1.5f, 20.0f, 1, 0, 0x03));
    put_tag(payload, "NAM0", form_id(0x00022222));
    put_tag(payload, "EFSD", form_id(0x00033333));
    put_tag(payload, "SNAM", form_id(0x00077777));
    put_tag(payload, "WMI1", form_id(0x00444444));

    alignas(FormBase) unsigned char memory[4096] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(40, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 40u);

    auto* weap = static_cast<TESObjectWEAP*>(form);
    CHECK_EQ(weap->editor_id(), std::string("LaserRifle"));
    CHECK_EQ(weap->model(), std::string("weapons\\rifle\\laserrifle.nif"));
    CHECK_EQ(weap->full_name(), std::string("Laser Rifle"));
    CHECK(weap->bounds().present);
    CHECK_EQ(weap->value(), 2200);
    CHECK_EQ(weap->health(), 100u);
    CHECK_EQ(weap->weight(), 8.0f);
    CHECK_EQ(weap->damage(), 23u);
    CHECK_EQ(weap->clip_rounds(), 24u);
    CHECK_EQ(weap->dnam().projectile_id(), 0x0000abcdu);
    CHECK_EQ(weap->critical().damage(), 15u);
    CHECK_EQ(weap->critical().chance_multiplier(), 2.0f);
    CHECK_EQ(weap->vats().attack_spell_id(), 0x00098765u);
    CHECK_EQ(weap->vats().flags(), 0x03u);
    CHECK_EQ(weap->ammo(), 0x00022222u);
    CHECK_EQ(weap->scope_effect(), 0x00033333u);
    CHECK_EQ(weap->attack_sound(), 0x00077777u);
    CHECK_EQ(weap->mods().size(), 1u);
    CHECK_EQ(weap->mods()[0], 0x00444444u);
    CHECK_EQ(weap->mod_attack_sound(), 0u);

    // Registration is one per type.
    CHECK(!register_form_constructor(40, sizeof(TESObjectWEAP), &construct_weap_record));
    weap->~TESObjectWEAP();
}

TEST_CASE(weap_factory_refuses_a_malformed_record)
{
    register_weap_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[4096] = {};
    const char* error = nullptr;
    CHECK(construct_form(40, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(std::string(error).find("rejected") != std::string::npos);
}
