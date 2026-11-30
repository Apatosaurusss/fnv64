#include "form_factory.hpp"
#include "tes_object_key.hpp"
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

TEST_CASE(key_uses_misc_record_fields_but_retains_keym_type)
{
    register_key_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultKey"));
    put_tag(payload, "FULL", text("Vault Key"));
    put_tag(payload, "MODL", text("items\\vaultkey.nif"));
    put_tag(payload, "DATA", {0x2a, 0, 0, 0, 0, 0, 0x80, 0x3f}); // value 42, weight 1.0

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(TESKey::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 46u);
    CHECK_EQ(port_form_size(TESKey::kFormType), sizeof(TESKey));
    auto* key = static_cast<TESKey*>(form);
    CHECK_EQ(key->editor_id(), std::string("VaultKey"));
    CHECK_EQ(key->full_name(), std::string("Vault Key"));
    CHECK_EQ(key->model(), std::string("items\\vaultkey.nif"));
    CHECK_EQ(key->value(), 42);
    CHECK_EQ(key->weight(), 1.0f);
    form->~FormBase();
}

TEST_CASE(key_factory_rejects_malformed_shared_misc_data)
{
    register_key_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", {0x01});
    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(TESKey::kFormType, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
