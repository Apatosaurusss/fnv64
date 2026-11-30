#include "form_factory.hpp"
#include "tes_object_cont.hpp"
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

std::vector<std::uint8_t> cnto(std::uint32_t formId, std::int32_t count)
{
    std::vector<std::uint8_t> data;
    put_u32(data, formId);
    put_u32(data, static_cast<std::uint32_t>(count));
    return data;
}

std::vector<std::uint8_t> coed(std::uint32_t owner, std::uint32_t rankFlags, float health)
{
    std::vector<std::uint8_t> data;
    put_u32(data, owner);
    put_u32(data, rankFlags);
    put_f32(data, health);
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

TEST_CASE(decode_cont_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyContainer"));
    put_tag(payload, "OBND", obnd(-4, -5, -6, 4, 5, 6));
    put_tag(payload, "FULL", text("Metal Locker"));
    put_tag(payload, "MODL", text("meshes\\clutter\\locker.nif"));
    std::vector<std::uint8_t> data;
    put_f32(data, 12.5f);
    put_tag(payload, "DATA", data);
    std::vector<std::uint8_t> scri{0x34, 0x12, 0x00, 0x01};
    put_tag(payload, "SCRI", scri);
    std::vector<std::uint8_t> snam{0x78, 0x56, 0x00, 0x02};
    put_tag(payload, "SNAM", snam);
    std::vector<std::uint8_t> qnam{0x11, 0x11, 0x00, 0x03};
    put_tag(payload, "QNAM", qnam);
    std::vector<std::uint8_t> rnam{0x22, 0x22, 0x00, 0x04};
    put_tag(payload, "RNAM", rnam);
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));   // unknown, skipped

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyContainer"));
    CHECK_EQ(fields.fullName, std::string("Metal Locker"));
    CHECK_EQ(fields.model, std::string("meshes\\clutter\\locker.nif"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -4);
    CHECK_EQ(fields.bounds.max[2], 6);
    CHECK_EQ(fields.weight, 12.5f);
    CHECK_EQ(fields.dataFlags, 0u);
    CHECK_EQ(fields.script, 0x01001234u);
    CHECK_EQ(fields.sound, 0x02005678u);
    CHECK_EQ(fields.impactDataSet, 0x03001111u);
    CHECK_EQ(fields.voiceType, 0x04002222u);
    CHECK(fields.items.empty());
}

TEST_CASE(decode_cont_keeps_cnto_order_and_counts)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Ordered"));
    put_tag(payload, "COCT", std::vector<std::uint8_t>{3, 0, 0, 0});   // ignored, as the reference has no case
    put_tag(payload, "CNTO", cnto(0x00000100u, 2));
    put_tag(payload, "CNTO", cnto(0x00000200u, -1));
    put_tag(payload, "CNTO", cnto(0x00000300u, 2147483647));

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.items.size(), 3u);
    CHECK_EQ(fields.items[0].formId, 0x00000100u);
    CHECK_EQ(fields.items[0].count, 2);
    CHECK_EQ(fields.items[1].formId, 0x00000200u);
    CHECK_EQ(fields.items[1].count, -1);
    CHECK_EQ(fields.items[2].formId, 0x00000300u);
    CHECK_EQ(fields.items[2].count, 2147483647);
    for (const auto& item : fields.items)
        CHECK(!item.extra);
}

TEST_CASE(decode_cont_attaches_coed_to_the_preceding_item)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CNTO", cnto(0x00000100u, 1));
    put_tag(payload, "COED", coed(0x0000abcd, 0x00000005u, 0.5f));
    put_tag(payload, "CNTO", cnto(0x00000200u, 3));

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.items.size(), 2u);
    CHECK(fields.items[0].extra.has_value());
    CHECK_EQ(fields.items[0].extra->owner, 0x0000abcdu);
    CHECK_EQ(fields.items[0].extra->rankFlags, 5u);
    CHECK_EQ(fields.items[0].extra->health, 0.5f);
    CHECK(!fields.items[1].extra);
}

TEST_CASE(decode_cont_ignores_a_coed_without_a_cnto)
{
    // The reference only loads the extra when DAT_011c9348 is set, which a CNTO does and consuming a COED clears.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "COED", coed(0x0000abcd, 0, 1.0f));

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.items.empty());
}

TEST_CASE(decode_cont_rejects_a_short_cnto)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CNTO", std::vector<std::uint8_t>(4, 0x11));

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("CNTO") != std::string::npos);
}

TEST_CASE(decode_cont_rejects_a_short_coed)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "CNTO", cnto(0x100, 1));
    put_tag(payload, "COED", std::vector<std::uint8_t>(8, 0));

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("COED") != std::string::npos);
}

TEST_CASE(decode_cont_tolerates_missing_optional_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("OnlyId"));

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("OnlyId"));
    CHECK(fields.fullName.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.bounds.present, false);
    CHECK_EQ(fields.weight, 0.0f);
    CHECK_EQ(fields.dataFlags, 0u);
    CHECK_EQ(fields.sound, 0u);
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.impactDataSet, 0u);
    CHECK_EQ(fields.voiceType, 0u);
    CHECK(fields.items.empty());
}

TEST_CASE(decode_cont_keeps_the_one_byte_data_flag)
{
    // 0x00516580 reads one byte into TESObjectCONTData at +0x98; ResetFormData (0x00516330) clears it.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{1});

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.dataFlags, 1u);
    CHECK_EQ(fields.weight, 0.0f);
}

TEST_CASE(decode_cont_reports_a_truncated_subrecord)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("X"));
    payload.push_back('M');
    payload.push_back('O');

    const auto fields = decode_cont(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(cont_constructs_through_the_factory)
{
    register_cont_form();
    register_cont_form();   // a second registration is refused by the factory, not a crash

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryContainer"));
    put_tag(payload, "FULL", text("Toolbox"));
    std::vector<std::uint8_t> data;
    put_f32(data, 3.5f);
    put_tag(payload, "DATA", data);
    put_tag(payload, "CNTO", cnto(0x00000100u, 4));
    put_tag(payload, "CNTO", cnto(0x00000200u, 1));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(27, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 27u);

    auto* container = static_cast<TESObjectCONT*>(form);
    CHECK_EQ(container->editor_id(), std::string("FactoryContainer"));
    CHECK_EQ(container->full_name(), std::string("Toolbox"));
    CHECK_EQ(container->weight(), 3.5f);
    CHECK_EQ(container->items().size(), 2u);
    CHECK_EQ(container->items()[0].formId, 0x00000100u);
    CHECK_EQ(container->items()[0].count, 4);
    CHECK_EQ(container->items()[1].formId, 0x00000200u);
    form->~FormBase();
}

TEST_CASE(cont_factory_refuses_a_malformed_record)
{
    register_cont_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "CNTO", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(27, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
    CHECK(std::string(error).find("rejected") != std::string::npos);
}
