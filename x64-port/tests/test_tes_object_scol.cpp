#include "form_factory.hpp"
#include "tes_object_scol.hpp"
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

// One 28-byte DATA placement: Position (3 floats), Rotation (3 floats), Scale (1 float).
std::vector<std::uint8_t> placement(float x, float y, float z, float rx, float ry, float rz, float scale)
{
    std::vector<std::uint8_t> data;
    for (const float value : {x, y, z, rx, ry, rz, scale})
        put_f32(data, value);
    return data;
}

void append(std::vector<std::uint8_t>& out, const std::vector<std::uint8_t>& more)
{
    out.insert(out.end(), more.begin(), more.end());
}

void check_close(float actual, float expected)
{
    CHECK(std::fabs(actual - expected) < 1e-6f);
}
} // namespace

TEST_CASE(decode_scol_reads_placed_objects_in_record_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyCollection"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "MODL", text("meshes\\collections\\ruin.nif"));

    put_tag(payload, "ONAM", form_id(0x00000011));
    std::vector<std::uint8_t> first;
    append(first, placement(1.0f, 2.0f, 3.0f, 0.0f, 0.0f, 0.5f, 1.0f));
    append(first, placement(4.0f, 5.0f, 6.0f, 1.0f, 1.5f, 2.0f, 2.0f));
    put_tag(payload, "DATA", first);

    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));   // no case in the reference switch

    put_tag(payload, "ONAM", form_id(0x00000022));
    put_tag(payload, "DATA", placement(-1.0f, -2.0f, -3.0f, 0.25f, 0.5f, 0.75f, 0.5f));

    const auto fields = decode_scol(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyCollection"));
    CHECK_EQ(fields.model, std::string("meshes\\collections\\ruin.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 10);
    CHECK_EQ(fields.bounds.max[2], 30);

    CHECK_EQ(fields.placedObjects.size(), 3u);
    // ONAM 0x11 owns both placements from the first DATA, then ONAM 0x22 owns the third.
    CHECK_EQ(fields.placedObjects[0].baseObject, 0x00000011u);
    CHECK_EQ(fields.placedObjects[1].baseObject, 0x00000011u);
    CHECK_EQ(fields.placedObjects[2].baseObject, 0x00000022u);

    check_close(fields.placedObjects[0].position[0], 1.0f);
    check_close(fields.placedObjects[0].position[2], 3.0f);
    check_close(fields.placedObjects[1].position[1], 5.0f);
    check_close(fields.placedObjects[1].rotation[2], 2.0f);
    check_close(fields.placedObjects[1].scale, 2.0f);
    check_close(fields.placedObjects[2].position[0], -1.0f);
    check_close(fields.placedObjects[2].rotation[0], 0.25f);
    check_close(fields.placedObjects[2].scale, 0.5f);
}

TEST_CASE(decode_scol_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyCollection"));

    const auto fields = decode_scol(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EmptyCollection"));
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK(fields.placedObjects.empty());

    // A decoded empty record leaves the class defaults in place.
    const auto empty = decode_scol(nullptr, 0);
    CHECK(empty.error.empty());
    CHECK(empty.editorId.empty());
    CHECK(empty.model.empty());
    CHECK_EQ(empty.bounds.present, false);
    CHECK(empty.placedObjects.empty());

    // The default object is type 33 with no model, no bounds and no parts.
    BGSStaticCollection form;
    CHECK_EQ(form.form_type(), 33u);
    CHECK(form.editor_id().empty());
    CHECK(form.model().empty());
    CHECK_EQ(form.bounds().present, false);
    CHECK(form.placed_objects().empty());
}

TEST_CASE(decode_scol_rejects_a_short_fixed_size_chunk)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>(11, 0));

        const auto fields = decode_scol(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("OBND") != std::string::npos);
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "ONAM", std::vector<std::uint8_t>{1, 2, 3});

        const auto fields = decode_scol(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("ONAM") != std::string::npos);
    }
    for (const auto& data :
         {std::vector<std::uint8_t>{}, std::vector<std::uint8_t>(27, 0), std::vector<std::uint8_t>(29, 0)})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", data);

        const auto fields = decode_scol(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("DATA") != std::string::npos);
    }
}

TEST_CASE(scol_constructs_through_the_factory)
{
    register_scol_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryCollection"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "MODL", text("meshes\\collections\\factory.nif"));
    put_tag(payload, "ONAM", form_id(0x0000abcd));
    put_tag(payload, "DATA", placement(7.0f, 8.0f, 9.0f, 0.0f, 0.0f, 1.0f, 1.0f));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(33, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 33u);

    auto* scol = static_cast<BGSStaticCollection*>(form);
    CHECK_EQ(scol->editor_id(), std::string("FactoryCollection"));
    CHECK_EQ(scol->model(), std::string("meshes\\collections\\factory.nif"));
    CHECK(scol->bounds().present);
    CHECK_EQ(scol->bounds().max[2], 6);
    CHECK_EQ(scol->placed_objects().size(), 1u);
    CHECK_EQ(scol->placed_objects()[0].baseObject, 0x0000abcdu);
    check_close(scol->placed_objects()[0].position[2], 9.0f);
    form->~FormBase();
}

TEST_CASE(scol_factory_refuses_a_malformed_record)
{
    register_scol_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "ONAM", std::vector<std::uint8_t>{1, 2});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(33, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
