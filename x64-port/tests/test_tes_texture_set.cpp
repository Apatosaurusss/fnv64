#include "form_factory.hpp"
#include "tes_texture_set.hpp"
#include "test_support.hpp"

#include <cstddef>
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

void put_f32(std::vector<std::uint8_t>& out, std::size_t offset, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    out[offset + 0] = static_cast<std::uint8_t>(bits & 0xff);
    out[offset + 1] = static_cast<std::uint8_t>((bits >> 8) & 0xff);
    out[offset + 2] = static_cast<std::uint8_t>((bits >> 16) & 0xff);
    out[offset + 3] = static_cast<std::uint8_t>((bits >> 24) & 0xff);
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

// DODT: DecalData's 0x24-byte record, at the reference offsets.
std::vector<std::uint8_t> decal_block()
{
    std::vector<std::uint8_t> data(TextureSetDecalData::kSize, 0);
    put_f32(data, 0x00, 10.0f);   // decal min width
    put_f32(data, 0x04, 40.0f);   // decal max width
    put_f32(data, 0x08, 11.0f);   // decal min height
    put_f32(data, 0x0c, 41.0f);   // decal max height
    put_f32(data, 0x10, 48.0f);   // projection depth
    put_f32(data, 0x14, 6.0f);    // shininess
    put_f32(data, 0x18, 1.5f);    // parallax scale
    data[0x1c] = 0x03;            // parallax passes
    data[0x1d] = 0x02;            // decal flags
    data[0x1e] = 0xdd;            // padding
    data[0x1f] = 0xee;            // padding
    const std::uint32_t color = 0x11223344u;
    for (int i = 0; i < 4; ++i)
        data[0x20 + i] = static_cast<std::uint8_t>((color >> (8 * i)) & 0xff);
    return data;
}
} // namespace

TEST_CASE(decode_texture_set_reads_slots_in_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyTextureSet"));

    // TX03 is written first so slot identity, not file order, decides where each path lands.
    put_tag(payload, "TX03", text("textures/c.dds"));
    // ReadTextureData strips one leading backslash.
    put_tag(payload, "TX00", text("\\textures\\d.dds"));
    put_tag(payload, "TX01", text("textures/n.dds"));
    put_tag(payload, "TX02", text("textures/g.dds"));
    put_tag(payload, "TX04", text("textures/m.dds"));
    put_tag(payload, "TX05", text("textures/s.dds"));

    const auto fields = decode_texture_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyTextureSet"));
    CHECK_EQ(fields.textures.size(), 6u);
    CHECK_EQ(fields.textures[0], std::string("textures\\d.dds"));
    CHECK_EQ(fields.textures[1], std::string("textures/n.dds"));
    CHECK_EQ(fields.textures[2], std::string("textures/g.dds"));
    CHECK_EQ(fields.textures[3], std::string("textures/c.dds"));
    CHECK_EQ(fields.textures[4], std::string("textures/m.dds"));
    CHECK_EQ(fields.textures[5], std::string("textures/s.dds"));
}

TEST_CASE(decode_texture_set_reads_flags_and_decal)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{0x34, 0x12});
    put_tag(payload, "DODT", decal_block());

    const auto fields = decode_texture_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.flags, 0x1234u);
    CHECK(fields.hasDecal);

    CHECK_EQ(fields.decal.decalMinWidth, 10.0f);
    CHECK_EQ(fields.decal.decalMaxWidth, 40.0f);
    CHECK_EQ(fields.decal.decalMinHeight, 11.0f);
    CHECK_EQ(fields.decal.decalMaxHeight, 41.0f);
    CHECK_EQ(fields.decal.projectionDepth, 48.0f);
    CHECK_EQ(fields.decal.shininess, 6.0f);
    CHECK_EQ(fields.decal.parallaxScale, 1.5f);
    CHECK_EQ(fields.decal.parallaxPasses, 3u);
    CHECK_EQ(fields.decal.flags, 0x02u);
    CHECK_EQ(fields.decal.padding[0], 0xdd);
    CHECK_EQ(fields.decal.padding[1], 0xee);
    CHECK_EQ(fields.decal.color, 0x11223344u);
}

TEST_CASE(texture_set_defaults_are_six_empty_slots)
{
    const auto fields = decode_texture_set(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.textures.size(), 6u);
    for (const auto& path : fields.textures)
        CHECK(path.empty());
    CHECK_EQ(fields.flags, 0u);
    CHECK(!fields.hasDecal);
    CHECK(!fields.bounds.present);
    // DecalData's constructor defaults apply until DODT replaces them.
    CHECK_EQ(fields.decal.decalMinWidth, 8.0f);
    CHECK_EQ(fields.decal.color, 0xffffffffu);

    TESTextureSet form;
    CHECK_EQ(form.form_type(), 4u);
    CHECK(form.editor_id().empty());
    CHECK(form.full_name().empty());
    CHECK_EQ(form.textures().size(), 6u);
    CHECK(form.texture(0).empty());
    CHECK(form.texture(6).empty());
    CHECK_EQ(form.flags(), 0u);
    CHECK(!form.has_decal());
    CHECK(!form.bounds().present);
}

TEST_CASE(decode_texture_set_rejects_short_fixed_chunks)
{
    struct Case
    {
        const char* tag;
        std::size_t size;
    };
    const Case cases[] = {{"OBND", 11}, {"DNAM", 1}, {"DODT", TextureSetDecalData::kSize - 1}};

    for (const auto& item : cases)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, item.tag, std::vector<std::uint8_t>(item.size, 0x11));

        const auto fields = decode_texture_set(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(item.tag) != std::string::npos);
    }
}

TEST_CASE(texture_set_decodes_obnd)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", [] {
        std::vector<std::uint8_t> data;
        for (const std::int16_t value : {std::int16_t{-4}, std::int16_t{-5}, std::int16_t{-6}, std::int16_t{7},
                                         std::int16_t{8}, std::int16_t{9}})
            put_u16(data, static_cast<std::uint16_t>(value));
        return data;
    }());

    const auto fields = decode_texture_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -4);
    CHECK_EQ(fields.bounds.min[1], -5);
    CHECK_EQ(fields.bounds.min[2], -6);
    CHECK_EQ(fields.bounds.max[0], 7);
    CHECK_EQ(fields.bounds.max[1], 8);
    CHECK_EQ(fields.bounds.max[2], 9);
}

TEST_CASE(texture_set_constructs_through_the_factory)
{
    register_texture_set_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryTextureSet"));
    put_tag(payload, "TX00", text("textures/factory_d.dds"));
    put_tag(payload, "TX01", text("textures/factory_n.dds"));
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{0x01, 0x00});
    put_tag(payload, "DODT", decal_block());

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(4, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 4u);

    auto* textureSet = static_cast<TESTextureSet*>(form);
    CHECK_EQ(textureSet->editor_id(), std::string("FactoryTextureSet"));
    CHECK_EQ(textureSet->texture(0), std::string("textures/factory_d.dds"));
    CHECK_EQ(textureSet->texture(1), std::string("textures/factory_n.dds"));
    CHECK_EQ(textureSet->flags(), 1u);
    CHECK(textureSet->has_decal());
    CHECK_EQ(textureSet->decal().projectionDepth, 48.0f);
    form->~FormBase();
}

TEST_CASE(texture_set_factory_refuses_a_malformed_record)
{
    register_texture_set_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{0x01});

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(4, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}

TEST_CASE(decode_texture_set_skips_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("SkipUnknown"));
    // No case in LoadForm, so neither may disturb the decoded values.
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "MNAM", std::vector<std::uint8_t>(4, 0xbb));
    put_tag(payload, "TX00", text("textures/kept.dds"));
    put_tag(payload, "HNAM", std::vector<std::uint8_t>(2, 0xcc));
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{0x05, 0x00});

    const auto fields = decode_texture_set(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("SkipUnknown"));
    CHECK_EQ(fields.textures[0], std::string("textures/kept.dds"));
    CHECK_EQ(fields.flags, 5u);
}
