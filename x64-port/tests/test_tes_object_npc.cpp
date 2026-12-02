#include "form_factory.hpp"
#include "tes_object_npc.hpp"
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
    for (int index = 0; index < 4; ++index)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * index)) & 0xff));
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

std::vector<std::uint8_t> float_block(std::size_t count, float first)
{
    std::vector<std::uint8_t> data;
    for (std::size_t index = 0; index < count; ++index)
        put_f32(data, first + static_cast<float>(index));
    return data;
}

// The 24-byte ACBS shape TESActorBaseData::Save writes.
std::vector<std::uint8_t> acbs(std::uint32_t flags, std::uint16_t fatigue, std::uint16_t level,
                               std::uint16_t calcLevelMin, std::uint16_t calcLevelMax, std::uint16_t speedMultiplier,
                               float karma, std::uint16_t disposition, std::uint16_t templateFlags)
{
    std::vector<std::uint8_t> data;
    put_u32(data, flags);
    put_u16(data, fatigue);
    put_u16(data, 0); // +0x06, cleared by the reference
    put_u16(data, level);
    put_u16(data, calcLevelMin);
    put_u16(data, calcLevelMax);
    put_u16(data, speedMultiplier);
    put_f32(data, karma);
    put_u16(data, disposition);
    put_u16(data, templateFlags);
    return data;
}
} // namespace

TEST_CASE(decode_npc_reads_identity_and_appearance_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RaulTejada"));
    put_tag(payload, "FULL", text("Raul"));
    put_tag(payload, "RNAM", form_id(0x00012345));
    put_tag(payload, "CNAM", form_id(0x00012346));
    put_tag(payload, "HNAM", form_id(0x00012347));
    put_tag(payload, "ENAM", form_id(0x00012348));
    std::vector<std::uint8_t> length;
    put_f32(length, 0.75f);
    put_tag(payload, "LNAM", length);
    put_tag(payload, "HCLR", form_id(0x00aabbcc));
    put_tag(payload, "FNAM", std::vector<std::uint8_t>{0x34, 0x12});
    put_tag(payload, "ACBS", acbs(0x00000015u, 120, 7, 2, 9, 85, 25.5f, 50, 3));

    const auto fields = decode_npc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("RaulTejada"));
    CHECK_EQ(fields.fullName, std::string("Raul"));
    CHECK_EQ(fields.race, 0x00012345u);
    CHECK_EQ(fields.npcClass, 0x00012346u);
    CHECK_EQ(fields.hair, 0x00012347u);
    CHECK_EQ(fields.eyes, 0x00012348u);
    CHECK_EQ(fields.hairLength, 0.75f);
    CHECK_EQ(fields.hairColor, 0x00aabbccu);
    CHECK_EQ(fields.lastRace, 0x1234u);
    CHECK_EQ(fields.acbs.size(), kAcbsBytes);
    CHECK_EQ(fields.actorBase.flags, 0x00000015u);
    CHECK_EQ(fields.actorBase.fatigue, 120);
    CHECK_EQ(fields.actorBase.level, 7);
    CHECK_EQ(fields.actorBase.calcLevelMin, 2);
    CHECK_EQ(fields.actorBase.calcLevelMax, 9);
    CHECK_EQ(fields.actorBase.speedMultiplier, 85);
    CHECK_EQ(fields.actorBase.karma, 25.5f);
    CHECK_EQ(fields.actorBase.disposition, 50);
    CHECK_EQ(fields.actorBase.templateFlags, 3);
}

TEST_CASE(decode_npc_facegen_blocks_keep_the_retail_dimensions)
{
    // FGGS and FGTS are 200 bytes (50 floats); FGGA is 120 bytes (30 floats).
    CHECK_EQ(kFaceGenGeometrySymmetricFloats, 50u);
    CHECK_EQ(kFaceGenGeometryAsymmetricFloats, 30u);
    CHECK_EQ(kFaceGenTextureSymmetricFloats, 50u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "FGGS", float_block(kFaceGenGeometrySymmetricFloats, 100.0f));
    put_tag(payload, "FGGA", float_block(kFaceGenGeometryAsymmetricFloats, 200.0f));
    put_tag(payload, "FGTS", float_block(kFaceGenTextureSymmetricFloats, 300.0f));

    const auto fields = decode_npc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.faceGen.geometrySymmetric.size(), 50u);
    CHECK_EQ(fields.faceGen.geometryAsymmetric.size(), 30u);
    CHECK_EQ(fields.faceGen.textureSymmetric.size(), 50u);
    CHECK_EQ(fields.faceGen.geometrySymmetric.front(), 100.0f);
    CHECK_EQ(fields.faceGen.geometrySymmetric.back(), 149.0f);
    CHECK_EQ(fields.faceGen.geometryAsymmetric.front(), 200.0f);
    CHECK_EQ(fields.faceGen.geometryAsymmetric.back(), 229.0f);
    CHECK_EQ(fields.faceGen.textureSymmetric.front(), 300.0f);
    CHECK_EQ(fields.faceGen.textureSymmetric.back(), 349.0f);
}

TEST_CASE(decode_npc_rejects_a_short_facegen_block)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "FGGA", float_block(kFaceGenGeometryAsymmetricFloats - 1, 1.0f));

    const auto fields = decode_npc(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("FGGA") != std::string::npos);
}

TEST_CASE(decode_npc_preserves_head_part_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "PNAM", form_id(0x00112233));
    put_tag(payload, "PNAM", form_id(0x00000001));
    put_tag(payload, "PNAM", form_id(0x00abcdef));

    const auto fields = decode_npc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.headParts.size(), 3u);
    CHECK_EQ(fields.headParts[0], 0x00112233u);
    CHECK_EQ(fields.headParts[1], 0x00000001u);
    CHECK_EQ(fields.headParts[2], 0x00abcdefu);
}

TEST_CASE(decode_npc_defaults_when_optional_tags_are_missing)
{
    const auto fields = decode_npc(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.race, 0u);
    CHECK_EQ(fields.npcClass, 0u);
    CHECK_EQ(fields.hair, 0u);
    CHECK_EQ(fields.eyes, 0u);
    CHECK_EQ(fields.hairLength, 0.0f);
    CHECK_EQ(fields.hairColor, 0x19324bu); // ResetFormData
    CHECK_EQ(fields.lastRace, 255);        // ResetFormData
    CHECK(fields.headParts.empty());
    CHECK_EQ(fields.faceGen.geometrySymmetric.front(), 0.0f);
    CHECK_EQ(fields.faceGen.geometryAsymmetric.back(), 0.0f);
    CHECK_EQ(fields.faceGen.textureSymmetric.front(), 0.0f);
    CHECK_EQ(fields.actorBase.flags, 0u);
    CHECK_EQ(fields.actorBase.level, 0);
    CHECK_EQ(fields.acbs.front(), 0);
    CHECK_EQ(fields.acbs.back(), 0);
}

TEST_CASE(decode_npc_rejects_a_short_acbs)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ACBS", std::vector<std::uint8_t>(20, 0));

    const auto fields = decode_npc(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("ACBS") != std::string::npos);
}

TEST_CASE(decode_npc_clamps_hair_length)
{
    std::vector<std::uint8_t> payload;
    std::vector<std::uint8_t> length;
    put_f32(length, -2.0f);
    put_tag(payload, "LNAM", length);

    auto fields = decode_npc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.hairLength, 0.0f);

    payload.clear();
    length.clear();
    put_f32(length, 3.0f);
    put_tag(payload, "LNAM", length);
    fields = decode_npc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.hairLength, 1.0f);
}

TEST_CASE(decode_npc_skips_unknown_tags_and_rejects_short_fixed_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "HCLR", form_id(0x00010203));
    auto fields = decode_npc(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.hairColor, 0x00010203u);

    payload.clear();
    put_tag(payload, "FNAM", std::vector<std::uint8_t>{0x01});
    fields = decode_npc(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("FNAM") != std::string::npos);
}

TEST_CASE(npc_constructs_through_the_factory)
{
    register_npc_form();
    CHECK_EQ(port_form_size(42), sizeof(TESNPC));

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("RaulTejada"));
    put_tag(payload, "FULL", text("Raul"));
    put_tag(payload, "HNAM", form_id(0x00012347));
    put_tag(payload, "ACBS", acbs(1, 100, 5, 1, 10, 90, 0.0f, 40, 0));

    alignas(TESNPC) unsigned char memory[sizeof(TESNPC)] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(42, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 42u);

    auto* npc = static_cast<TESNPC*>(form);
    CHECK_EQ(npc->editor_id(), std::string("RaulTejada"));
    CHECK_EQ(npc->full_name(), std::string("Raul"));
    CHECK_EQ(npc->hair(), 0x00012347u);
    CHECK_EQ(npc->actor_base().level, 5);
    CHECK_EQ(npc->last_race(), 255);
    npc->~TESNPC();
}

TEST_CASE(npc_factory_refuses_a_malformed_record)
{
    register_npc_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ACBS", std::vector<std::uint8_t>(12, 0));

    alignas(TESNPC) unsigned char memory[sizeof(TESNPC)] = {};
    const char* error = nullptr;
    CHECK(construct_form(42, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
