#include "form_factory.hpp"
#include "tes_object_tree.hpp"
#include "test_support.hpp"

#include <cmath>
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

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof bits);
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

std::vector<std::uint8_t> cnam(float first, float second, float third, float fourth, float fifth,
                               std::int32_t shadowRadius, float rustleMagnitude, float rustleSpeed)
{
    std::vector<std::uint8_t> data;
    put_f32(data, first);
    put_f32(data, second);
    put_f32(data, third);
    put_f32(data, fourth);
    put_f32(data, fifth);
    put_u32(data, static_cast<std::uint32_t>(shadowRadius));
    put_f32(data, rustleMagnitude);
    put_f32(data, rustleSpeed);
    return data;
}

bool near(float actual, float expected)
{
    return std::fabs(actual - expected) < 1e-6f;
}
} // namespace

TEST_CASE(decode_tree_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyTree"));
    put_tag(payload, "OBND", obnd(-2, -4, -6, 8, 10, 12));
    put_tag(payload, "MODL", text("trees\\pine.spt"));
    put_tag(payload, "FULL", text("Pine Tree"));
    put_tag(payload, "ICON", text("textures\\trees\\pine.dds"));

    std::vector<std::uint8_t> snam;
    for (const std::uint32_t seed : {9u, 4u, 7u})
        put_u32(snam, seed);
    put_tag(payload, "SNAM", snam);

    put_tag(payload, "CNAM", cnam(1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 77, 6.5f, 7.5f));

    std::vector<std::uint8_t> bnam;
    put_f32(bnam, 12.5f);
    put_f32(bnam, -34.25f);
    put_tag(payload, "BNAM", bnam);

    const auto fields = decode_tree(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyTree"));
    CHECK_EQ(fields.model, std::string("trees\\pine.spt"));
    CHECK_EQ(fields.fullName, std::string("Pine Tree"));
    CHECK_EQ(fields.icon, std::string("textures\\trees\\pine.dds"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -2);
    CHECK_EQ(fields.bounds.max[2], 12);
}

TEST_CASE(decode_tree_keeps_snam_in_file_order)
{
    std::vector<std::uint8_t> payload;
    std::vector<std::uint8_t> snam;
    put_u32(snam, 0x0000beefu);
    put_u32(snam, 0x00000001u);
    put_u32(snam, 0x12345678u);
    put_u32(snam, 0xffffffffu);
    put_tag(payload, "SNAM", snam);

    const auto fields = decode_tree(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.seeds.size(), 4u);
    CHECK_EQ(fields.seeds[0], 0x0000beefu);
    CHECK_EQ(fields.seeds[1], 0x00000001u);
    CHECK_EQ(fields.seeds[2], 0x12345678u);
    CHECK_EQ(fields.seeds[3], 0xffffffffu);
}

TEST_CASE(decode_tree_reads_the_cnam_and_bnam_layout)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));   // unknown tag is skipped
    put_tag(payload, "CNAM", cnam(1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 77, 6.5f, 7.5f));
    std::vector<std::uint8_t> bnam;
    put_f32(bnam, 12.5f);
    put_f32(bnam, -34.25f);
    put_tag(payload, "BNAM", bnam);

    const auto fields = decode_tree(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(near(fields.data.firstRecordValue, 1.5f));
    CHECK(near(fields.data.fiveFloatEndianRecord, 2.5f));
    CHECK(near(fields.data.shadowParameters, 3.5f));
    CHECK(near(fields.data.fourthShadowValue, 4.5f));
    CHECK(near(fields.data.treeVisualSettings, 5.5f));
    CHECK_EQ(fields.data.shadowRadius, 77);
    CHECK(near(fields.data.rustleMagnitude, 6.5f));
    CHECK(near(fields.data.rustleSpeed, 7.5f));
    CHECK(near(fields.billboardSize[0], 12.5f));
    CHECK(near(fields.billboardSize[1], -34.25f));
}

TEST_CASE(decode_tree_clamps_a_negative_shadow_radius)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CNAM", cnam(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1, 0.0f, 0.0f));

    const auto fields = decode_tree(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.shadowRadius, 128);
}

TEST_CASE(decode_tree_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_tree(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(fields.icon.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK(fields.seeds.empty());
    CHECK(near(fields.data.fiveFloatEndianRecord, 5.0f));
    CHECK(near(fields.data.fourthShadowValue, 0.5f));
    CHECK_EQ(fields.data.shadowRadius, 128);
    CHECK(near(fields.data.rustleMagnitude, 1.0f));
    CHECK(near(fields.data.rustleSpeed, 1.0f));
    CHECK(near(fields.billboardSize[0], 0.0f));
    CHECK(near(fields.billboardSize[1], 0.0f));
}

TEST_CASE(decode_tree_rejects_short_fixed_size_chunks)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "CNAM", std::vector<std::uint8_t>(31, 0));
        const auto fields = decode_tree(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("CNAM") != std::string::npos);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "BNAM", std::vector<std::uint8_t>(4, 0));
        const auto fields = decode_tree(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("BNAM") != std::string::npos);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));
        const auto fields = decode_tree(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("OBND") != std::string::npos);
    }
}

TEST_CASE(decode_tree_rejects_a_partial_snam_word)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SNAM", std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6});

    const auto fields = decode_tree(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("SNAM") != std::string::npos);
}

TEST_CASE(tree_constructs_through_the_factory)
{
    register_tree_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("PineTree"));
    put_tag(payload, "MODL", text("trees\\pine.spt"));
    put_tag(payload, "FULL", text("Pine"));
    std::vector<std::uint8_t> snam;
    put_u32(snam, 11u);
    put_u32(snam, 22u);
    put_tag(payload, "SNAM", snam);
    put_tag(payload, "CNAM", cnam(0.0f, 2.0f, 0.0f, 0.25f, 0.0f, 96, 1.5f, 2.5f));
    std::vector<std::uint8_t> bnam;
    put_f32(bnam, 10.0f);
    put_f32(bnam, 20.0f);
    put_tag(payload, "BNAM", bnam);

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(37, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 37u);

    auto* tree = static_cast<TESObjectTREE*>(form);
    CHECK_EQ(tree->editor_id(), std::string("PineTree"));
    CHECK_EQ(tree->model(), std::string("trees\\pine.spt"));
    CHECK_EQ(tree->full_name(), std::string("Pine"));
    CHECK_EQ(tree->seeds().size(), 2u);
    CHECK_EQ(tree->seeds()[0], 11u);
    CHECK_EQ(tree->seeds()[1], 22u);
    CHECK_EQ(tree->data().shadowRadius, 96);
    CHECK(near(tree->data().rustleSpeed, 2.5f));
    CHECK(near(tree->billboard_size()[0], 10.0f));
    CHECK(near(tree->billboard_size()[1], 20.0f));
    CHECK_EQ(tree->bounds().present, false);
    form->~FormBase();
}

TEST_CASE(tree_factory_refuses_a_malformed_record)
{
    register_tree_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CNAM", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(37, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
