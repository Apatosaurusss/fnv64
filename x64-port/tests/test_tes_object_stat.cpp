#include "form_factory.hpp"
#include "tes_object_stat.hpp"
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
} // namespace

TEST_CASE(decode_stat_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyStatic"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "MODL", text("meshes\\clutter\\crate.nif"));
    std::vector<std::uint8_t> brus{3, 0, 0, 0};
    put_tag(payload, "BRUS", brus);
    std::vector<std::uint8_t> rnam{0x34, 0x12, 0, 0};
    put_tag(payload, "RNAM", rnam);

    const auto fields = decode_stat(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyStatic"));
    CHECK_EQ(fields.model, std::string("meshes\\clutter\\crate.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 10);
    CHECK_EQ(fields.bounds.max[2], 30);
    CHECK_EQ(fields.passThroughSoundIndex, 3u);
    CHECK_EQ(fields.randomSound, 0x1234u);

    // 0.5 * |(11, 22, 33)|, the reference's GetBoundSize (0x0050ebf0).
    const auto expected = static_cast<float>(0.5 * std::sqrt(11.0 * 11 + 22.0 * 22 + 33.0 * 33));
    CHECK(std::fabs(fields.bounds.radius() - expected) < 1e-6f);
}

TEST_CASE(decode_stat_tolerates_missing_optional_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_stat(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.passThroughSoundIndex, 0xffu);
    CHECK_EQ(fields.randomSound, 0u);
    CHECK_EQ(BoundVolume{}.radius(), 0.0f);
}

TEST_CASE(decode_stat_rejects_a_short_obnd)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));

    const auto fields = decode_stat(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);
}

TEST_CASE(decode_stat_ignores_unknown_tags_and_reads_past_them)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "MODL", text("meshes\\x.nif"));
    put_tag(payload, "BRUS", std::vector<std::uint8_t>{40, 0, 0, 0});   // above 10 clamps to 0xff

    const auto fields = decode_stat(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\x.nif"));
    CHECK_EQ(fields.passThroughSoundIndex, 0xffu);
}

TEST_CASE(decode_stat_reports_a_truncated_subrecord)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("X"));
    payload.push_back('M');
    payload.push_back('O');
    // Only two bytes of the next tag: the walk must report it rather than read past the end.
    const auto fields = decode_stat(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(stat_constructs_through_the_factory)
{
    register_builtin_forms();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CrateStatic"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "MODL", text("meshes\\clutter\\crate.nif"));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(32, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 32u);

    auto* stat = static_cast<TESObjectSTAT*>(form);
    CHECK_EQ(stat->model(), std::string("meshes\\clutter\\crate.nif"));
    CHECK(stat->bounds().present);
    CHECK_EQ(stat->bounds().max[2], 6);
    CHECK(stat->bounds().radius() > 0.0f);
    form->~FormBase();
}

TEST_CASE(stat_factory_refuses_a_malformed_record)
{
    register_builtin_forms();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(32, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
TEST_CASE(decode_stat_does_not_read_modd_or_mods_as_a_model_path)
{
    // MODD is a one-byte flag and MODS is the texture-swap list; treating either as a string would overwrite MODL.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("meshes\\keep.nif"));
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0x01});
    std::vector<std::uint8_t> mods{0, 0, 0, 0};   // swap count 0
    put_tag(payload, "MODS", mods);

    const auto fields = decode_stat(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\keep.nif"));
}
