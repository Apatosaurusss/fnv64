#include "form_factory.hpp"
#include "tes_idle_marker.hpp"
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

// IDLA: cIdleCount consecutive 32-bit FormIDs.
std::vector<std::uint8_t> link_array(const std::vector<std::uint32_t>& ids)
{
    std::vector<std::uint8_t> data;
    for (const auto id : ids)
        put_u32(data, id);
    return data;
}

std::vector<std::uint8_t> floats(float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    std::vector<std::uint8_t> data;
    put_u32(data, bits);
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

TEST_CASE(decode_idle_marker_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("IdleMarkerChair"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "IDLF", std::vector<std::uint8_t>{0x05});
    put_tag(payload, "IDLC", std::vector<std::uint8_t>{3});
    put_tag(payload, "IDLT", floats(2.5f));
    put_tag(payload, "IDLA", link_array({0x00010001, 0x00010002, 0x00010003}));
    put_tag(payload, "PTDT", std::vector<std::uint8_t>(16, 0x11));   // consumed and discarded
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));    // no case in BGSIdleMarker::Load

    const auto fields = decode_idle_marker(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("IdleMarkerChair"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[0], 10);
    CHECK_EQ(fields.bounds.max[2], 30);
    CHECK_EQ(fields.idleFlags, 0x05u);
    CHECK_EQ(fields.idleCount, 3u);
    CHECK(fields.timer == 2.5f);
    CHECK_EQ(fields.idleLinks.size(), std::size_t{3});
    CHECK_EQ(fields.idleLinks[0], 0x00010001u);
    CHECK_EQ(fields.idleLinks[1], 0x00010002u);
    CHECK_EQ(fields.idleLinks[2], 0x00010003u);
}

TEST_CASE(decode_idle_marker_accepts_the_dword_idle_count)
{
    // IDLC is a byte when the chunk is one byte, otherwise a dword truncated to a byte; the links then follow it.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "IDLC", form_id(2));
    put_tag(payload, "IDLA", link_array({0x00020001, 0x00020002}));

    const auto fields = decode_idle_marker(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.idleCount, 2u);
    CHECK_EQ(fields.idleLinks.size(), std::size_t{2});
    CHECK_EQ(fields.idleLinks[0], 0x00020001u);
    CHECK_EQ(fields.idleLinks[1], 0x00020002u);
}

TEST_CASE(decode_idle_marker_guards_the_link_array_with_the_count)
{
    // The reference allocates zeroed slots on IDLC and fills them only when IDLA is exactly cIdleCount * 4 bytes.
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLC", std::vector<std::uint8_t>{2});

        const auto fields = decode_idle_marker(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.idleCount, 2u);
        CHECK_EQ(fields.idleLinks.size(), std::size_t{2});
        CHECK_EQ(fields.idleLinks[0], 0u);
        CHECK_EQ(fields.idleLinks[1], 0u);
    }
    {
        // A short IDLA is ignored by the reference, leaving the zeroed slots alone rather than failing the record.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLC", std::vector<std::uint8_t>{2});
        put_tag(payload, "IDLA", form_id(0x00030001));

        const auto fields = decode_idle_marker(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.idleLinks.size(), std::size_t{2});
        CHECK_EQ(fields.idleLinks[0], 0u);
    }
    {
        // An IDLA that arrives before IDLC has no collection to fill and is ignored the same way.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "IDLA", link_array({0x00040001}));
        put_tag(payload, "IDLC", std::vector<std::uint8_t>{1});

        const auto fields = decode_idle_marker(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.idleLinks.size(), std::size_t{1});
        CHECK_EQ(fields.idleLinks[0], 0u);
    }
}

TEST_CASE(decode_idle_marker_defaults_when_tags_are_missing)
{
    const std::vector<std::uint8_t> payload;

    const auto fields = decode_idle_marker(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.idleFlags, 0u);   // BGSIdleCollection::InitializeComponent
    CHECK_EQ(fields.idleCount, 0u);
    CHECK(fields.idleLinks.empty());
    CHECK(fields.timer == 0.0f);

    // The default object is type 48 with the same empty collection.
    BGSIdleMarker form;
    CHECK_EQ(form.form_type(), 48u);
    CHECK(form.editor_id().empty());
    CHECK_EQ(form.bounds().present, false);
    CHECK_EQ(form.idle_flags(), 0u);
    CHECK_EQ(form.idle_count(), 0u);
    CHECK(form.idle_links().empty());
    CHECK(form.timer() == 0.0f);
}

TEST_CASE(decode_idle_marker_rejects_short_fixed_chunks)
{
    // OBND 12, IDLF 1, IDLT 4 and PTDT 16 are unconditional reads; IDLC needs 1 or at least 4 bytes.
    struct ShortChunk
    {
        const char* tag;
        std::size_t size;
    };
    for (const auto& shorter : {ShortChunk{"OBND", 11}, ShortChunk{"IDLF", 0}, ShortChunk{"IDLT", 3},
                                ShortChunk{"IDLC", 0}, ShortChunk{"IDLC", 2}, ShortChunk{"IDLC", 3},
                                ShortChunk{"PTDT", 15}})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, shorter.tag, std::vector<std::uint8_t>(shorter.size, 0));

        const auto fields = decode_idle_marker(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find(shorter.tag) != std::string::npos);
    }
}

TEST_CASE(idle_marker_constructs_through_the_factory)
{
    register_idle_marker_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryMarker"));
    put_tag(payload, "OBND", obnd(-4, -5, -6, 7, 8, 9));
    put_tag(payload, "IDLF", std::vector<std::uint8_t>{0x01});
    put_tag(payload, "IDLC", std::vector<std::uint8_t>{2});
    put_tag(payload, "IDLT", floats(0.75f));
    put_tag(payload, "IDLA", link_array({0x00050001, 0x00050002}));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(48, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 48u);

    auto* marker = static_cast<BGSIdleMarker*>(form);
    CHECK_EQ(marker->editor_id(), std::string("FactoryMarker"));
    CHECK_EQ(marker->bounds().min[1], -5);
    CHECK_EQ(marker->bounds().max[2], 9);
    CHECK_EQ(marker->idle_flags(), 0x01u);
    CHECK_EQ(marker->idle_count(), 2u);
    CHECK(marker->timer() == 0.75f);
    CHECK_EQ(marker->idle_links().size(), std::size_t{2});
    CHECK_EQ(marker->idle_links()[0], 0x00050001u);
    CHECK_EQ(marker->idle_links()[1], 0x00050002u);
    form->~FormBase();
}

TEST_CASE(idle_marker_factory_refuses_a_malformed_record)
{
    register_idle_marker_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "IDLT", std::vector<std::uint8_t>{1, 2, 3});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(48, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
