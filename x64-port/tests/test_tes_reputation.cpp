#include "form_factory.hpp"
#include "form_type.hpp"
#include "tes_reputation.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

static_assert(form_type::from_signature(form_type::pack_signature("REPU")) == 104,
              "REPU is form type 104 in the engine's record table");
static_assert(TESReputation::kFormType == 104);
static_assert(kReputationDataBytes == 4, "DATA is ReputationLimitData::m_fMaximumReputation, one float");
static_assert(kReputationBoundDataBytes == 12, "OBND is read as 12 bytes");
static_assert(sizeof(float) == 4);

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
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

std::vector<std::uint8_t> float_bytes(float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    std::vector<std::uint8_t> data;
    put_u32(data, bits);
    return data;
}

float float_from_bits(std::uint32_t bits)
{
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
} // namespace

TEST_CASE(decode_reputation_reads_identity_icons_and_maximum)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("REPUNCR"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    put_tag(payload, "FULL", text("NCR Reputation"));
    put_tag(payload, "ICON", text("\\interface\\icons\\faction_ncr.dds"));
    put_tag(payload, "MICO", text("\\interface\\icons\\faction_ncr_small.dds"));
    put_tag(payload, "DATA", float_bytes(75.0f));
    put_tag(payload, "ZZZZ", {0xaa, 0xbb}); // No default case in the retail switch.

    const auto fields = decode_reputation(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("REPUNCR"));
    CHECK_EQ(fields.fullName, std::string("NCR Reputation"));
    // TESTexture::ReadTextureData removes one leading backslash from both ICON and MICO.
    CHECK_EQ(fields.icon, std::string("interface\\icons\\faction_ncr.dds"));
    CHECK_EQ(fields.messageIcon, std::string("interface\\icons\\faction_ncr_small.dds"));
    CHECK_EQ(fields.maximumReputation, 75.0f);
}

TEST_CASE(decode_reputation_zero_fills_short_data_and_keeps_leading_bytes)
{
    // Two-byte DATA: the missing high half is zero, so the value is 0.0f rather than the low half of some float.
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {0x00, 0x00});
        const auto fields = decode_reputation(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.maximumReputation, 0.0f);
    }

    // Three-byte DATA: the missing high byte is zero-filled, so the bits are 0x00c00000.
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {0x00, 0x00, 0xc0});
        const auto fields = decode_reputation(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.maximumReputation, float_from_bits(0x00c00000u));
    }

    // Empty DATA: nothing is copied, so the zero-initialised value stands.
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", {});
        const auto fields = decode_reputation(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.maximumReputation, 0.0f);
    }

    // Longer DATA: the first four bytes win and the trailing bytes are ignored.
    {
        std::vector<std::uint8_t> payload;
        std::vector<std::uint8_t> data = float_bytes(1.5f);
        data.push_back(0xff);
        data.push_back(0xff);
        put_tag(payload, "DATA", data);
        const auto fields = decode_reputation(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.maximumReputation, 1.5f);
    }

    // Repeated DATA: the last chunk overwrites, like the member assignment in Load's loop.
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", float_bytes(10.0f));
        put_tag(payload, "DATA", float_bytes(20.0f));
        const auto fields = decode_reputation(payload.data(), payload.size());
        CHECK(fields.error.empty());
        CHECK_EQ(fields.maximumReputation, 20.0f);
    }
}

TEST_CASE(decode_reputation_defaults_when_tags_are_missing)
{
    // A short OBND is consumed and dropped: there is no bound-data member, so nothing is validated or stored.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "OBND", {1, 2, 3});

    const auto fields = decode_reputation(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.fullName.empty());
    CHECK(fields.icon.empty());
    CHECK(fields.messageIcon.empty());
    CHECK_EQ(fields.maximumReputation, 0.0f);
}

TEST_CASE(decode_reputation_empty_icon_clears_the_path)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ICON", {});
    put_tag(payload, "MICO", {0});

    const auto fields = decode_reputation(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.icon.empty());
    CHECK(fields.messageIcon.empty());
}

TEST_CASE(reputation_registers_and_constructs_through_the_factory)
{
    register_reputation_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("REPUFactory"));
    put_tag(payload, "FULL", text("Factory Reputation"));
    put_tag(payload, "ICON", text("\\interface\\icons\\factory.dds"));
    put_tag(payload, "MICO", text("interface\\icons\\factory_small.dds"));
    put_tag(payload, "DATA", float_bytes(40.0f));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(TESReputation::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 104u);

    auto* reputation = static_cast<TESReputation*>(form);
    CHECK_EQ(reputation->editor_id(), std::string("REPUFactory"));
    CHECK_EQ(reputation->full_name(), std::string("Factory Reputation"));
    CHECK_EQ(reputation->icon(), std::string("interface\\icons\\factory.dds"));
    CHECK_EQ(reputation->message_icon(), std::string("interface\\icons\\factory_small.dds"));
    CHECK_EQ(reputation->maximum_reputation(), 40.0f);
    form->~FormBase();
}
