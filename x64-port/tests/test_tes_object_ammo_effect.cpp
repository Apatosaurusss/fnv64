#include "form_factory.hpp"
#include "form_registry.hpp"
#include "tes_object_ammo.hpp"
#include "tes_object_ammo_effect.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <utility>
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

FormBase* make_ammo_effect(void* memory, void*)
{
    return new (memory) TESAmmoEffect;
}

struct OtherForm : FormBase
{
    static constexpr std::uint8_t kFormType = 6;
    OtherForm() { set_form_type(kFormType); }
};

FormBase* make_other_form(void* memory, void*)
{
    return new (memory) OtherForm;
}
} // namespace

TEST_CASE(decode_ammo_effect_reads_the_twelve_byte_data_record)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("AmmoEffectDamage"));
    put_tag(payload, "FULL", text("Damage"));
    put_tag(payload, "DATA", {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c});

    const auto fields = decode_ammo_effect(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("AmmoEffectDamage"));
    CHECK_EQ(fields.fullName, std::string("Damage"));
    CHECK_EQ(fields.data[0], 0x01u);
    CHECK_EQ(fields.data[11], 0x0cu);
}

TEST_CASE(decode_ammo_effect_defaults_optional_fields_and_skips_unknown_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", {1, 2, 3});
    const auto fields = decode_ammo_effect(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.data[0], 0u);
    CHECK(!fields.bounds.present);
}

TEST_CASE(decode_ammo_effect_rejects_short_obnd_and_data)
{
    for (const auto* tag : {"OBND", "DATA"})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, tag, {});
        CHECK(!decode_ammo_effect(payload.data(), payload.size()).error.empty());
    }
}

TEST_CASE(ammo_effect_constructs_through_the_factory_as_AMEF)
{
    register_ammo_effect_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>(12, 0x5a));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    auto* form = construct_form(TESAmmoEffect::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 114u);
    auto* effect = static_cast<TESAmmoEffect*>(form);
    CHECK_EQ(effect->data()[0], 0x5au);
    CHECK_EQ(effect->data()[11], 0x5au);
    form->~FormBase();
}

TEST_CASE(ammo_resolves_effect_ids_to_checked_x64_objects_and_preserves_missing_slots)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId firstId = 0x01000123u;
    constexpr FormId wrongTypeId = 0x01000124u;
    const auto firstHandle = registry.create(firstId, TESAmmoEffect::kFormType, 0, sizeof(TESAmmoEffect),
                                             &make_ammo_effect, nullptr);
    const auto wrongHandle = registry.create(wrongTypeId, OtherForm::kFormType, 0, sizeof(OtherForm),
                                             &make_other_form, nullptr);
    CHECK(firstHandle != kInvalidHandle);
    CHECK(wrongHandle != kInvalidHandle);

    AmmoFields fields;
    fields.effects = {firstId, 0x01000125u, wrongTypeId};
    TESAmmo ammo(std::move(fields));
    const auto resolved = resolve_ammo_effects(ammo, registry);
    CHECK_EQ(resolved.size(), 3u);
    CHECK_EQ(resolved[0], static_cast<TESAmmoEffect*>(registry.get(firstHandle)));
    CHECK(resolved[1] == nullptr);
    CHECK(resolved[2] == nullptr);
}
