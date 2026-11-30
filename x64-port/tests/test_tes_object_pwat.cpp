#include "form_factory.hpp"
#include "tes_object_pwat.hpp"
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

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

// PlaceableWaterData as a record byte range: a flags word followed by the owning water FormId.
std::vector<std::uint8_t> water_data(std::uint32_t flags, std::uint32_t water)
{
    std::vector<std::uint8_t> data;
    put_u32(data, flags);
    put_u32(data, water);
    return data;
}
} // namespace

TEST_CASE(decode_pwat_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("WaterPlane"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "MODL", text("meshes\\water\\waterplane.nif"));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));   // no case in BGSPlaceableWater::LoadForm
    put_tag(payload, "DNAM", water_data(0x00000015, 0x00012345));

    const auto fields = decode_pwat(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("WaterPlane"));
    CHECK_EQ(fields.model, std::string("meshes\\water\\waterplane.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 10);
    CHECK_EQ(fields.bounds.max[2], 30);
    CHECK_EQ(fields.water, 0x00012345u);
    CHECK_EQ(fields.flags, 0x00000015u);
}

TEST_CASE(decode_pwat_data_keeps_only_the_water_word_and_resets_flags)
{
    std::vector<std::uint8_t> payload;
    // Load reads eight bytes but discards the first word and rebuilds the flags with its seven defaults.
    put_tag(payload, "DATA", water_data(0xdeadbeef, 0x0000abcd));

    const auto fields = decode_pwat(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.water, 0x0000abcdu);
    CHECK_EQ(fields.flags, 0x00000a4du);

    // A DATA chunk after DNAM therefore replaces both values, just as the reference switch does.
    std::vector<std::uint8_t> ordered;
    put_tag(ordered, "DNAM", water_data(0x00000001, 0x00001111));
    put_tag(ordered, "DATA", water_data(0x00000002, 0x00002222));

    const auto later = decode_pwat(ordered.data(), ordered.size());
    CHECK(later.error.empty());
    CHECK_EQ(later.water, 0x00002222u);
    CHECK_EQ(later.flags, kPwatDataFlags);
}

TEST_CASE(decode_pwat_defaults_when_tags_are_missing)
{
    const std::vector<std::uint8_t> payload;

    const auto fields = decode_pwat(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.water, 0u);
    CHECK_EQ(fields.flags, 0x10000a4du);

    // The default object is type 35 with empty strings and the ResetFormData flag word.
    BGSPlaceableWater form;
    CHECK_EQ(form.form_type(), 35u);
    CHECK(form.editor_id().empty());
    CHECK(form.model().empty());
    CHECK_EQ(form.bounds().present, false);
    CHECK_EQ(form.water(), 0u);
    CHECK_EQ(form.flags(), 0x10000a4du);
}

TEST_CASE(decode_pwat_rejects_short_fixed_chunks)
{
    {
        auto data = obnd(0, 0, 0, 1, 1, 1);
        data.resize(11);
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", data);

        const auto fields = decode_pwat(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("OBND") != std::string::npos);
    }
    {
        auto shortData = water_data(0, 1);
        shortData.resize(7);
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", shortData);

        const auto fields = decode_pwat(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("DATA") != std::string::npos);
    }
    {
        for (const auto size : {std::size_t{0}, std::size_t{4}, std::size_t{7}})
        {
            auto data = water_data(1, 2);
            data.resize(size);
            std::vector<std::uint8_t> payload;
            put_tag(payload, "DNAM", data);

            const auto fields = decode_pwat(payload.data(), payload.size());
            CHECK(!fields.error.empty());
            CHECK(fields.error.find("DNAM") != std::string::npos);
        }
    }
}

TEST_CASE(pwat_constructs_through_the_factory)
{
    register_pwat_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryWater"));
    put_tag(payload, "OBND", obnd(-4, -5, -6, 7, 8, 9));
    put_tag(payload, "MODL", text("meshes\\water\\factory.nif"));
    put_tag(payload, "DNAM", water_data(0x00000011, 0x0000abce));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(35, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 35u);

    auto* pwat = static_cast<BGSPlaceableWater*>(form);
    CHECK_EQ(pwat->editor_id(), std::string("FactoryWater"));
    CHECK_EQ(pwat->model(), std::string("meshes\\water\\factory.nif"));
    CHECK_EQ(pwat->bounds().min[1], -5);
    CHECK_EQ(pwat->bounds().max[2], 9);
    CHECK_EQ(pwat->water(), 0x0000abceu);
    CHECK_EQ(pwat->flags(), 0x00000011u);
    form->~FormBase();
}

TEST_CASE(pwat_factory_refuses_a_malformed_record)
{
    register_pwat_form();

    auto shortData = water_data(0, 1);
    shortData.resize(7);
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", shortData);

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(35, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
