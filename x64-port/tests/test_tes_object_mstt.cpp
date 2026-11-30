#include "form_factory.hpp"
#include "tes_object_mstt.hpp"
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

std::vector<std::uint8_t> form_id(std::uint32_t id)
{
    std::vector<std::uint8_t> data;
    put_u32(data, id);
    return data;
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

TEST_CASE(decode_mstt_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyMovableStatic"));
    put_tag(payload, "OBND", obnd(-2, -4, -6, 8, 10, 12));
    put_tag(payload, "FULL", text("Nuka Sign"));
    put_tag(payload, "MODL", text("meshes\\clutter\\sign.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "SNAM", form_id(0x00012346));
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x01});

    const auto fields = decode_mstt(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyMovableStatic"));
    CHECK_EQ(fields.model, std::string("meshes\\clutter\\sign.nif"));
    CHECK_EQ(fields.fullName, std::string("Nuka Sign"));
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.loopingSound, 0x00012346u);
    CHECK_EQ(fields.data, 1u);
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -2);
    CHECK_EQ(fields.bounds.min[2], -6);
    CHECK_EQ(fields.bounds.max[0], 8);
    CHECK_EQ(fields.bounds.max[2], 12);

    // 0.5 * |(10, 14, 18)|, BoundVolume::radius (TESBoundObject::GetBoundSize, 0x0050ebf0).
    const auto expected = static_cast<float>(0.5 * std::sqrt(10.0 * 10 + 14.0 * 14 + 18.0 * 18));
    CHECK(std::fabs(fields.bounds.radius() - expected) < 1e-6f);
}

TEST_CASE(decode_mstt_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_mstt(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.loopingSound, 0u);
    CHECK_EQ(fields.data, 0u);
    CHECK_EQ(fields.bounds.present, false);
}

TEST_CASE(decode_mstt_rejects_short_fixed_size_chunks)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>(8, 0));
        const auto fields = decode_mstt(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("OBND") != std::string::npos);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "SNAM", std::vector<std::uint8_t>{1, 2});
        const auto fields = decode_mstt(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("SNAM") != std::string::npos);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", std::vector<std::uint8_t>{});
        const auto fields = decode_mstt(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("DATA") != std::string::npos);
    }
}

TEST_CASE(decode_mstt_ignores_unknown_tags_and_model_auxiliaries)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "MODL", text("meshes\\keep.nif"));
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0x01});
    std::vector<std::uint8_t> mods{0, 0, 0, 0};   // swap count 0
    put_tag(payload, "MODS", mods);
    put_tag(payload, "SNAM", form_id(0xabcdef01));

    const auto fields = decode_mstt(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\keep.nif"));
    CHECK_EQ(fields.loopingSound, 0xabcdef01u);
}

TEST_CASE(decode_mstt_reports_a_truncated_subrecord)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("X"));
    payload.push_back('M');
    payload.push_back('O');

    const auto fields = decode_mstt(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(mstt_constructs_through_the_factory)
{
    register_mstt_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MovableSign"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "FULL", text("Sign"));
    put_tag(payload, "MODL", text("meshes\\clutter\\sign.nif"));
    put_tag(payload, "SNAM", form_id(0x00012346));
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x02});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(34, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 34u);

    auto* mstt = static_cast<BGSMovableStatic*>(form);
    CHECK_EQ(mstt->model(), std::string("meshes\\clutter\\sign.nif"));
    CHECK_EQ(mstt->full_name(), std::string("Sign"));
    CHECK_EQ(mstt->looping_sound(), 0x00012346u);
    CHECK_EQ(mstt->data(), 2u);
    CHECK(mstt->bounds().present);
    CHECK_EQ(mstt->bounds().max[2], 6);
    form->~FormBase();
}

TEST_CASE(mstt_factory_refuses_a_malformed_record)
{
    register_mstt_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(34, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
