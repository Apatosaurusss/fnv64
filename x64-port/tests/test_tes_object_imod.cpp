#include "form_factory.hpp"
#include "tes_object_imod.hpp"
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

std::vector<std::uint8_t> form_id(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

// DATA: TESValueForm's int32 followed by TESWeightForm's float.
std::vector<std::uint8_t> data_chunk(std::int32_t value, float weight)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(value));
    std::uint32_t bits = 0;
    std::memcpy(&bits, &weight, sizeof(bits));
    put_u32(data, bits);
    return data;
}
} // namespace

TEST_CASE(decode_imod_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyMod"));
    put_tag(payload, "OBND", obnd(-4, -5, -6, 8, 10, 12));
    put_tag(payload, "FULL", text("Silencer"));
    put_tag(payload, "MODL", text("weapons\\mods\\silencer.nif"));
    put_tag(payload, "ICON", text("interface\\icons\\silencer.dds"));
    put_tag(payload, "MICO", text("interface\\icons\\silencer_small.dds"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "DESC", text("Fits the 10mm pistol."));
    put_tag(payload, "YNAM", form_id(0x00012346));
    put_tag(payload, "ZNAM", form_id(0x00012347));
    put_tag(payload, "DATA", data_chunk(-250, 2.25f));

    const auto fields = decode_imod(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyMod"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -4);
    CHECK_EQ(fields.bounds.min[2], -6);
    CHECK_EQ(fields.bounds.max[0], 8);
    CHECK_EQ(fields.bounds.max[2], 12);
    CHECK_EQ(fields.fullName, std::string("Silencer"));
    CHECK_EQ(fields.model, std::string("weapons\\mods\\silencer.nif"));
    CHECK_EQ(fields.icon, std::string("interface\\icons\\silencer.dds"));
    CHECK_EQ(fields.messageIcon, std::string("interface\\icons\\silencer_small.dds"));
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.hasDescription, true);
    CHECK_EQ(fields.pickupSound, 0x00012346u);
    CHECK_EQ(fields.putdownSound, 0x00012347u);
    CHECK_EQ(fields.value, -250);
    CHECK_EQ(fields.weight, 2.25f);
}

TEST_CASE(decode_imod_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_imod(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.model.empty());
    CHECK(fields.fullName.empty());
    CHECK(fields.icon.empty());
    CHECK(fields.messageIcon.empty());
    CHECK(!fields.bounds.present);
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.hasDescription, false);
    CHECK_EQ(fields.pickupSound, 0u);
    CHECK_EQ(fields.putdownSound, 0u);
    CHECK_EQ(fields.value, 0);
    CHECK_EQ(fields.weight, 0.0f);
}

TEST_CASE(decode_imod_rejects_short_fixed_size_payloads)
{
    // DATA carries TESValueForm's dword and TESWeightForm's float; half of it must not read past the chunk.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{1, 0, 0, 0});

    auto fields = decode_imod(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("DATA") != std::string::npos);

    // OBND has the same 12-byte requirement as STAT.
    std::vector<std::uint8_t> shortBounds;
    put_tag(shortBounds, "OBND", std::vector<std::uint8_t>(8, 0));
    fields = decode_imod(shortBounds.data(), shortBounds.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("OBND") != std::string::npos);

    // The form-id chunks are fixed at four bytes by GetChunkData(&id).
    std::vector<std::uint8_t> shortFormId;
    put_tag(shortFormId, "SCRI", std::vector<std::uint8_t>{1, 2});
    fields = decode_imod(shortFormId.data(), shortFormId.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("SCRI") != std::string::npos);
}

TEST_CASE(decode_imod_ignores_unknown_tags_and_model_auxiliaries)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "MODL", text("meshes\\keep.nif"));
    put_tag(payload, "MODT", std::vector<std::uint8_t>(24, 0x5a));   // texture list entry, not a path
    put_tag(payload, "MODS", std::vector<std::uint8_t>{0, 0, 0, 0}); // swap count 0
    put_tag(payload, "DEST", std::vector<std::uint8_t>(8, 0x11));    // destruction component, not ported
    put_tag(payload, "DATA", data_chunk(7, 0.5f));

    const auto fields = decode_imod(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.model, std::string("meshes\\keep.nif"));
    CHECK_EQ(fields.value, 7);
    CHECK_EQ(fields.weight, 0.5f);
}

TEST_CASE(imod_constructs_through_the_factory)
{
    register_imod_form();

    // The reference's own sizeof assertion for type 103.
    const auto* entry = reference_form_type(103);
    CHECK(entry != nullptr);
    CHECK_EQ(entry->referenceSize, 0xb0u);

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ScopeMod"));
    put_tag(payload, "OBND", obnd(0, 0, 0, 2, 4, 6));
    put_tag(payload, "FULL", text("Scope"));
    put_tag(payload, "MODL", text("weapons\\mods\\scope.nif"));
    put_tag(payload, "ICON", text("interface\\icons\\scope.dds"));
    put_tag(payload, "MICO", text("interface\\icons\\scope_small.dds"));
    put_tag(payload, "SCRI", form_id(0x000abcde));
    put_tag(payload, "DESC", text("A scope."));
    put_tag(payload, "YNAM", form_id(0x00012345));
    put_tag(payload, "ZNAM", form_id(0x00012346));
    put_tag(payload, "DATA", data_chunk(12, 1.5f));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(103, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 103u);

    auto* imod = static_cast<TESObjectIMOD*>(form);
    CHECK_EQ(imod->editor_id(), std::string("ScopeMod"));
    CHECK(imod->bounds().present);
    CHECK_EQ(imod->bounds().max[2], 6);
    CHECK_EQ(imod->full_name(), std::string("Scope"));
    CHECK_EQ(imod->model(), std::string("weapons\\mods\\scope.nif"));
    CHECK_EQ(imod->icon(), std::string("interface\\icons\\scope.dds"));
    CHECK_EQ(imod->message_icon(), std::string("interface\\icons\\scope_small.dds"));
    CHECK_EQ(imod->script(), 0x000abcdeu);
    CHECK_EQ(imod->has_description(), true);
    CHECK_EQ(imod->pickup_sound(), 0x00012345u);
    CHECK_EQ(imod->putdown_sound(), 0x00012346u);
    CHECK_EQ(imod->value(), 12);
    CHECK_EQ(imod->weight(), 1.5f);

    // Registration is one per type.
    CHECK(!register_form_constructor(103, &construct_imod_record));
    form->~FormBase();
}

TEST_CASE(imod_factory_refuses_a_malformed_record)
{
    register_imod_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(103, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
