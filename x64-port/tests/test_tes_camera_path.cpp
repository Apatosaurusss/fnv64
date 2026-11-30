#include "form_factory.hpp"
#include "tes_camera_path.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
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

// ANAM carries the parent and previous path FormIDs back to back.
std::vector<std::uint8_t> path_links(std::uint32_t parent, std::uint32_t previous)
{
    std::vector<std::uint8_t> data;
    put_u32(data, parent);
    put_u32(data, previous);
    return data;
}

// A distinctive 28-byte TESConditionItem image: the first byte identifies the blob.
std::vector<std::uint8_t> condition(std::uint8_t marker)
{
    std::vector<std::uint8_t> data(BGSCameraPath::kConditionBytes, 0);
    for (std::size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<std::uint8_t>(marker + i);
    return data;
}
} // namespace

TEST_CASE(decode_camera_path_reads_the_load_switch)
{
    const auto ctda = condition(0x40);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VATSGenericPath"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0x7f));   // dropped
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x02});
    put_tag(payload, "SNAM", form_id(0x000a0b0c));
    put_tag(payload, "SNAM", form_id(0x000d0e0f));
    put_tag(payload, "CTDA", ctda);
    put_tag(payload, "ANAM", path_links(0x00010203, 0x00040506));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>{1, 2, 3});

    const auto fields = decode_camera_path(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("VATSGenericPath"));
    CHECK_EQ(fields.flags, 0x02u);

    // SNAM is the shot list, in record order.
    CHECK_EQ(fields.cameraShots.size(), std::size_t{2});
    CHECK_EQ(fields.cameraShots[0], 0x000a0b0cu);
    CHECK_EQ(fields.cameraShots[1], 0x000d0e0fu);

    // One 28-byte CTDA image, including the +0x18 run-on reference link.
    CHECK_EQ(fields.conditions.size(), std::size_t{1});
    for (std::size_t i = 0; i < fields.conditions[0].size(); ++i)
        CHECK_EQ(fields.conditions[0][i], ctda[i]);

    // ANAM: parent then previous.
    CHECK_EQ(fields.parentPath, 0x00010203u);
    CHECK_EQ(fields.previousPath, 0x00040506u);
}

TEST_CASE(decode_camera_path_keeps_the_reset_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Defaults"));

    const auto fields = decode_camera_path(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Defaults"));
    CHECK_EQ(fields.flags, 0u);                  // ResetFormData clears cFlags
    CHECK(fields.cameraShots.empty());
    CHECK(fields.conditions.empty());
    CHECK_EQ(fields.parentPath, 0u);             // ResetFormData clears both links
    CHECK_EQ(fields.previousPath, 0u);
}

TEST_CASE(decode_camera_path_zero_fills_short_blocks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{});
    put_tag(payload, "SNAM", std::vector<std::uint8_t>{0x11, 0x22, 0x33});
    put_tag(payload, "ANAM", std::vector<std::uint8_t>{0xaa, 0xbb});
    put_tag(payload, "CTDA", std::vector<std::uint8_t>{0x01, 0x02, 0x03});

    const auto fields = decode_camera_path(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.cameraShots.size(), std::size_t{1});
    CHECK_EQ(fields.cameraShots[0], 0x00332211u);
    CHECK_EQ(fields.parentPath, 0x0000bbaau);
    CHECK_EQ(fields.previousPath, 0u);

    CHECK_EQ(fields.conditions.size(), std::size_t{1});
    CHECK_EQ(fields.conditions[0][0], 0x01u);
    CHECK_EQ(fields.conditions[0][1], 0x02u);
    CHECK_EQ(fields.conditions[0][2], 0x03u);
    for (std::size_t i = 3; i < fields.conditions[0].size(); ++i)
        CHECK_EQ(fields.conditions[0][i], 0u);
}

TEST_CASE(decode_camera_path_keeps_the_last_anam_pair)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ANAM", path_links(0x00000011, 0x00000022));
    put_tag(payload, "ANAM", path_links(0x00000033, 0x00000044));

    const auto fields = decode_camera_path(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.parentPath, 0x00000033u);
    CHECK_EQ(fields.previousPath, 0x00000044u);
}

TEST_CASE(decode_camera_path_caps_the_editor_id_at_512_bytes)
{
    // GetChunkData(editorID, 512) copies 511 bytes and forces a terminator when the chunk is larger.
    std::vector<std::uint8_t> longId(600, 'A');

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", longId);

    const auto fields = decode_camera_path(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId.size(), BGSCameraPath::kEditorIdBytes - 1);
    CHECK(fields.editorId == std::string(511, 'A'));
}

TEST_CASE(decode_camera_path_rejects_broken_framing)
{
    {
        // A subrecord header that stops after the tag cannot be framed.
        std::vector<std::uint8_t> payload{'E', 'D', 'I', 'D', 0x01};
        const auto fields = decode_camera_path(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        // A declared size that runs past the payload cannot be framed.
        std::vector<std::uint8_t> payload{'E', 'D', 'I', 'D', 0x40, 0x00, 'A'};
        const auto fields = decode_camera_path(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        // An extended size with no following subrecord cannot be framed.
        std::vector<std::uint8_t> payload{'X', 'X', 'X', 'X', 0x04, 0x00, 0x04, 0x00, 0x00, 0x00};
        const auto fields = decode_camera_path(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(camera_path_reports_the_data_flag_queries)
{
    CameraPathFields fields;
    fields.flags = 0x81;
    BGSCameraPath path(std::move(fields));
    CHECK(!path.is_flag2_set());
    CHECK(path.is_flag80_set());
    CHECK(!path.zoom_default());
    CHECK(path.zoom_disable());
}

TEST_CASE(camera_path_constructs_through_the_factory)
{
    register_camera_path_form();

    const auto ctda = condition(0x60);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryPath"));
    put_tag(payload, "DATA", std::vector<std::uint8_t>{0x08});
    put_tag(payload, "SNAM", form_id(0x00030405));
    put_tag(payload, "CTDA", ctda);
    put_tag(payload, "ANAM", path_links(0x00060708, 0x00090a0b));

    alignas(FormBase) unsigned char memory[2048] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(92, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 92u);
    CHECK_EQ(port_form_size(92), sizeof(BGSCameraPath));

    auto* path = static_cast<BGSCameraPath*>(form);
    CHECK_EQ(path->editor_id(), std::string("FactoryPath"));
    CHECK_EQ(path->flags(), 0x08u);
    CHECK_EQ(path->camera_shots().size(), std::size_t{1});
    CHECK_EQ(path->camera_shots()[0], 0x00030405u);
    CHECK_EQ(path->parent_path(), 0x00060708u);
    CHECK_EQ(path->previous_path(), 0x00090a0bu);
    CHECK_EQ(path->conditions().size(), std::size_t{1});
    for (std::size_t i = 0; i < path->conditions()[0].size(); ++i)
        CHECK_EQ(path->conditions()[0][i], ctda[i]);
    path->~BGSCameraPath();
}
