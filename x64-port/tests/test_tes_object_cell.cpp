#include "form_factory.hpp"
#include "tes_object_cell.hpp"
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

std::vector<std::uint8_t> bytes(std::initializer_list<std::uint8_t> values)
{
    return std::vector<std::uint8_t>(values);
}

std::vector<std::uint8_t> xclc(std::int32_t x, std::int32_t y, std::uint8_t flag)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(x));
    put_u32(data, static_cast<std::uint32_t>(y));
    data.push_back(flag);
    data.insert(data.end(), 3, 0);
    return data;
}

std::vector<std::uint8_t> f32(float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    std::vector<std::uint8_t> data;
    put_u32(data, bits);
    return data;
}
} // namespace

TEST_CASE(decode_cell_reads_an_exterior_cell)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Goodsprings"));
    put_tag(payload, "FULL", text("Goodsprings"));
    put_tag(payload, "DATA", bytes({0x00}));
    put_tag(payload, "XCLC", xclc(5, -3, 1));
    put_tag(payload, "XCLW", f32(100.0f));
    put_tag(payload, "LTMP", bytes({0xde, 0xbc, 0x0a, 0x00}));
    put_tag(payload, "LNAM", bytes({0x1f, 0x00, 0x00, 0x00}));
    put_tag(payload, "XNAM", text("textures\\maps\\local.dds"));

    const auto fields = decode_cell(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Goodsprings"));
    CHECK_EQ(fields.interior, false);
    // Every exterior gets the water-plane bit forced on, and 0x40 is cleared outside a save load.
    CHECK_EQ(fields.flags, 0x02u);
    CHECK_EQ(fields.gridX, 5);
    CHECK_EQ(fields.gridY, -3);
    CHECK_EQ(fields.gridFlag, 1u);
    CHECK_EQ(fields.waterHeight, 100.0f);
    CHECK_EQ(fields.lightingTemplate, 0x000abcdeu);
    CHECK_EQ(fields.lightingMask, 0x1fu);
    CHECK_EQ(fields.mapModel, std::string("textures\\maps\\local.dds"));
}

TEST_CASE(decode_cell_ignores_the_grid_for_an_interior)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", bytes({0x01}));
    put_tag(payload, "XCLC", xclc(7, 9, 1));

    const auto fields = decode_cell(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.interior);
    CHECK_EQ(fields.flags, 0x01u);
    CHECK_EQ(fields.gridX, 0);
    CHECK_EQ(fields.gridY, 0);
}

TEST_CASE(decode_cell_rejects_empty_data_and_short_water)
{
    std::vector<std::uint8_t> emptyData;
    put_tag(emptyData, "DATA", {});
    CHECK(!decode_cell(emptyData.data(), emptyData.size()).error.empty());

    std::vector<std::uint8_t> shortWater;
    put_tag(shortWater, "XCLW", std::vector<std::uint8_t>(2, 0));
    CHECK(!decode_cell(shortWater.data(), shortWater.size()).error.empty());
}

TEST_CASE(decode_cell_zero_fills_an_eight_byte_xclc)
{
    // GetChunkData(exterior, 12) zero-fills the destination, so an 8-byte XCLC keeps its coordinates and leaves the
    // trailing grid flag zero instead of rejecting the cell.
    std::vector<std::uint8_t> grid;
    put_u32(grid, static_cast<std::uint32_t>(5));
    put_u32(grid, static_cast<std::uint32_t>(-3));

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", bytes({0x00}));
    put_tag(payload, "XCLC", grid);

    const auto fields = decode_cell(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.gridX, 5);
    CHECK_EQ(fields.gridY, -3);
    CHECK_EQ(fields.gridFlag, 0u);
}

TEST_CASE(cell_constructs_through_the_object_dispatch)
{
    register_builtin_forms();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TestCell"));
    put_tag(payload, "DATA", bytes({0x00}));
    put_tag(payload, "XCLC", xclc(-2, 4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(57, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 57u);

    auto* cell = static_cast<TESObjectCELL*>(form);
    CHECK_EQ(cell->grid_x(), -2);
    CHECK_EQ(cell->grid_y(), 4);
    CHECK_EQ(cell->interior(), false);
    CHECK_EQ(cell->water_height(), std::numeric_limits<float>::max());
    cell->reset();
    CHECK_EQ(cell->grid_x(), 0);
    CHECK_EQ(cell->lighting_mask(), 0x9fu);
    form->~FormBase();
}
