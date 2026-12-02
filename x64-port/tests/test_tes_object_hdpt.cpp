#include "form_factory.hpp"
#include "tes_object_hdpt.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <new>
#include <string>
#include <utility>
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

TEST_CASE(decode_hdpt_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("HairMessy"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 4, 5, 6));
    put_tag(payload, "FULL", text("Messy Hair"));
    put_tag(payload, "MODL", text("characters\\hair\\messy.nif"));
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x01});
    put_tag(payload, "PNAM", form_id(3));            // hair
    put_tag(payload, "TNAM", form_id(0x00034567));   // texture set
    put_tag(payload, "HNAM", form_id(0x00000101));
    put_tag(payload, "HNAM", form_id(0x00000202));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{0xaa});

    const auto fields = decode_hdpt(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("HairMessy"));
    CHECK_EQ(fields.model, std::string("characters\\hair\\messy.nif"));
    CHECK_EQ(fields.fullName, std::string("Messy Hair"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 4);
    CHECK_EQ(fields.bounds.max[2], 6);
    CHECK_EQ(fields.partFlags, 1u);
    CHECK_EQ(fields.partType, 3u);
    CHECK_EQ(fields.textureSet, 0x00034567u);
    CHECK_EQ(fields.extraParts.size(), 2u);
    CHECK_EQ(fields.extraParts[0], 0x00000101u);
    CHECK_EQ(fields.extraParts[1], 0x00000202u);
}

TEST_CASE(hdpt_flags_and_type_helpers)
{
    HdptFields fields;
    fields.partFlags = 0x01;
    fields.partType = 3;   // hair; the wire word's low byte
    fields.textureSet = 0x00034567;

    BGSHeadPart head(std::move(fields));
    CHECK_EQ(head.form_type(), 9u);
    CHECK(head.is_playable());
    CHECK_EQ(head.part_flags(), 1u);
    CHECK_EQ(head.part_type(), 3u);
    CHECK_EQ(head.texture_set(), 0x00034567u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x00});
    put_tag(payload, "PNAM", form_id(0));
    const auto decoded = decode_hdpt(payload.data(), payload.size());
    CHECK(decoded.error.empty());
    CHECK_EQ(decoded.partFlags, 0u);
    CHECK_EQ(decoded.partType, 0u);

    BGSHeadPart unplayable(decoded);
    CHECK(!unplayable.is_playable());
    CHECK_EQ(unplayable.part_type(), 0u);
}

TEST_CASE(decode_hdpt_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyPart"));

    const auto fields = decode_hdpt(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EmptyPart"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.partFlags, 0u);
    CHECK_EQ(fields.partType, 0u);
    CHECK_EQ(fields.textureSet, 0u);
    CHECK(fields.extraParts.empty());
    CHECK(!fields.bounds.present);

    BGSHeadPart head;
    CHECK_EQ(head.form_type(), 9u);
    CHECK(head.editor_id().empty());
    CHECK(head.model().empty());
    CHECK(head.full_name().empty());
    CHECK_EQ(head.part_flags(), 0u);
    CHECK(!head.is_playable());
    CHECK_EQ(head.part_type(), 0u);
    CHECK_EQ(head.texture_set(), 0u);
    CHECK_EQ(head.extra_part_count(), 0u);
}

TEST_CASE(decode_hdpt_rejects_short_fixed_size_chunks)
{
    struct ShortChunk
    {
        const char* tag;
        std::vector<std::uint8_t> data;
    };
    const std::vector<ShortChunk> chunks = {
        {"DATA", {}},
        {"OBND", std::vector<std::uint8_t>(11, 0)},
        {"HNAM", std::vector<std::uint8_t>(3, 0)},
        {"PNAM", std::vector<std::uint8_t>(3, 0)},
        {"TNAM", std::vector<std::uint8_t>(3, 0)},
    };

    for (const auto& chunk : chunks)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, chunk.tag, chunk.data);
        const auto fields = decode_hdpt(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(chunk.tag) != std::string::npos);
    }
}

TEST_CASE(hdpt_constructs_through_the_factory)
{
    register_hdpt_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("HairMessy"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "FULL", text("Messy Hair"));
    put_tag(payload, "MODL", text("characters\\hair\\messy.nif"));
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x01});
    put_tag(payload, "PNAM", form_id(3));
    put_tag(payload, "TNAM", form_id(0x00034567));
    put_tag(payload, "HNAM", form_id(0x00000101));
    put_tag(payload, "HNAM", form_id(0x00000202));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(BGSHeadPart::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 9u);
    CHECK_EQ(port_form_size(BGSHeadPart::kFormType), sizeof(BGSHeadPart));

    auto* head = static_cast<BGSHeadPart*>(form);
    CHECK_EQ(head->editor_id(), std::string("HairMessy"));
    CHECK_EQ(head->model(), std::string("characters\\hair\\messy.nif"));
    CHECK_EQ(head->full_name(), std::string("Messy Hair"));
    CHECK(head->bounds().present);
    CHECK_EQ(head->bounds().max[2], 6);
    CHECK(head->is_playable());
    CHECK_EQ(head->part_type(), 3u);
    CHECK_EQ(head->texture_set(), 0x00034567u);
    CHECK_EQ(head->extra_part_count(), 2u);
    CHECK_EQ(head->extra_parts()[0], 0x00000101u);
    CHECK_EQ(head->extra_parts()[1], 0x00000202u);
    form->~FormBase();
}
