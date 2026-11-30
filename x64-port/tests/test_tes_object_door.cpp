#include "form_factory.hpp"
#include "tes_object_door.hpp"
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
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
}

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof bits);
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

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

// DODT: position X/Y/Z, rotation X/Y/Z, a flags byte, three padding bytes (28 in total).
std::vector<std::uint8_t> dodt(float posX, float posY, float posZ, float rotX, float rotY, float rotZ,
                               std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {posX, posY, posZ, rotX, rotY, rotZ})
        put_f32(data, value);
    data.push_back(flags);
    data.insert(data.end(), 3, 0);
    return data;
}
} // namespace

TEST_CASE(decode_door_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultDoor"));
    put_tag(payload, "OBND", obnd(-8, -9, -10, 8, 9, 10));
    put_tag(payload, "FULL", text("Vault 101 Door"));
    put_tag(payload, "MODL", text("doors\\vaultdoor.nif"));
    put_tag(payload, "FNAM", std::vector<std::uint8_t>{0x1a});   // automatic | teleport | sliding
    put_tag(payload, "TNAM", form_id(0x00001111));
    put_tag(payload, "DODT", dodt(1.5f, -2.25f, 3.0f, 0.5f, 90.0f, -45.0f, 0x03));
    put_tag(payload, "SCRI", form_id(0x00002222));
    put_tag(payload, "SNAM", form_id(0x00003333));
    put_tag(payload, "ANAM", form_id(0x00004444));
    put_tag(payload, "BNAM", form_id(0x00005555));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));   // unknown, skipped

    const auto fields = decode_door(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("VaultDoor"));
    CHECK_EQ(fields.fullName, std::string("Vault 101 Door"));
    CHECK_EQ(fields.model, std::string("doors\\vaultdoor.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -8);
    CHECK_EQ(fields.bounds.max[2], 10);
    CHECK_EQ(fields.flags, 0x1au);
    CHECK_EQ(fields.teleportDestination, 0x00001111u);
    CHECK_EQ(fields.teleportTargets.size(), 1u);
    CHECK(fields.destination.present);
    CHECK_EQ(fields.script, 0x00002222u);
    CHECK_EQ(fields.openSound, 0x00003333u);
    CHECK_EQ(fields.closeSound, 0x00004444u);
    CHECK_EQ(fields.loopingSound, 0x00005555u);
}

TEST_CASE(decode_door_reads_the_dodt_layout)
{
    // Position floats first, then rotation, then the flags byte at +24.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DODT", dodt(10.0f, 20.0f, 30.0f, 1.0f, 2.0f, 3.0f, 0x80));

    const auto fields = decode_door(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.destination.present);
    CHECK_EQ(fields.destination.position[0], 10.0f);
    CHECK_EQ(fields.destination.position[1], 20.0f);
    CHECK_EQ(fields.destination.position[2], 30.0f);
    CHECK_EQ(fields.destination.rotation[0], 1.0f);
    CHECK_EQ(fields.destination.rotation[1], 2.0f);
    CHECK_EQ(fields.destination.rotation[2], 3.0f);
    CHECK_EQ(fields.destination.flags, 0x80u);
}

TEST_CASE(decode_door_tolerates_missing_optional_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_door(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.fullName.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.teleportDestination, 0u);
    CHECK(fields.teleportTargets.empty());
    CHECK_EQ(fields.destination.present, false);
    CHECK_EQ(fields.destination.position[0], 0.0f);
    CHECK_EQ(fields.destination.rotation[2], 0.0f);
    CHECK_EQ(fields.destination.flags, 0u);
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.openSound, 0u);
    CHECK_EQ(fields.closeSound, 0u);
    CHECK_EQ(fields.loopingSound, 0u);
}

TEST_CASE(decode_door_keeps_every_tnam)
{
    // TNAM is repeatable: Load appends each one to m_kRandomTeleportTargets.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "TNAM", form_id(0x00000100));
    put_tag(payload, "TNAM", form_id(0x00000200));
    put_tag(payload, "TNAM", form_id(0x00000300));

    const auto fields = decode_door(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.teleportTargets.size(), 3u);
    CHECK_EQ(fields.teleportTargets[0], 0x00000100u);
    CHECK_EQ(fields.teleportTargets[1], 0x00000200u);
    CHECK_EQ(fields.teleportTargets[2], 0x00000300u);
    CHECK_EQ(fields.teleportDestination, 0x00000100u);
}

TEST_CASE(decode_door_ignores_model_data_and_destruction_tags)
{
    // MODT/MODD/MOSD/MODS are not strings and must not replace the MODL path; DEST/DSTD have no consumer yet.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MODT", std::vector<std::uint8_t>(48, 0x11));
    put_tag(payload, "MODD", std::vector<std::uint8_t>{0xff});
    put_tag(payload, "MOSD", std::vector<std::uint8_t>{0xff});
    put_tag(payload, "MODS", std::vector<std::uint8_t>{1, 0, 0, 0});
    put_tag(payload, "MODL", text("doors\\sliding.nif"));
    put_tag(payload, "DEST", std::vector<std::uint8_t>(8, 0x22));
    put_tag(payload, "DSTD", std::vector<std::uint8_t>(20, 0x33));

    const auto fields = decode_door(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("doors\\sliding.nif"));
}

TEST_CASE(decode_door_rejects_a_short_dodt)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DODT", std::vector<std::uint8_t>(27, 0));

    const auto fields = decode_door(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DODT") != std::string::npos);
}

TEST_CASE(decode_door_rejects_a_short_fnam)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "FNAM", std::vector<std::uint8_t>());

    const auto fields = decode_door(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("FNAM") != std::string::npos);
}

TEST_CASE(decode_door_rejects_a_short_tnam)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "TNAM", std::vector<std::uint8_t>{1, 2});

    const auto fields = decode_door(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("TNAM") != std::string::npos);
}

TEST_CASE(door_constructs_through_the_factory)
{
    register_door_form();
    register_door_form();   // a second registration is refused by the factory, not a crash

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryDoor"));
    put_tag(payload, "FULL", text("Steel Door"));
    put_tag(payload, "MODL", text("doors\\steel.nif"));
    put_tag(payload, "FNAM", std::vector<std::uint8_t>{0x08});   // teleport
    put_tag(payload, "TNAM", form_id(0x0000abcd));
    put_tag(payload, "DODT", dodt(4.0f, 5.0f, 6.0f, 0.0f, 0.0f, 45.0f, 0x01));
    put_tag(payload, "SCRI", form_id(0x0000a001));
    put_tag(payload, "SNAM", form_id(0x0000a002));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(28, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 28u);

    auto* door = static_cast<TESObjectDOOR*>(form);
    CHECK_EQ(door->editor_id(), std::string("FactoryDoor"));
    CHECK_EQ(door->full_name(), std::string("Steel Door"));
    CHECK_EQ(door->model(), std::string("doors\\steel.nif"));
    CHECK_EQ(door->flags(), 0x08u);
    CHECK(door->is_teleport_door());
    CHECK(!door->is_automatic_door());
    CHECK(!door->is_sliding_door());
    CHECK_EQ(door->teleport_destination(), 0x0000abcdu);
    CHECK_EQ(door->teleport_targets().size(), 1u);
    CHECK(door->destination().present);
    CHECK_EQ(door->destination().position[2], 6.0f);
    CHECK_EQ(door->destination().rotation[2], 45.0f);
    CHECK_EQ(door->destination().flags, 0x01u);
    CHECK_EQ(door->script(), 0x0000a001u);
    CHECK_EQ(door->open_sound(), 0x0000a002u);
    form->~FormBase();
}

TEST_CASE(door_factory_refuses_a_malformed_record)
{
    register_door_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DODT", std::vector<std::uint8_t>(20, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(28, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(std::string(error).find("rejected") != std::string::npos);
}
