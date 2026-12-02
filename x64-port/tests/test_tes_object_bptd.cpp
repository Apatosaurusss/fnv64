#include "form_factory.hpp"
#include "tes_object_bptd.hpp"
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

void set_f32(std::vector<std::uint8_t>& out, std::size_t offset, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    for (int i = 0; i < 4; ++i)
        out[offset + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>((bits >> (8 * i)) & 0xff);
}

// BPND is a fixed 84-byte block: part ID at +0x06 and hit chance at +0x09 sit around the retained fields and are
// deliberately populated here to show the reader skips them. Explosion chance is a float at +0x14.
std::vector<std::uint8_t> bpnd(float damageMultiplier, std::uint8_t flags, std::uint8_t partType,
                               std::uint8_t healthPercent, std::int8_t actorValue, std::uint8_t hitChance,
                               float explosionChance, float debrisScale)
{
    std::vector<std::uint8_t> data(84, 0);
    set_f32(data, 0, damageMultiplier);
    data[4] = flags;
    data[5] = partType;
    data[6] = 0xa5;   // part ID, not retained
    data[7] = static_cast<std::uint8_t>(actorValue);
    data[8] = healthPercent;
    data[9] = hitChance;
    set_f32(data, 20, explosionChance);
    set_f32(data, 24, debrisScale);
    return data;
}
} // namespace

TEST_CASE(decode_bptd_keeps_part_order_and_the_requested_fields)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyBodyParts"));
    put_tag(payload, "MODL", text("character\\bodyparts.nif"));
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0x11));   // skipped
    put_tag(payload, "BPTN", text("Torso"));
    put_tag(payload, "BPNN", text("TorsoNode"));                     // skipped
    put_tag(payload, "BPND", bpnd(1.5f, 0x0b, 0, 100, -1, 77, 25.0f, 2.0f));
    put_tag(payload, "NAM1", text("character\\torsogore.nif"));      // skipped
    put_tag(payload, "BPTN", text("Head"));
    put_tag(payload, "BPND", bpnd(2.0f, 0x08, 1, 50, 5, 0, 0.0f, 0.1f));
    put_tag(payload, "RAGA", std::vector<std::uint8_t>(4, 0x22));    // skipped

    const auto fields = decode_bptd(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyBodyParts"));
    CHECK_EQ(fields.model, std::string("character\\bodyparts.nif"));
    CHECK_EQ(fields.bodyParts.size(), 2u);

    CHECK_EQ(fields.bodyParts[0].partName, std::string("Torso"));
    CHECK_EQ(fields.bodyParts[0].damageMultiplier, 1.5f);
    CHECK_EQ(fields.bodyParts[0].flags, 0x0bu);
    CHECK_EQ(fields.bodyParts[0].partType, 0u);
    CHECK_EQ(fields.bodyParts[0].healthPercent, 100u);
    CHECK_EQ(fields.bodyParts[0].actorValue, -1);
    CHECK_EQ(fields.bodyParts[0].explosionChance, 25.0f);
    CHECK_EQ(fields.bodyParts[0].debrisScale, 2.0f);

    CHECK_EQ(fields.bodyParts[1].partName, std::string("Head"));
    CHECK_EQ(fields.bodyParts[1].damageMultiplier, 2.0f);
    CHECK_EQ(fields.bodyParts[1].flags, 0x08u);
    CHECK_EQ(fields.bodyParts[1].partType, 1u);
    CHECK_EQ(fields.bodyParts[1].healthPercent, 50u);
    CHECK_EQ(fields.bodyParts[1].actorValue, 5);
    CHECK_EQ(fields.bodyParts[1].explosionChance, 0.0f);
    CHECK_EQ(fields.bodyParts[1].debrisScale, 0.1f);
}

TEST_CASE(decode_bptd_defaults_missing_parts_and_part_fields)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyBodyParts"));

    auto fields = decode_bptd(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(fields.bodyParts.empty());

    // A part name without BPND leaves the BodyPartInfo defaults from BodyPartInfo::Initialize.
    payload.clear();
    put_tag(payload, "BPTN", text("Torso"));
    fields = decode_bptd(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.bodyParts.size(), 1u);
    CHECK_EQ(fields.bodyParts[0].partName, std::string("Torso"));
    CHECK_EQ(fields.bodyParts[0].damageMultiplier, 1.0f);
    CHECK_EQ(fields.bodyParts[0].flags, 0u);
    CHECK_EQ(fields.bodyParts[0].partType, 0u);
    CHECK_EQ(fields.bodyParts[0].healthPercent, 100u);
    CHECK_EQ(fields.bodyParts[0].actorValue, -1);
    CHECK_EQ(fields.bodyParts[0].explosionChance, 0.0f);
    CHECK_EQ(fields.bodyParts[0].debrisScale, 1.0f);
}

TEST_CASE(decode_bptd_rejects_a_short_part_chunk)
{
    for (const std::size_t partSize : {std::size_t{0}, std::size_t{10}, std::size_t{83}})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "BPTN", text("Torso"));
        put_tag(payload, "BPND", std::vector<std::uint8_t>(partSize, 0x33));

        const auto fields = decode_bptd(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("84") != std::string::npos);
    }
}

TEST_CASE(bptd_constructs_through_the_factory)
{
    register_bptd_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("PlayerBodyPartData"));
    put_tag(payload, "MODL", text("character\\bodyparts.nif"));
    put_tag(payload, "FULL", text("Player Body Parts"));
    put_tag(payload, "BPTN", text("Torso"));
    put_tag(payload, "BPND", bpnd(1.0f, 0x0b, 0, 100, -1, 0, 0.0f, 1.0f));
    put_tag(payload, "BPTN", text("Brain"));
    put_tag(payload, "BPND", bpnd(3.0f, 0x01, 13, 25, 7, 0, 50.0f, 0.5f));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(87, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 87u);

    auto* bptd = static_cast<BGSBodyPartData*>(form);
    CHECK_EQ(bptd->editor_id(), std::string("PlayerBodyPartData"));
    CHECK_EQ(bptd->model(), std::string("character\\bodyparts.nif"));
    CHECK_EQ(bptd->full_name(), std::string("Player Body Parts"));
    CHECK_EQ(bptd->body_part_count(), 2u);
    CHECK_EQ(bptd->body_parts()[0].partName, std::string("Torso"));
    CHECK_EQ(bptd->body_parts()[1].partName, std::string("Brain"));
    CHECK_EQ(bptd->body_parts()[1].partType, 13u);
    CHECK_EQ(bptd->body_parts()[1].damageMultiplier, 3.0f);
    CHECK_EQ(bptd->body_parts()[1].healthPercent, 25u);
    CHECK_EQ(bptd->body_part(2), nullptr);
    form->~FormBase();
}
