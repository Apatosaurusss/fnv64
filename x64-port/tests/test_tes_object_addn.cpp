#include "form_factory.hpp"
#include "tes_object_addn.hpp"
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
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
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

std::vector<std::uint8_t> u32(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

// OBND: min (-1, -2, -3), max (4, 5, 6), each corner three little-endian int16.
std::vector<std::uint8_t> bounds_box()
{
    const std::int16_t corners[6] = {-1, -2, -3, 4, 5, 6};
    std::vector<std::uint8_t> data;
    for (const std::int16_t corner : corners)
        put_u16(data, static_cast<std::uint16_t>(corner));
    return data;
}

// DNAM: uint16 addon-node index, entry-type flags, one pad byte.
std::vector<std::uint8_t> addon_data(std::uint16_t index, std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    put_u16(data, index);
    data.push_back(flags);
    data.push_back(0);
    return data;
}

void expect_error(const char* tag, const std::vector<std::uint8_t>& data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, tag, data);
    const auto fields = decode_addn(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}
} // namespace

TEST_CASE(decode_addn_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyAddonNode"));
    put_tag(payload, "OBND", bounds_box());
    put_tag(payload, "MODL", text("addon\\node.nif"));
    put_tag(payload, "DATA", u32(0x0000002a));
    put_tag(payload, "SNAM", u32(0x000ab001));
    put_tag(payload, "DNAM", addon_data(7, 0x01));
    // XXXX is the extended-size marker, never a literal tag.
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{9, 9, 9});

    const auto fields = decode_addn(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyAddonNode"));
    CHECK_EQ(fields.model, std::string("addon\\node.nif"));
    CHECK_EQ(fields.bounds.present, true);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[1], 5);
    CHECK_EQ(fields.nodeIndex, 42);
    CHECK_EQ(fields.sound, 0x000ab001u);
    CHECK_EQ(fields.addonNodeIndex, 7);
    CHECK_EQ(fields.entryTypeFlags, 0x01);
    CHECK_EQ(fields.masterParticleSystem, 0u);
}

TEST_CASE(decode_addn_keeps_modl_and_skips_the_other_model_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("addon\\node.nif"));
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0x42});        // one-byte model flag
    put_tag(payload, "MOSD", std::vector<std::uint8_t>{0x43});        // one-byte alternate flag
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x44));    // texture list, not a path
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0x45, 0x00});  // texture-swap list

    const auto fields = decode_addn(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("addon\\node.nif"));
}

TEST_CASE(decode_addn_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_addn(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.nodeIndex, -1);
    CHECK_EQ(fields.sound, 0u);
    CHECK_EQ(fields.addonNodeIndex, 0);
    CHECK_EQ(fields.entryTypeFlags, 0);
    CHECK_EQ(fields.masterParticleSystem, 0u);
}

TEST_CASE(decode_addn_rejects_short_fixed_size_chunks)
{
    // Every reader is fixed-width; a chunk that cannot fill it is malformed rather than a default.
    expect_error("OBND", std::vector<std::uint8_t>{0, 0, 0, 0, 0, 0});
    expect_error("DATA", std::vector<std::uint8_t>{1, 2});
    expect_error("SNAM", std::vector<std::uint8_t>{1, 2});
    expect_error("DNAM", std::vector<std::uint8_t>{1, 2, 3});
}

TEST_CASE(addn_constructs_through_the_factory)
{
    register_addn_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MasterNode"));
    put_tag(payload, "MODL", text("addon\\node.nif"));
    put_tag(payload, "DATA", u32(0x0000002a));
    put_tag(payload, "SNAM", u32(0x000ab001));
    put_tag(payload, "DNAM", addon_data(7, 0x01));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(88, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 88u);

    auto* addn = static_cast<BGSAddonNode*>(form);
    CHECK_EQ(addn->model(), std::string("addon\\node.nif"));
    CHECK_EQ(addn->node_index(), 42);
    CHECK_EQ(addn->sound(), 0x000ab001u);
    CHECK_EQ(addn->addon_node_index(), 7);
    CHECK_EQ(addn->entry_type_flags(), 0x01);
    CHECK(addn->is_master_particle_system());
    CHECK_EQ(addn->master_particle_system(), 0u);
    form->~FormBase();

    // A short fixed-size chunk must fail construction, not produce a half-filled form.
    std::vector<std::uint8_t> bad;
    put_tag(bad, "DATA", std::vector<std::uint8_t>{1, 2});
    alignas(FormBase) unsigned char badMemory[512] = {};
    const char* badError = nullptr;
    FormBase* rejected = construct_form(88, badMemory, bad.data(), bad.size(), &badError);
    CHECK(rejected == nullptr);
    CHECK(badError != nullptr);
}

TEST_CASE(addn_groups_master_particle_system_by_the_dnam_flag)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", addon_data(12, 0x02));   // bit 0 clear: not a master particle system

    const auto fields = decode_addn(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.addonNodeIndex, 12);
    CHECK_EQ((fields.entryTypeFlags & BGSAddonNode::kMasterParticleSystemFlag), 0);
}
