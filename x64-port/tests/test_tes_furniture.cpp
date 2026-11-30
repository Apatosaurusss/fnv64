#include "form_factory.hpp"
#include "tes_furniture.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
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
} // namespace

TEST_CASE(decode_furniture_reuses_acti_fields_and_reads_mnam)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("ChairTest"));
    put_tag(payload, "FULL", text("Test Chair"));
    put_tag(payload, "MODL", text("furniture\\chair.nif"));
    std::vector<std::uint8_t> marker;
    put_u32(marker, 0x80000401u);
    put_tag(payload, "MNAM", marker);

    const auto fields = decode_furniture(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.activator.editorId, std::string("ChairTest"));
    CHECK_EQ(fields.activator.fullName, std::string("Test Chair"));
    CHECK_EQ(fields.activator.model, std::string("furniture\\chair.nif"));
    CHECK_EQ(fields.markerMask, 0x80000401u);
}

TEST_CASE(furniture_rejects_short_mnam)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "MNAM", {1, 2, 3});
    const auto fields = decode_furniture(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("MNAM") != std::string::npos);
}

TEST_CASE(furniture_factory_preserves_type_and_marker_semantics)
{
    register_furniture_form();
    std::vector<std::uint8_t> payload;
    std::vector<std::uint8_t> marker;
    put_u32(marker, 0xc0000401u);
    put_tag(payload, "MNAM", marker);

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    auto* form = construct_form(TESFurniture::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 39u);
    auto* furniture = static_cast<TESFurniture*>(form);
    CHECK(furniture->can_sit_on());
    CHECK(furniture->can_sleep_on());
    CHECK(furniture->is_marker_enabled(10));
    CHECK(!furniture->is_marker_enabled(32));
    CHECK_EQ(furniture->marker_mask(), 0xc0000401u);
    form->~FormBase();
}
