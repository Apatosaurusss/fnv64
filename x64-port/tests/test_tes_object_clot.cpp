#include "form_factory.hpp"
#include "tes_object_clot.hpp"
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

// DATA: TESValueForm's int32 followed by TESWeightForm's float.
std::vector<std::uint8_t> data_chunk(std::int32_t value, float weight)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    std::uint32_t bits = 0;
    std::memcpy(&bits, &weight, sizeof(bits));
    put_u32(data, bits);
    return data;
}

// BMDT for records whose form version is below 11: uint16 slots + uint8 flags, four bytes on disk.
std::vector<std::uint8_t> bmdt_old(std::uint16_t slots, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    put_u16(data, slots);
    data.push_back(flags);
    data.push_back(0);
    return data;
}

// BMDT for newer records: BipedModelForm's slots dword + general flags byte, eight bytes on disk.
std::vector<std::uint8_t> bmdt_new(std::uint32_t slots, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    put_u32(data, slots);
    data.push_back(flags);
    data.resize(8, 0);
    return data;
}
} // namespace

TEST_CASE(decode_clot_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultSuit"));
    put_tag(payload, "OBND", obnd(-3, -4, -5, 6, 8, 10));
    put_tag(payload, "FULL", text("Vault 101 Jumpsuit"));
    put_tag(payload, "MODL", text("armor\\vaultsuit.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "EITM", form_id(0x00012346));
    put_tag(payload, "EAMT", std::vector<std::uint8_t>{0x2c, 0x01});
    put_tag(payload, "BMDT", bmdt_old(0x0007, 0x01));
    put_tag(payload, "DATA", data_chunk(-120, 3.5f));

    const auto fields = decode_clot(payload.data(), payload.size());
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
    CHECK_EQ(fields.partMask, 0x0007u);
    CHECK_EQ(fields.bipedFlags, 0x01u);
    CHECK_EQ(fields.value, -120);
    CHECK_EQ(fields.weight, 3.5f);
    CHECK(fields.bounds.radius() > 0.0f);
}

TEST_CASE(decode_clot_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_clot(payload.data(), payload.size());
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
    CHECK_EQ(fields.weight, 0.0f);
}

TEST_CASE(decode_clot_rejects_short_fixed_size_chunks)
{
    // DATA carries TESValueForm's dword and TESWeightForm's float; half of it must not read past the chunk.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{1, 0, 0, 0});
    auto fields = decode_clot(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);

    // OBND has the same 12-byte requirement as every other bound object.
    std::vector<std::uint8_t> shortBounds;
    put_tag(shortBounds, "OBND", std::vector<std::uint8_t>(8, 0));
    fields = decode_clot(shortBounds.data(), shortBounds.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);

    // BMDT's old layout still needs its slots word and flags byte.
    std::vector<std::uint8_t> shortBiped;
    put_tag(shortBiped, "BMDT", std::vector<std::uint8_t>{0x01, 0x00});
    fields = decode_clot(shortBiped.data(), shortBiped.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("BMDT") != std::string::npos);

    // EAMT is a plain uint16.
    std::vector<std::uint8_t> shortAmount;
    put_tag(shortAmount, "EAMT", std::vector<std::uint8_t>{0x01});
    fields = decode_clot(shortAmount.data(), shortAmount.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("EAMT") != std::string::npos);
}

TEST_CASE(decode_clot_uses_bmdt_flags_and_ignores_model_auxiliaries)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ChineseSuit"));
    put_tag(payload, "MODL", text("meshes\\keep.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x5a));   // texture list entry, not a path
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0, 0, 0, 0}); // swap count 0
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));    // unknown tag
    // The reference clears bit 0x10 of the general flags after loading either BMDT layout.
    put_tag(payload, "BMDT", bmdt_new(0x00000003, 0x11));
    put_tag(payload, "DATA", data_chunk(5, 0.25f));

    const auto fields = decode_clot(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\keep.nif"));
    CHECK_EQ(fields.partMask, 0x00000003u);
    CHECK_EQ(fields.bipedFlags, 0x01u);
    CHECK_EQ(fields.value, 5);
    CHECK_EQ(fields.weight, 0.25f);
}

TEST_CASE(clot_constructs_through_the_factory)
{
    register_clot_form();

    // The reference's own sizeof assertion for type 26.
    const auto* entry = reference_form_type(26);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x154u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ArmorClothing"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "FULL", text("Merc Grunt Outfit"));
    put_tag(payload, "MODL", text("armor\\mercgrunt.nif"));
    put_tag(payload, "BMDT", bmdt_new(0x0000000f, 0x00));
    put_tag(payload, "DATA", data_chunk(25, 1.5f));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(26, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 26u);

    auto* clot = static_cast<TESObjectCLOT*>(form);
    CHECK_EQ(clot->editor_id(), std::string("ArmorClothing"));
    CHECK_EQ(clot->full_name(), std::string("Merc Grunt Outfit"));
    CHECK_EQ(clot->model(), std::string("armor\\mercgrunt.nif"));
    CHECK(clot->bounds().present);
    CHECK_EQ(clot->bounds().max[2], 6);
    CHECK_EQ(clot->part_mask(), 0x0000000fu);
    CHECK_EQ(clot->biped_flags(), 0x00u);
    CHECK_EQ(clot->value(), 25);
    CHECK_EQ(clot->weight(), 1.5f);

    // Registration is one per type.
    CHECK(!register_form_constructor(26, &construct_clot_record));
    form->~FormBase();
}

TEST_CASE(clot_factory_refuses_a_malformed_record)
{
    register_clot_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(26, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
