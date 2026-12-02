#include "form_factory.hpp"
#include "tes_object_armo.hpp"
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

// BMDT for form versions below 11: uint16 slots, uint8 general flags and one alignment byte.
std::vector<std::uint8_t> bmdt_old(std::uint16_t slots, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    put_u16(data, slots);
    data.push_back(flags);
    data.push_back(0);
    return data;
}

// BMDT for current records: BipedModelForm's uint32 slots, uint8 general flags and three pad bytes.
std::vector<std::uint8_t> bmdt_new(std::uint32_t slots, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    put_u32(data, slots);
    data.push_back(flags);
    data.resize(8, 0);
    return data;
}

// Current FNV DATA: int32 value, uint32 health, float weight.
std::vector<std::uint8_t> data_current(std::int32_t value, std::uint32_t health, float weight)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    put_u32(data, health);
    put_float(data, weight);
    return data;
}

// Legacy 14-byte DATA chunk. Only its first uint16 (the old armor rating) is read; the remaining bytes are the old
// layout's value/health/weight and the reference ignores them.
std::vector<std::uint8_t> data_legacy(std::uint16_t rating, std::int32_t value, std::uint32_t health, float weight)
{
    std::vector<std::uint8_t> data;
    put_u16(data, rating);
    put_u32(data, static_cast<std::uint32_t>(value));
    put_u32(data, health);
    put_float(data, weight);
    return data;
}

// DNAM / ArmorData: uint16 rating, uint16 unused, float damage threshold, flags, subtype, two pad bytes.
std::vector<std::uint8_t> dnam(std::uint16_t rating, float damageThreshold, std::uint8_t flags, std::uint8_t subtype)
{
    std::vector<std::uint8_t> data;
    put_u16(data, rating);
    put_u16(data, 0);
    put_float(data, damageThreshold);
    data.push_back(flags);
    data.push_back(subtype);
    data.push_back(0);
    data.push_back(0);
    return data;
}
} // namespace

TEST_CASE(decode_armo_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultSuit"));
    put_tag(payload, "OBND", obnd(-3, -4, -5, 6, 8, 10));
    put_tag(payload, "FULL", text("Vault 101 Jumpsuit"));
    put_tag(payload, "MODL", text("armor\\vaultsuit.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "EITM", form_id(0x00012346));
    put_tag(payload, "EAMT", std::vector<std::uint8_t>{0x2c, 0x01});
    put_tag(payload, "BMDT", bmdt_new(0x0000000f, 0x11));
    put_tag(payload, "DATA", data_current(-120, 250, 3.5f));
    put_tag(payload, "DNAM", dnam(5300, 12.5f, 0x03, 2));
    put_tag(payload, "BIPL", form_id(0x00012347));
    put_tag(payload, "REPL", form_id(0x00012348));
    put_tag(payload, "ETYP", form_id(7));

    const auto fields = decode_armo(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("VaultSuit"));
    CHECK_EQ(fields.fullName, std::string("Vault 101 Jumpsuit"));
    CHECK_EQ(fields.model, std::string("armor\\vaultsuit.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -3);
    CHECK_EQ(fields.bounds.min[2], -5);
    CHECK_EQ(fields.bounds.max[0], 6);
    CHECK_EQ(fields.bounds.max[2], 10);
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.enchantment, 0x00012346u);
    CHECK_EQ(fields.enchantmentAmount, 0x012cu);
    CHECK_EQ(fields.partMask, 0x0000000fu);
    CHECK_EQ(fields.bipedFlags, 0x01u);
    CHECK_EQ(fields.value, -120);
    CHECK_EQ(fields.health, 250u);
    CHECK_EQ(fields.weight, 3.5f);
    CHECK_EQ(fields.armorRating, 5300u);
    CHECK_EQ(fields.damageThreshold, 12.5f);
    CHECK_EQ(fields.armorFlags, 0x03u);
    CHECK_EQ(fields.armorSubtype, 2u);
    CHECK_EQ(fields.addOns.size(), 1u);
    CHECK_EQ(fields.addOns[0], 0x00012347u);
    CHECK_EQ(fields.repairList, 0x00012348u);
    CHECK_EQ(fields.equipType, 7);
    CHECK(fields.bounds.radius() > 0.0f);
}

TEST_CASE(decode_armo_handles_both_bmdt_layouts)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "BMDT", bmdt_old(0x0007, 0x11));
        const auto fields = decode_armo(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.partMask, 0x0007u);
        CHECK_EQ(fields.bipedFlags, 0x01u);   // bit 0x10 is cleared in both branches
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "BMDT", bmdt_new(0x0000000f, 0x11));
        const auto fields = decode_armo(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.partMask, 0x0000000fu);
        CHECK_EQ(fields.bipedFlags, 0x01u);
    }
}

TEST_CASE(decode_armo_reads_current_and_legacy_data)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", data_current(40, 300, 12.25f));
        const auto fields = decode_armo(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.value, 40);
        CHECK_EQ(fields.health, 300u);
        CHECK_EQ(fields.weight, 12.25f);
        CHECK_EQ(fields.armorRating, 0u);   // the rating is a DNAM field in the current layout
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", data_legacy(725, 15, 200, 5.5f));
        const auto fields = decode_armo(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.armorRating, 725u);
        // TESObjectARMOOldData is only the 2-byte rating; the memcpy copies just that word and clears cFlags.
        CHECK_EQ(fields.value, 0);
        CHECK_EQ(fields.health, 0u);
        CHECK_EQ(fields.weight, 0.0f);
        CHECK_EQ(fields.armorFlags, 0u);
    }
    {
        // DNAM follows DATA and therefore replaces the legacy rating, as the reference chunk loop does.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", data_legacy(725, 15, 200, 5.5f));
        put_tag(payload, "DNAM", dnam(900, 4.0f, 0x01, 3));
        const auto fields = decode_armo(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.armorRating, 900u);
        CHECK_EQ(fields.value, 0);
        CHECK_EQ(fields.health, 0u);
        CHECK_EQ(fields.weight, 0.0f);
        CHECK_EQ(fields.damageThreshold, 4.0f);
        CHECK_EQ(fields.armorFlags, 0x01u);
        CHECK_EQ(fields.armorSubtype, 3u);
    }
}

TEST_CASE(decode_armo_preserves_add_on_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "BIPL", form_id(0x00011111));
    put_tag(payload, "BIPL", form_id(0x00022222));

    const auto fields = decode_armo(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.addOns.size(), 2u);
    CHECK_EQ(fields.addOns[0], 0x00011111u);
    CHECK_EQ(fields.addOns[1], 0x00022222u);

    TESObjectARMO armo(fields);
    CHECK_EQ(armo.biped_model_list(), 0x00022222u);   // the reference's single pointer keeps the last BIPL
    CHECK_EQ(armo.add_ons().size(), 2u);
}

TEST_CASE(decode_armo_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_armo(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.enchantment, 0u);
    CHECK_EQ(fields.enchantmentAmount, 0u);
    CHECK_EQ(fields.partMask, 0u);
    CHECK_EQ(fields.bipedFlags, 0u);
    CHECK_EQ(fields.value, 0);
    CHECK_EQ(fields.health, 0u);
    CHECK_EQ(fields.weight, 0.0f);
    CHECK_EQ(fields.armorRating, 0u);
    CHECK_EQ(fields.damageThreshold, 0.0f);
    CHECK_EQ(fields.armorFlags, 0u);
    CHECK_EQ(fields.armorSubtype, 0u);
    CHECK(fields.addOns.empty());
    CHECK_EQ(fields.repairList, 0u);
    CHECK_EQ(fields.equipType, -1);   // BGSEquipType::ET_NONE
}

TEST_CASE(decode_armo_rejects_short_fixed_size_chunks)
{
    struct Case
    {
        const char* tag;
        std::vector<std::uint8_t> data;
    };
    const Case cases[] = {
        {"OBND", std::vector<std::uint8_t>(8, 0)},
        {"DATA", std::vector<std::uint8_t>(8, 0)},
        {"BMDT", std::vector<std::uint8_t>{0x01, 0x00}},
        {"SCRI", std::vector<std::uint8_t>{0x01, 0x00}},
        {"EAMT", std::vector<std::uint8_t>{0x01}},
        {"BIPL", std::vector<std::uint8_t>{0x01, 0x00}},
        {"REPL", std::vector<std::uint8_t>{0x01, 0x00}},
        {"ETYP", std::vector<std::uint8_t>{0x01, 0x00}},
    };

    for (const auto& chunk : cases)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, chunk.tag, chunk.data);
        const auto fields = decode_armo(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(chunk.tag) != std::string::npos);
    }
}

TEST_CASE(decode_armo_ignores_model_auxiliaries_and_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("meshes\\armor.nif"));
    put_tag(payload, "MOD2", text("meshes\\female.nif"));
    put_tag(payload, "MOD3", text("meshes\\ground.nif"));
    put_tag(payload, "MOD4", text("meshes\\ground_f.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x5a));   // texture list entry, not a path
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0x01});
    put_tag(payload, "MOSD", std::vector<std::uint8_t>{0x02});
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0, 0, 0, 0});
    put_tag(payload, "BMCT", text("ragdoll\\armor.xml"));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));

    const auto fields = decode_armo(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\armor.nif"));
}

TEST_CASE(armo_constructs_through_the_factory)
{
    register_armo_form();

    // The reference's own sizeof assertion for type 24.
    const auto* entry = reference_form_type(24);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x190u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("PowerArmor"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "FULL", text("T-51b Power Armor"));
    put_tag(payload, "MODL", text("armor\\t51b.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "EITM", form_id(0x00012346));
    put_tag(payload, "EAMT", std::vector<std::uint8_t>{0x0a, 0x00});
    put_tag(payload, "BMDT", bmdt_new(0x00000003, 0x00));
    put_tag(payload, "DATA", data_current(500, 400, 45.0f));
    put_tag(payload, "DNAM", dnam(4500, 20.0f, 0x01, 0));
    put_tag(payload, "BIPL", form_id(0x00012347));
    put_tag(payload, "REPL", form_id(0x00012348));
    put_tag(payload, "ETYP", form_id(7));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(24, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 24u);

    auto* armo = static_cast<TESObjectARMO*>(form);
    CHECK_EQ(armo->editor_id(), std::string("PowerArmor"));
    CHECK_EQ(armo->model(), std::string("armor\\t51b.nif"));
    CHECK_EQ(armo->full_name(), std::string("T-51b Power Armor"));
    CHECK(armo->bounds().present);
    CHECK_EQ(armo->part_mask(), 0x00000003u);
    CHECK_EQ(armo->value(), 500);
    CHECK_EQ(armo->health(), 400u);
    CHECK_EQ(armo->weight(), 45.0f);
    CHECK_EQ(armo->armor_rating(), 4500u);
    CHECK_EQ(armo->damage_threshold(), 20.0f);
    CHECK_EQ(armo->add_ons().size(), 1u);
    CHECK_EQ(armo->biped_model_list(), 0x00012347u);
    CHECK_EQ(armo->repair_list(), 0x00012348u);
    CHECK_EQ(armo->equip_type(), 7);

    // Registration is one per type.
    CHECK(!register_form_constructor(24, sizeof(TESObjectARMO), &construct_armo_record));
    armo->~TESObjectARMO();
}

TEST_CASE(armo_factory_refuses_a_malformed_record)
{
    register_armo_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(24, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(std::string(error).find("rejected") != std::string::npos);
}
