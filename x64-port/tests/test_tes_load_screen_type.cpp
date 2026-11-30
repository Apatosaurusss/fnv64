#include "form_factory.hpp"
#include "tes_load_screen_type.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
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
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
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

void set_u32(std::vector<std::uint8_t>& data, std::size_t offset, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        data[offset + shift / 8] = static_cast<std::uint8_t>((value >> shift) & 0xff);
}

void set_f32(std::vector<std::uint8_t>& data, std::size_t offset, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    set_u32(data, offset, bits);
}

// The 0x58-byte LSCT DATA block, written field by field at the xEdit offsets.
std::vector<std::uint8_t> data_block()
{
    std::vector<std::uint8_t> data(LsctData::kSize, 0);
    set_u32(data, 0x00, 2);          // Type: Objective
    set_u32(data, 0x04, 640);        // X
    set_u32(data, 0x08, 360);        // Y
    set_u32(data, 0x0c, 1280);       // Width
    set_u32(data, 0x10, 720);        // Height
    set_f32(data, 0x14, 0.25f);      // Orientation
    set_u32(data, 0x18, 3);          // Font 1
    set_f32(data, 0x1c, 0.9f);       // Font 1 red
    set_f32(data, 0x20, 0.8f);       // Font 1 green
    set_f32(data, 0x24, 0.7f);       // Font 1 blue
    set_u32(data, 0x28, 2);          // Font 1 alignment: centre
    set_u32(data, 0x2c, 0x11111111); // Unknown
    set_u32(data, 0x30, 0x22222222);
    set_u32(data, 0x34, 0x33333333);
    set_u32(data, 0x38, 0x44444444);
    set_u32(data, 0x3c, 0x55555555);
    set_u32(data, 0x40, 5);          // Font 2
    set_f32(data, 0x44, 0.6f);       // Font 2 red
    set_f32(data, 0x48, 0.5f);       // Font 2 green
    set_f32(data, 0x4c, 0.4f);       // Font 2 blue
    set_u32(data, 0x50, 0x66666666); // Unknown
    set_u32(data, 0x54, 4);          // Stats
    return data;
}

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> data(12, 0);
    set_u32(data, 0, 0xfffffff9);    // min.x = -7, min.y = -8
    set_u32(data, 4, 0xfffefff0);    // min.z = -16, max.x = -1
    set_u32(data, 8, 0x00090008);    // max.y = 8, max.z = 9
    return data;
}
} // namespace

TEST_CASE(decode_load_screen_type_reads_every_data_field)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("DefaultLoadScreenType"));
    put_tag(payload, "DATA", data_block());

    const auto fields = decode_load_screen_type(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("DefaultLoadScreenType"));

    CHECK_EQ(fields.data.type, 2u);
    CHECK_EQ(fields.data.x, 640u);
    CHECK_EQ(fields.data.y, 360u);
    CHECK_EQ(fields.data.width, 1280u);
    CHECK_EQ(fields.data.height, 720u);
    CHECK_EQ(fields.data.orientation, 0.25f);
    CHECK_EQ(fields.data.font1, 3u);
    CHECK_EQ(fields.data.font1Red, 0.9f);
    CHECK_EQ(fields.data.font1Green, 0.8f);
    CHECK_EQ(fields.data.font1Blue, 0.7f);
    CHECK_EQ(fields.data.font1Alignment, 2u);
    CHECK_EQ(fields.data.unknown1[0], 0x11111111u);
    CHECK_EQ(fields.data.unknown1[1], 0x22222222u);
    CHECK_EQ(fields.data.unknown1[2], 0x33333333u);
    CHECK_EQ(fields.data.unknown1[3], 0x44444444u);
    CHECK_EQ(fields.data.unknown1[4], 0x55555555u);
    CHECK_EQ(fields.data.font2, 5u);
    CHECK_EQ(fields.data.font2Red, 0.6f);
    CHECK_EQ(fields.data.font2Green, 0.5f);
    CHECK_EQ(fields.data.font2Blue, 0.4f);
    CHECK_EQ(fields.data.unknown2, 0x66666666u);
    CHECK_EQ(fields.data.stats, 4u);

    // The wire block is exactly 0x58 bytes and the class is type 110.
    CHECK_EQ(sizeof(LsctData), 0x58u);
    CHECK_EQ(TESLoadScreenType::kDataSize, 0x58u);
    CHECK_EQ(TESLoadScreenType::kFormType, 110u);
}

TEST_CASE(decode_load_screen_type_defaults_are_zeroed)
{
    // The constructor calls LoadScreenTypeData::Initialize, so a record without DATA keeps an all-zero block.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NoData"));

    const auto fields = decode_load_screen_type(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("NoData"));
    CHECK_EQ(fields.data.type, 0u);
    CHECK_EQ(fields.data.orientation, 0.0f);
    CHECK_EQ(fields.data.font1Red, 0.0f);
    CHECK_EQ(fields.data.unknown1[4], 0u);
    CHECK_EQ(fields.data.unknown2, 0u);
    CHECK_EQ(fields.data.stats, 0u);

    TESLoadScreenType fresh;
    CHECK_EQ(fresh.form_type(), 110u);
    CHECK(fresh.editor_id().empty());
    CHECK_EQ(fresh.data().type, 0u);
    CHECK_EQ(fresh.data().orientation, 0.0f);
    CHECK_EQ(fresh.data().stats, 0u);
}

TEST_CASE(decode_load_screen_type_zero_fills_short_data)
{
    // ReadTypedData copies min(chunk, 0x58) into a zeroed member: only the bytes present decode and the rest stay zero.
    std::vector<std::uint8_t> block(8, 0);
    set_u32(block, 0x00, 1);      // XP Progress
    set_u32(block, 0x04, 512);    // X; orientation and everything later unsupplied

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", block);

    const auto fields = decode_load_screen_type(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data.type, 1u);
    CHECK_EQ(fields.data.x, 512u);
    CHECK_EQ(fields.data.y, 0u);
    CHECK_EQ(fields.data.orientation, 0.0f);
    CHECK_EQ(fields.data.font1, 0u);
    CHECK_EQ(fields.data.font1Blue, 0.0f);
    CHECK_EQ(fields.data.stats, 0u);
}

TEST_CASE(decode_load_screen_type_ignores_unknown_tags_and_long_data)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "OBND", obnd()); // TESForm::readOBNDSubRecord, no member here
    // Texture/model and rotation/zoom tags from other games: TESLoadScreenType::LoadForm has no case for any of them.
    put_tag(payload, "ICON", text("Textures\\Loading\\test.dds"));
    put_tag(payload, "MODL", text("Meshes\\Loading\\test.nif"));
    put_tag(payload, "RNAM", std::vector<std::uint8_t>(6, 0x40));
    put_tag(payload, "SNAM", std::vector<std::uint8_t>(4, 0x3f));
    put_tag(payload, "ONAM", std::vector<std::uint8_t>(4, 0x3e));
    put_tag(payload, "ZNAM", std::vector<std::uint8_t>(8, 0x3d));
    put_tag(payload, "EDID", text("PastUnknown"));

    auto data = data_block();
    data.push_back(0x5a); // past the struct: ReadTypedData copies 0x58 bytes and ignores the rest
    data.push_back(0x5b);
    put_tag(payload, "DATA", data);

    const auto fields = decode_load_screen_type(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("PastUnknown"));
    CHECK_EQ(fields.data.type, 2u);
    CHECK_EQ(fields.data.orientation, 0.25f); // from DATA, not from RNAM/SNAM/ONAM/ZNAM
    CHECK_EQ(fields.data.font1Alignment, 2u);
    CHECK_EQ(fields.data.stats, 4u);

    // A short OBND is still accepted and dropped; it is not a malformed record.
    std::vector<std::uint8_t> shortObnd;
    put_tag(shortObnd, "OBND", std::vector<std::uint8_t>{0x01, 0x02, 0x03});
    const auto shortFields = decode_load_screen_type(shortObnd.data(), shortObnd.size());
    CHECK(shortFields.error.empty());
    CHECK_EQ(shortFields.data.type, 0u);
}

TEST_CASE(load_screen_type_constructs_through_the_factory)
{
    register_load_screen_type_form();

    // The reference's own sizeof assertion for type 110.
    const auto* entry = reference_form_type(110);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0x70u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryLoadScreenType"));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "DATA", data_block());

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(110, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 110u);

    auto* lsct = static_cast<TESLoadScreenType*>(form);
    CHECK_EQ(lsct->editor_id(), std::string("FactoryLoadScreenType"));
    CHECK_EQ(lsct->data().type, 2u);
    CHECK_EQ(lsct->data().x, 640u);
    CHECK_EQ(lsct->data().height, 720u);
    CHECK_EQ(lsct->data().orientation, 0.25f);
    CHECK_EQ(lsct->data().font1, 3u);
    CHECK_EQ(lsct->data().font1Green, 0.8f);
    CHECK_EQ(lsct->data().font2, 5u);
    CHECK_EQ(lsct->data().font2Blue, 0.4f);
    CHECK_EQ(lsct->data().stats, 4u);

    // Registration is one per type.
    CHECK(!register_form_constructor(110, &construct_load_screen_type_record));
    form->~FormBase();
}

TEST_CASE(load_screen_type_factory_refuses_a_malformed_record)
{
    register_load_screen_type_form();
    // A declared chunk whose payload is missing is a malformed subrecord walk, not a default.
    const std::uint8_t truncated[] = {'D', 'A', 'T', 'A', 0x58, 0x00, 0x01};
    const char* error = nullptr;
    alignas(FormBase) unsigned char memory[512] = {};
    CHECK(construct_form(110, memory, truncated, sizeof truncated, &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
