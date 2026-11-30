#include "form_factory.hpp"
#include "tes_object_anio.hpp"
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
    put_u16(data, static_cast<std::uint16_t>(minX));
    put_u16(data, static_cast<std::uint16_t>(minY));
    put_u16(data, static_cast<std::uint16_t>(minZ));
    put_u16(data, static_cast<std::uint16_t>(maxX));
    put_u16(data, static_cast<std::uint16_t>(maxY));
    put_u16(data, static_cast<std::uint16_t>(maxZ));
    return data;
}
} // namespace

TEST_CASE(decode_anio_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("AnimatedObject"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 4, 5, 6));
    put_tag(payload, "MODL", text("meshes\\anio\\sign.nif"));
    put_tag(payload, "FULL", text("Sign"));
    put_tag(payload, "DATA", form_id(0x00022345));

    const auto fields = decode_anio(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("AnimatedObject"));
    CHECK_EQ(fields.model, std::string("meshes\\anio\\sign.nif"));
    CHECK_EQ(fields.fullName, std::string("Sign"));
    CHECK_EQ(fields.idleAnim, 0x00022345u);
    CHECK_EQ(fields.bounds.present, true);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[1], -2);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 4);
    CHECK_EQ(fields.bounds.max[1], 5);
    CHECK_EQ(fields.bounds.max[2], 6);
}

TEST_CASE(decode_anio_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_anio(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.idleAnim, 0u);
    CHECK_EQ(fields.bounds.present, false);
}

TEST_CASE(decode_anio_ignores_unknown_and_model_data_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Sign"));
    // XXXX is the extended-size marker, never a literal tag; use an ordinary unknown tag instead.
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{9, 9, 9, 9});
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0));
    put_tag(payload, "MODL", text("meshes\\anio\\sign.nif"));

    const auto fields = decode_anio(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\anio\\sign.nif"));
}

TEST_CASE(decode_anio_rejects_a_short_fixed_size_chunk)
{
    std::vector<std::uint8_t> shortIdlePayload;
    put_tag(shortIdlePayload, "DATA", std::vector<std::uint8_t>{1, 2});
    const auto shortIdle = decode_anio(shortIdlePayload.data(), shortIdlePayload.size());
    CHECK(!shortIdle.error.empty());

    std::vector<std::uint8_t> shortObndPayload;
    put_tag(shortObndPayload, "OBND", std::vector<std::uint8_t>{1, 2, 3, 4, 5, 6});
    const auto shortBounds = decode_anio(shortObndPayload.data(), shortObndPayload.size());
    CHECK(!shortBounds.error.empty());
}

TEST_CASE(anio_constructs_through_the_factory)
{
    register_anio_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("AnimatedObject"));
    put_tag(payload, "MODL", text("meshes\\anio\\sign.nif"));
    put_tag(payload, "DATA", form_id(0x00022345));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(77, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 77u);

    auto* anio = static_cast<TESObjectANIO*>(form);
    CHECK_EQ(anio->model(), std::string("meshes\\anio\\sign.nif"));
    CHECK_EQ(anio->idle_anim(), 0x00022345u);
    CHECK_EQ(anio->bounds().present, false);
    form->~FormBase();
}
