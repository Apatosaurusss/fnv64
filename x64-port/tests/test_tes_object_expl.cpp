#include "form_factory.hpp"
#include "tes_object_expl.hpp"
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
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xff));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xff));
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xff));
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

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

// The fixed 52-byte DATA block, written field by field at the reference offsets.
std::vector<std::uint8_t> expl_data(float force, float damage, float radius, std::uint32_t light, std::uint32_t sound1,
                                    std::uint32_t flags, float isRadius, std::uint32_t impactDataSet,
                                    std::uint32_t sound2, float radiationLevel, float radiationDissipation,
                                    float radiationRadius, std::uint32_t soundLevel)
{
    std::vector<std::uint8_t> data;
    put_f32(data, force);                       // +0x00
    put_f32(data, damage);                      // +0x04
    put_f32(data, radius);                      // +0x08
    put_u32(data, light);                       // +0x0c
    put_u32(data, sound1);                      // +0x10
    put_u32(data, flags);                       // +0x14
    put_f32(data, isRadius);                    // +0x18
    put_u32(data, impactDataSet);               // +0x1c
    put_u32(data, sound2);                      // +0x20
    put_f32(data, radiationLevel);              // +0x24
    put_f32(data, radiationDissipation);        // +0x28
    put_f32(data, radiationRadius);             // +0x2c
    put_u32(data, soundLevel);                  // +0x30
    return data;
}
} // namespace

TEST_CASE(decode_expl_reads_data_and_the_reference_links)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FakeExplosion"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "FULL", text("Boom"));
    put_tag(payload, "MODL", text("meshes\\effects\\boom.nif"));
    std::vector<std::uint8_t> eitm;
    put_u32(eitm, 0x01020304);
    put_tag(payload, "EITM", eitm);
    std::vector<std::uint8_t> eamt;
    put_u16(eamt, 5);
    put_tag(payload, "EAMT", eamt);
    std::vector<std::uint8_t> mnam;
    put_u32(mnam, 0x0a0b0c0d);
    put_tag(payload, "MNAM", mnam);
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));   // unknown tags are skipped
    put_tag(payload, "DATA", expl_data(1.5f, 25.0f, 300.0f, 0x11, 0x22, 0xa5, 150.0f, 0x33, 0x44, 0.5f, 3.0f,
                                       100.0f, 2));
    std::vector<std::uint8_t> inam;
    put_u32(inam, 0x55);
    put_tag(payload, "INAM", inam);

    const auto fields = decode_expl(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("FakeExplosion"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.max[2], 30);
    CHECK_EQ(fields.fullName, std::string("Boom"));
    CHECK_EQ(fields.model, std::string("meshes\\effects\\boom.nif"));

    CHECK_EQ(fields.enchantment, 0x01020304u);
    CHECK_EQ(fields.enchantmentAmount, 5u);
    CHECK_EQ(fields.imageSpaceModifier, 0x0a0b0c0du);

    CHECK_EQ(fields.force, 1.5f);
    CHECK_EQ(fields.damage, 25.0f);
    CHECK_EQ(fields.radius, 300.0f);
    CHECK_EQ(fields.light, 0x11u);
    CHECK_EQ(fields.sound1, 0x22u);
    CHECK_EQ(fields.flags, 0xa5u);
    CHECK_EQ(fields.isRadius, 150.0f);
    CHECK_EQ(fields.impactDataSet, 0x33u);
    CHECK_EQ(fields.sound2, 0x44u);
    CHECK_EQ(fields.radiationLevel, 0.5f);
    CHECK_EQ(fields.radiationDissipationTime, 3.0f);
    CHECK_EQ(fields.radiationRadius, 100.0f);
    CHECK_EQ(fields.soundLevel, 2u);

    CHECK_EQ(fields.placedImpactObject, 0x55u);
}

TEST_CASE(decode_expl_keeps_the_constructor_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyExplosion"));

    const auto fields = decode_expl(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EmptyExplosion"));
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK(fields.fullName.empty());

    CHECK_EQ(fields.enchantment, 0u);
    CHECK_EQ(fields.enchantmentAmount, 0u);
    CHECK_EQ(fields.imageSpaceModifier, 0u);

    CHECK_EQ(fields.force, 0.0f);
    CHECK_EQ(fields.damage, 0.0f);
    CHECK_EQ(fields.radius, 0.0f);
    CHECK_EQ(fields.light, 0u);
    CHECK_EQ(fields.sound1, 0u);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.isRadius, 0.0f);
    CHECK_EQ(fields.impactDataSet, 0u);
    CHECK_EQ(fields.sound2, 0u);
    CHECK_EQ(fields.radiationLevel, 0.0f);
    CHECK_EQ(fields.radiationDissipationTime, 0.0f);
    CHECK_EQ(fields.radiationRadius, 0.0f);
    // InitExplosionData (0x004faa20) zeroes every DATA field except the sound level, which it leaves at 1.
    CHECK_EQ(fields.soundLevel, 1u);

    CHECK_EQ(fields.placedImpactObject, 0u);
}

TEST_CASE(decode_expl_rejects_a_short_data_block)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ShortExplosion"));
    put_tag(payload, "DATA", std::vector<std::uint8_t>(BGSExplosion::kDataSize - 1, 0));

    const auto fields = decode_expl(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);
}

TEST_CASE(decode_expl_rejects_short_fixed_width_links)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ShortLink"));
    put_tag(payload, "EITM", std::vector<std::uint8_t>{0x01, 0x02});   // needs 4
    CHECK(!decode_expl(payload.data(), payload.size()).error.empty());

    std::vector<std::uint8_t> other;
    put_tag(other, "EDID", text("ShortLink"));
    put_tag(other, "INAM", std::vector<std::uint8_t>{0x01});           // needs 4
    CHECK(!decode_expl(other.data(), other.size()).error.empty());
}

TEST_CASE(decode_expl_does_not_read_modt_as_a_model_path)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODL", text("meshes\\keep.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x01));
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0x01});

    const auto fields = decode_expl(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\keep.nif"));
}

TEST_CASE(expl_constructs_through_the_factory)
{
    register_expl_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryExplosion"));
    put_tag(payload, "MODL", text("meshes\\effects\\factory.nif"));
    put_tag(payload, "DATA", expl_data(7.0f, 40.0f, 250.0f, 0x66, 0x77, 0x01, 125.0f, 0x88, 0x99, 1.0f, 2.0f,
                                       50.0f, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(81, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 81u);

    auto* expl = static_cast<BGSExplosion*>(form);
    CHECK_EQ(expl->editor_id(), std::string("FactoryExplosion"));
    CHECK_EQ(expl->model(), std::string("meshes\\effects\\factory.nif"));
    CHECK_EQ(expl->force(), 7.0f);
    CHECK_EQ(expl->damage(), 40.0f);
    CHECK_EQ(expl->radius(), 250.0f);
    CHECK_EQ(expl->light(), 0x66u);
    CHECK_EQ(expl->sound1(), 0x77u);
    CHECK_EQ(expl->flags(), 0x01u);
    CHECK_EQ(expl->is_radius(), 125.0f);
    CHECK_EQ(expl->impact_data_set(), 0x88u);
    CHECK_EQ(expl->sound2(), 0x99u);
    CHECK_EQ(expl->radiation_level(), 1.0f);
    CHECK_EQ(expl->sound_level(), 0u);
    form->~FormBase();
}

TEST_CASE(expl_factory_refuses_a_malformed_record)
{
    register_expl_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(81, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(!std::string(error).empty());
}
