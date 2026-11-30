#include "form_factory.hpp"
#include "tes_voice_type.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}
} // namespace

TEST_CASE(decode_voice_type_reads_dnam_byte)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", {'V', 'o', 'i', 'c', 'e', 0});
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));
    put_tag(payload, "DNAM", {0x7f, 0xee});
    put_tag(payload, "ZZZZ", {0xaa});

    const auto fields = decode_voice_type(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data, 0x7fu);
}

TEST_CASE(voice_type_rejects_short_dnam_and_obnd)
{
    for (const auto* tag : {"DNAM", "OBND"})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, tag, {});
        CHECK(!decode_voice_type(payload.data(), payload.size()).error.empty());
    }
}

TEST_CASE(voice_type_factory_registers_type_93)
{
    register_voice_type_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", {0x31});
    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    auto* form = construct_form(BGSVoiceType::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 93u);
    CHECK_EQ(static_cast<BGSVoiceType*>(form)->data(), 0x31u);
    form->~FormBase();
}
