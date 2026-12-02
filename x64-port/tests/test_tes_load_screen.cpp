#include "form_factory.hpp"
#include "tes_load_screen.hpp"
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

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> data;
    for (const auto value : {-4, -5, -6, 20, 21, 22})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

std::vector<std::uint8_t> location(std::uint32_t formId, std::uint32_t worldId, std::uint32_t cellKey)
{
    std::vector<std::uint8_t> data;
    put_u32(data, formId);
    put_u32(data, worldId);
    put_u32(data, cellKey);
    return data;
}

std::vector<std::uint8_t> u32(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}
} // namespace

TEST_CASE(decode_load_screen_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("GenericLoadScreen"));
    put_tag(payload, "OBND", obnd());
    // TESTexture::ReadTextureData drops one leading backslash.
    put_tag(payload, "ICON", text("\\textures\\loadscreen\\screen.dds"));
    put_tag(payload, "MODL", text("meshes\\loadscreen.nif"));
    put_tag(payload, "DESC", text("Loading..."));
    put_tag(payload, "LNAM", location(0x00012345, 0, 0));
    put_tag(payload, "LNAM", location(0, 0x00012346, 0x0badf00d));
    put_tag(payload, "WMI1", u32(0x00012347));
    put_tag(payload, "FNAM", std::vector<std::uint8_t>{});
    // XXXX is the subrecord extended-size sentinel in this reader, so use an ordinary unhandled tag here.
    put_tag(payload, "ANAM", text("ignored"));

    const auto fields = decode_load_screen(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("GenericLoadScreen"));
    CHECK_EQ(fields.texture, std::string("textures\\loadscreen\\screen.dds"));
    CHECK_EQ(fields.model, std::string("meshes\\loadscreen.nif"));
    CHECK_EQ(fields.text, std::string("Loading..."));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -4);
    CHECK_EQ(fields.bounds.max[2], 22);
    CHECK_EQ(fields.locations.size(), 2u);
    CHECK_EQ(fields.locations[0].formId, 0x00012345u);
    CHECK_EQ(fields.locations[1].worldId, 0x00012346u);
    CHECK_EQ(fields.locations[1].cellKey, 0x0badf00du);
    CHECK_EQ(fields.loadScreenType, 0x00012347u);
    CHECK(fields.hasOldData);
}

TEST_CASE(decode_load_screen_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Bare"));

    const auto fields = decode_load_screen(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Bare"));
    CHECK(fields.texture.empty());
    CHECK(fields.model.empty());
    CHECK(fields.text.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK(fields.locations.empty());
    CHECK_EQ(fields.loadScreenType, 0u);
    CHECK_EQ(fields.hasOldData, false);
}

TEST_CASE(decode_load_screen_rejects_short_fixed_size_chunks)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>(10, 0));
        const auto fields = decode_load_screen(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "LNAM", std::vector<std::uint8_t>(8, 0));
        const auto fields = decode_load_screen(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "WMI1", std::vector<std::uint8_t>{1, 2});
        const auto fields = decode_load_screen(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

// The FNV LSCR switch has no rotation or zoom case. ONAM/ZNAM (FO4) and RNAM/SNAM (Skyrim) are ordinary unknown tags
// here, so they are skipped rather than read at an invented width.
TEST_CASE(decode_load_screen_skips_foreign_rotation_zoom_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ONAM", std::vector<std::uint8_t>(4, 0));
    put_tag(payload, "ZNAM", std::vector<std::uint8_t>(8, 0));
    put_tag(payload, "RNAM", std::vector<std::uint8_t>(6, 0));
    put_tag(payload, "SNAM", std::vector<std::uint8_t>(4, 0));

    const auto fields = decode_load_screen(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.locations.empty());
    CHECK_EQ(fields.loadScreenType, 0u);
}

TEST_CASE(load_screen_constructs_through_the_factory)
{
    register_load_screen_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("GenericLoadScreen"));
    put_tag(payload, "ICON", text("textures\\loadscreen\\screen.dds"));
    put_tag(payload, "DESC", text("Loading..."));
    put_tag(payload, "WMI1", u32(0x00012347));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(75, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 75u);

    auto* loadScreen = static_cast<TESLoadScreen*>(form);
    CHECK_EQ(loadScreen->editor_id(), std::string("GenericLoadScreen"));
    CHECK_EQ(loadScreen->texture(), std::string("textures\\loadscreen\\screen.dds"));
    CHECK_EQ(loadScreen->text(), std::string("Loading..."));
    CHECK_EQ(loadScreen->load_screen_type(), 0x00012347u);
    CHECK(loadScreen->locations().empty());
    CHECK_EQ(loadScreen->has_old_data(), false);
    form->~FormBase();
}

TEST_CASE(load_screen_factory_refuses_a_malformed_record)
{
    register_load_screen_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "WMI1", std::vector<std::uint8_t>{3, 0});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(75, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
