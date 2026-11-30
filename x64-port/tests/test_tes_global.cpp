#include "form_factory.hpp"
#include "tes_global.hpp"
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
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_float(std::vector<std::uint8_t>& out, float value)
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

std::vector<std::uint8_t> obnd()
{
    std::vector<std::uint8_t> bytes;
    for (const auto value : {-5, -6, -7, 11, 12, 13})
        put_u16(bytes, static_cast<std::uint16_t>(value));
    return bytes;
}
} // namespace

TEST_CASE(decode_global_reads_bounds_type_and_float_value)
{
    std::vector<std::uint8_t> payload;
    const char editorId[] = "fQuestVar";
    put_tag(payload, "EDID", std::vector<std::uint8_t>(editorId, editorId + sizeof(editorId)));
    put_tag(payload, "OBND", obnd());
    put_tag(payload, "FNAM", {'f'});
    std::vector<std::uint8_t> value;
    put_float(value, 12.5f);
    put_tag(payload, "FLTV", value);

    const auto fields = decode_global(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("fQuestVar"));
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[1], -6);
    CHECK_EQ(fields.bounds.max[2], 13);
    CHECK_EQ(fields.type, 'f');
    CHECK_EQ(fields.value, 12.5f);
}

TEST_CASE(decode_global_keeps_constructor_defaults_and_ignores_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", {1, 2, 3});
    const auto fields = decode_global(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.type, 's');
    CHECK_EQ(fields.value, 0.0f);
    CHECK(!fields.bounds.present);
}

TEST_CASE(decode_global_rejects_short_fixed_size_chunks)
{
    for (const auto* tag : {"OBND", "FNAM", "FLTV"})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, tag, {});
        CHECK(!decode_global(payload.data(), payload.size()).error.empty());
    }
}

TEST_CASE(global_constructs_through_factory_and_keeps_value_mutable)
{
    register_global_form();
    std::vector<std::uint8_t> payload;
    const char editorId[] = "fTestGlobal";
    put_tag(payload, "EDID", std::vector<std::uint8_t>(editorId, editorId + sizeof(editorId)));
    put_tag(payload, "FNAM", {'i'});
    std::vector<std::uint8_t> value;
    put_float(value, -3.25f);
    put_tag(payload, "FLTV", value);

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    auto* form = construct_form(TESGlobal::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 6u);
    auto* global = static_cast<TESGlobal*>(form);
    CHECK_EQ(global->editor_id(), std::string("fTestGlobal"));
    CHECK_EQ(global->type(), 'i');
    CHECK_EQ(global->value(), -3.25f);
    global->set_value(4.5f);
    CHECK_EQ(global->value(), 4.5f);
    form->~FormBase();
}
