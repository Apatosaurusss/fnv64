#include "form_factory.hpp"
#include "tes_object_arma.hpp"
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

// BMDT for current records: uint32 slots, uint8 general flags and three pad bytes.
std::vector<std::uint8_t> bmdt_new(std::uint32_t slots, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    put_u32(data, slots);
    data.push_back(flags);
    data.resize(8, 0);
    return data;
}

// DATA: int32 value, uint32 max condition, float weight.
std::vector<std::uint8_t> data_block(std::int32_t value, std::uint32_t maxCondition, float weight)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    put_u32(data, maxCondition);
    put_float(data, weight);
    return data;
}

// DNAM as FNV writes it: int16 DR, uint16 flags, float DT and four unused bytes.
std::vector<std::uint8_t> dnam_fnv(std::int16_t dr, std::uint16_t flags, float dt)
{
    std::vector<std::uint8_t> data;
    put_u16(data, static_cast<std::uint16_t>(dr));
    put_u16(data, flags);
    put_float(data, dt);
    data.resize(12, 0);
    return data;
}
} // namespace

TEST_CASE(decode_arma_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultSuitAddon"));
    put_tag(payload, "OBND", obnd(-3, -4, -5, 6, 8, 10));
    put_tag(payload, "FULL", text("Vault 101 Jumpsuit"));
    put_tag(payload, "BMDT", bmdt_new(0x0000000f, 0x11));
    put_tag(payload, "MODL", text("armor\\male\\vaultsuit.nif"));
    put_tag(payload, "MOD2", text("armor\\male\\vaultsuit_world.nif"));
    put_tag(payload, "MOD3", text("armor\\female\\vaultsuit.nif"));
    put_tag(payload, "MOD4", text("armor\\female\\vaultsuit_world.nif"));
    put_tag(payload, "RNAM", form_id(0x00012345));
    put_tag(payload, "BIPL", form_id(0x00012346));
    put_tag(payload, "ETYP", form_id(7));
    put_tag(payload, "DATA", data_block(-120, 250, 3.5f));
    put_tag(payload, "DNAM", dnam_fnv(530, 0x0003, 12.5f));

    const auto fields = decode_arma(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("VaultSuitAddon"));
    CHECK_EQ(fields.fullName, std::string("Vault 101 Jumpsuit"));
    CHECK_EQ(fields.maleModel, std::string("armor\\male\\vaultsuit.nif"));
    CHECK_EQ(fields.maleWorldModel, std::string("armor\\male\\vaultsuit_world.nif"));
    CHECK_EQ(fields.femaleModel, std::string("armor\\female\\vaultsuit.nif"));
    CHECK_EQ(fields.femaleWorldModel, std::string("armor\\female\\vaultsuit_world.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -3);
    CHECK_EQ(fields.bounds.min[2], -5);
    CHECK_EQ(fields.bounds.max[0], 6);
    CHECK_EQ(fields.bounds.max[2], 10);
    CHECK_EQ(fields.partMask, 0x0000000fu);
    CHECK_EQ(fields.bipedFlags, 0x01u);   // 0x10 is cleared on load
    CHECK_EQ(fields.bodyPartFlags, 0x01u);
    CHECK_EQ(fields.race, 0x00012345u);
    CHECK_EQ(fields.addOn, 0x00012346u);
    CHECK_EQ(fields.equipType, 7);
    CHECK_EQ(fields.value, -120);
    CHECK_EQ(fields.maxCondition, 250u);
    CHECK_EQ(fields.weight, 3.5f);
    CHECK_EQ(fields.damageResistance, 530);
    CHECK_EQ(fields.dataFlags, 0x0003u);
    CHECK_EQ(fields.damageThreshold, 12.5f);
    CHECK(fields.bounds.radius() > 0.0f);
}

TEST_CASE(decode_arma_selects_male_and_female_models)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("meshes\\male.nif"));
    put_tag(payload, "MOD2", text("meshes\\male_world.nif"));
    put_tag(payload, "MOD3", text("meshes\\female.nif"));
    put_tag(payload, "MOD4", text("meshes\\female_world.nif"));

    const auto fields = decode_arma(payload.data(), payload.size());
    CHECK(fields.error.empty());

    TESObjectARMA arma(fields);
    CHECK_EQ(arma.biped_model(false), std::string("meshes\\male.nif"));
    CHECK_EQ(arma.biped_model(true), std::string("meshes\\female.nif"));
    CHECK_EQ(arma.world_model(false), std::string("meshes\\male_world.nif"));
    CHECK_EQ(arma.world_model(true), std::string("meshes\\female_world.nif"));

    // The female slot falls back to the male path, exactly as GetBipedModel/GetWorldModel do.
    std::vector<std::uint8_t> maleOnly;
    put_tag(maleOnly, "MODL", text("meshes\\male.nif"));
    put_tag(maleOnly, "MOD2", text("meshes\\male_world.nif"));
    const auto maleFields = decode_arma(maleOnly.data(), maleOnly.size());
    CHECK(maleFields.error.empty());

    TESObjectARMA maleArma(maleFields);
    CHECK_EQ(maleArma.biped_model(true), std::string("meshes\\male.nif"));
    CHECK_EQ(maleArma.world_model(true), std::string("meshes\\male_world.nif"));
}

TEST_CASE(decode_arma_handles_both_bmdt_layouts)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "BMDT", bmdt_old(0x0007, 0x11));
        const auto fields = decode_arma(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.partMask, 0x0007u);
        CHECK_EQ(fields.bipedFlags, 0x01u);   // bit 0x10 is cleared in both branches
        CHECK_EQ(fields.bodyPartFlags, 0x01u);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "BMDT", bmdt_new(0x0000000f, 0x11));
        const auto fields = decode_arma(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.partMask, 0x0000000fu);
        CHECK_EQ(fields.bipedFlags, 0x01u);
        CHECK_EQ(fields.bodyPartFlags, 0x01u);
    }
}

TEST_CASE(decode_arma_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_arma(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.fullName.empty());
    CHECK(fields.maleModel.empty());
    CHECK(fields.maleWorldModel.empty());
    CHECK(fields.femaleModel.empty());
    CHECK(fields.femaleWorldModel.empty());
    CHECK(fields.firstPersonModel.empty());
    CHECK(fields.femaleFirstPersonModel.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.race, 0u);
    CHECK_EQ(fields.addOn, 0u);
    CHECK_EQ(fields.partMask, 0u);
    CHECK_EQ(fields.bipedFlags, 0u);
    CHECK_EQ(fields.bodyPartFlags, 0u);
    CHECK_EQ(fields.damageResistance, 0);
    CHECK_EQ(fields.dataFlags, 0u);
    CHECK_EQ(fields.damageThreshold, 0.0f);
    CHECK_EQ(fields.malePriority, 0u);
    CHECK_EQ(fields.femalePriority, 0u);
    CHECK_EQ(fields.detectionSoundValue, 0u);
    CHECK_EQ(fields.weaponAdjust, 0.0f);
    CHECK_EQ(fields.value, 0);
    CHECK_EQ(fields.maxCondition, 0u);
    CHECK_EQ(fields.weight, 0.0f);
    CHECK_EQ(fields.equipType, -1);   // BGSEquipType::ET_NONE
}

TEST_CASE(decode_arma_rejects_short_fixed_size_chunks)
{
    struct Case
    {
        const char* tag;
        std::vector<std::uint8_t> data;
    };
    const Case cases[] = {
        {"OBND", std::vector<std::uint8_t>(8, 0)},
        {"BMDT", std::vector<std::uint8_t>{0x01, 0x00}},
        {"BOD2", std::vector<std::uint8_t>{0x01, 0x00}},
        {"RNAM", std::vector<std::uint8_t>{0x01, 0x00}},
        {"BIPL", std::vector<std::uint8_t>{0x01, 0x00}},
        {"ETYP", std::vector<std::uint8_t>{0x01, 0x00}},
        {"DATA", std::vector<std::uint8_t>(8, 0)},
        {"DNAM", std::vector<std::uint8_t>(8, 0)},
    };

    for (const auto& chunk : cases)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, chunk.tag, chunk.data);
        const auto fields = decode_arma(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(chunk.tag) != std::string::npos);
    }
}

TEST_CASE(decode_arma_ignores_model_auxiliaries_and_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("meshes\\male.nif"));
    put_tag(payload, "MOD3", text("meshes\\female.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x5a));   // texture entry, not a path
    put_tag(payload, "MO2T", std::vector<std::uint8_t>(24, 0x5b));
    put_tag(payload, "MO3T", std::vector<std::uint8_t>(24, 0x5c));
    put_tag(payload, "MO4T", std::vector<std::uint8_t>(24, 0x5d));
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0x01});
    put_tag(payload, "MOSD", std::vector<std::uint8_t>{0x02});
    put_tag(payload, "MODS", std::vector<std::uint8_t>(4, 0));
    put_tag(payload, "MO2S", std::vector<std::uint8_t>(4, 0));
    put_tag(payload, "MO3S", std::vector<std::uint8_t>(4, 0));
    put_tag(payload, "MO4S", std::vector<std::uint8_t>(4, 0));
    put_tag(payload, "BMCT", text("ragdoll\\addon.xml"));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));

    const auto fields = decode_arma(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.maleModel, std::string("meshes\\male.nif"));
    CHECK_EQ(fields.femaleModel, std::string("meshes\\female.nif"));
}

TEST_CASE(decode_arma_reads_the_first_person_and_body_template_slots)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "BOD2", form_id(0x00000006));
    put_tag(payload, "MOD5", text("meshes\\male_1st.nif"));
    put_tag(payload, "MOD6", text("meshes\\female_1st.nif"));

    const auto fields = decode_arma(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.bodyPartFlags, 0x00000006u);
    CHECK_EQ(fields.firstPersonModel, std::string("meshes\\male_1st.nif"));
    CHECK_EQ(fields.femaleFirstPersonModel, std::string("meshes\\female_1st.nif"));
}

TEST_CASE(arma_constructs_through_the_factory)
{
    register_arma_form();

    // The reference's own sizeof assertion for type 96.
    const auto* entry = reference_form_type(96);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x190u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("PowerArmorAddon"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "FULL", text("T-51b Power Armor"));
    put_tag(payload, "BMDT", bmdt_new(0x00000003, 0x20));
    put_tag(payload, "MODL", text("armor\\t51b_male.nif"));
    put_tag(payload, "MOD2", text("armor\\t51b_male_world.nif"));
    put_tag(payload, "MOD3", text("armor\\t51b_female.nif"));
    put_tag(payload, "MOD4", text("armor\\t51b_female_world.nif"));
    put_tag(payload, "RNAM", form_id(0x00012345));
    put_tag(payload, "BIPL", form_id(0x00012346));
    put_tag(payload, "ETYP", form_id(7));
    put_tag(payload, "DATA", data_block(500, 400, 45.0f));
    put_tag(payload, "DNAM", dnam_fnv(450, 0x0001, 20.0f));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(96, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 96u);

    auto* arma = static_cast<TESObjectARMA*>(form);
    CHECK_EQ(arma->editor_id(), std::string("PowerArmorAddon"));
    CHECK_EQ(arma->full_name(), std::string("T-51b Power Armor"));
    CHECK_EQ(arma->male_model(), std::string("armor\\t51b_male.nif"));
    CHECK_EQ(arma->female_model(), std::string("armor\\t51b_female.nif"));
    CHECK_EQ(arma->male_world_model(), std::string("armor\\t51b_male_world.nif"));
    CHECK_EQ(arma->female_world_model(), std::string("armor\\t51b_female_world.nif"));
    CHECK(arma->bounds().present);
    CHECK_EQ(arma->part_mask(), 0x00000003u);
    CHECK_EQ(arma->biped_flags(), 0x20u);
    CHECK_EQ(arma->body_part_flags(), 0x20u);
    CHECK_EQ(arma->race(), 0x00012345u);
    CHECK_EQ(arma->add_on(), 0x00012346u);
    CHECK_EQ(arma->equip_type(), 7);
    CHECK_EQ(arma->value(), 500);
    CHECK_EQ(arma->max_condition(), 400u);
    CHECK_EQ(arma->weight(), 45.0f);
    CHECK_EQ(arma->damage_resistance(), 450);
    CHECK_EQ(arma->damage_threshold(), 20.0f);

    // Registration is one per type.
    CHECK(!register_form_constructor(96, sizeof(TESObjectARMA), &construct_arma_record));
    arma->~TESObjectARMA();
}

TEST_CASE(arma_factory_refuses_a_malformed_record)
{
    register_arma_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "BMDT", std::vector<std::uint8_t>{0x01});

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(96, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(std::string(error).find("rejected") != std::string::npos);
}
