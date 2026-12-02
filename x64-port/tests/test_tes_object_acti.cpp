#include "form_factory.hpp"
#include "form_registry.hpp"
#include "tes_grass.hpp"
#include "tes_object_acti.hpp"
#include "tes_script_form.hpp"
#include "tes_sound.hpp"
#include "tes_water_form.hpp"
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
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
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

FormBase* make_test_sound(void* memory, void*) { return new (memory) TESSound(); }
FormBase* make_test_grass(void* memory, void*) { return new (memory) TESGrass(); }
FormBase* make_test_script(void* memory, void*) { return new (memory) Script(); }
FormBase* make_test_water(void* memory, void*) { return new (memory) TESWaterForm(); }
} // namespace

TEST_CASE(decode_acti_reads_the_reference_tags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyActivator"));
    put_tag(payload, "MODL", text("activator\\lever.nif"));
    put_tag(payload, "FULL", text("Lever"));
    put_tag(payload, "SCRI", form_id(0x00012345));
    put_tag(payload, "SNAM", form_id(0x00012346));
    put_tag(payload, "VNAM", form_id(0x00012347));
    put_tag(payload, "INAM", form_id(0x00012348));
    put_tag(payload, "WNAM", form_id(0x00012349));
    put_tag(payload, "RNAM", form_id(0x0001234a));
    put_tag(payload, "XATO", text("Pull"));

    const auto fields = decode_acti(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyActivator"));
    CHECK_EQ(fields.model, std::string("activator\\lever.nif"));
    CHECK_EQ(fields.fullName, std::string("Lever"));
    CHECK_EQ(fields.script, 0x00012345u);
    CHECK_EQ(fields.loopingSound, 0x00012346u);
    CHECK_EQ(fields.activateSound, 0x00012347u);
    CHECK_EQ(fields.radioTemplate, 0x00012348u);
    CHECK_EQ(fields.waterForm, 0x00012349u);
    CHECK_EQ(fields.radioStation, 0x0001234au);
    CHECK_EQ(fields.activationPrompt, std::string("Pull"));
    CHECK_EQ(fields.bounds.present, false);
}

TEST_CASE(decode_acti_defaults_when_optional_tags_are_missing)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_acti(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.script, 0u);
    CHECK_EQ(fields.activationPrompt, std::string());
}

TEST_CASE(decode_acti_rejects_a_short_fixed_size_chunk)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SCRI", std::vector<std::uint8_t>{1, 2});

    const auto fields = decode_acti(payload.data(), payload.size());
    CHECK(!fields.error.empty());
}

TEST_CASE(acti_constructs_through_the_factory)
{
    register_builtin_forms();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Lever"));
    put_tag(payload, "MODL", text("activator\\lever.nif"));
    put_tag(payload, "SCRI", form_id(0x00012345));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(21, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 21u);

    auto* acti = static_cast<TESObjectACTI*>(form);
    CHECK_EQ(acti->model(), std::string("activator\\lever.nif"));
    CHECK_EQ(acti->script(), 0x00012345u);
    form->~FormBase();
}

TEST_CASE(acti_sound_and_water_references_resolve_without_pointer_storage)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId soundId = 0x01000100u;
    constexpr FormId waterId = 0x01000200u;
    constexpr FormId wrongTypeId = 0x01000300u;
    constexpr FormId scriptId = 0x01000400u;
    const auto soundHandle = registry.create(soundId, TESSound::kFormType, 0, sizeof(TESSound), &make_test_sound, nullptr);
    const auto waterHandle = registry.create(waterId, TESWaterForm::kFormType, 0, sizeof(TESWaterForm), &make_test_water,
                                               nullptr);
    const auto wrongTypeHandle = registry.create(wrongTypeId, TESGrass::kFormType, 0, sizeof(TESGrass), &make_test_grass,
                                                   nullptr);
    const auto scriptHandle = registry.create(scriptId, Script::kFormType, 0, sizeof(Script), &make_test_script, nullptr);
    CHECK(soundHandle != kInvalidHandle);
    CHECK(waterHandle != kInvalidHandle);
    CHECK(wrongTypeHandle != kInvalidHandle);
    CHECK(scriptHandle != kInvalidHandle);

    ActiFields fields;
    fields.script = scriptId;
    fields.loopingSound = soundId;
    fields.activateSound = wrongTypeId;
    fields.radioTemplate = 0x0100deadu;
    fields.waterForm = waterId;
    TESObjectACTI acti(std::move(fields));
    const auto result = acti.resolve_sound_and_water_references(registry);
    CHECK(!result.missingScript);
    CHECK_EQ(result.missingSounds, 2u);
    CHECK_EQ(result.missingWaterForms, 0u);
    CHECK_EQ(acti.looping_sound(), soundId);
    CHECK_EQ(acti.script(), scriptId);
    CHECK_EQ(acti.activate_sound(), 0u);
    CHECK_EQ(acti.radio_template(), 0u);
    CHECK_EQ(acti.water_form(), waterId);

    ActiFields invalidScriptFields;
    invalidScriptFields.script = wrongTypeId;
    TESObjectACTI invalidScript(std::move(invalidScriptFields));
    const auto invalidScriptResult = invalidScript.resolve_sound_and_water_references(registry);
    CHECK(invalidScriptResult.missingScript);
    CHECK_EQ(invalidScript.script(), 0u);

    CHECK(registry.destroy(wrongTypeHandle));
    CHECK(registry.destroy(scriptHandle));
    CHECK(registry.destroy(waterHandle));
    CHECK(registry.destroy(soundHandle));
}
