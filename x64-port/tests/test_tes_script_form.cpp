#include "form_factory.hpp"
#include "tes_script_form.hpp"
#include "test_support.hpp"

#include <cstddef>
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

// The 20-byte SCHR layout: unused, reference count, compiled size, variable count, type (u16), flags (u16).
std::vector<std::uint8_t> schr(std::uint32_t unused, std::uint32_t references, std::uint32_t compiledSize,
                               std::uint32_t variables, std::uint16_t type, std::uint16_t flags)
{
    std::vector<std::uint8_t> data;
    put_u32(data, unused);
    put_u32(data, references);
    put_u32(data, compiledSize);
    put_u32(data, variables);
    put_u16(data, type);
    put_u16(data, flags);
    return data;
}
} // namespace

TEST_CASE(decode_script_reads_schr_fields_and_flags)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VMyScript"));
    put_tag(payload, "SCHR", schr(0, 5, 156, 3, kScriptTypeQuest, kScriptFlagEnabled));

    const auto fields = decode_script(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("VMyScript"));
    CHECK_EQ(fields.header.unused, 0u);
    CHECK_EQ(fields.header.referenceCount, 5u);
    CHECK_EQ(fields.header.compiledSize, 156u);
    CHECK_EQ(fields.header.variableCount, 3u);
    CHECK_EQ(fields.header.type, 1u);
    CHECK_EQ(fields.header.flags, 1u);
    CHECK(fields.header.is_quest());
    CHECK(!fields.header.is_object());
    CHECK(!fields.header.is_effect());
    CHECK(fields.header.enabled());
}

TEST_CASE(decode_script_keeps_the_scda_blob_verbatim)
{
    const std::vector<std::uint8_t> bytecode{0x00, 0xff, 0x10, 0x00, 0x80, 0x00, 0x00, 0x02};
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SCHR", schr(0, 0, static_cast<std::uint32_t>(bytecode.size()), 0, kScriptTypeObject,
                                  kScriptFlagEnabled));
    put_tag(payload, "SCDA", bytecode);

    const auto fields = decode_script(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.bytecode.size(), bytecode.size());
    for (std::size_t i = 0; i < bytecode.size(); ++i)
        CHECK_EQ(fields.bytecode[i], bytecode[i]);
    CHECK_EQ(fields.header.compiledSize, static_cast<std::uint32_t>(bytecode.size()));
}

TEST_CASE(decode_script_preserves_scvr_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SCHR", schr(0, 0, 0, 3, kScriptTypeObject, 0));
    put_tag(payload, "SLSD", std::vector<std::uint8_t>(24, 0));
    put_tag(payload, "SCVR", text("iCount"));
    put_tag(payload, "SLSD", std::vector<std::uint8_t>(24, 0));
    put_tag(payload, "SCVR", text("rBox01"));
    put_tag(payload, "SLSD", std::vector<std::uint8_t>(24, 0));
    put_tag(payload, "SCVR", text("fRange"));

    const auto fields = decode_script(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.variables.size(), 3u);
    CHECK_EQ(fields.variables[0], std::string("iCount"));
    CHECK_EQ(fields.variables[1], std::string("rBox01"));
    CHECK_EQ(fields.variables[2], std::string("fRange"));
}

TEST_CASE(decode_script_defaults_are_an_uncompiled_object_script)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Empty"));

    const auto fields = decode_script(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Empty"));
    CHECK_EQ(fields.header.unused, 0u);
    CHECK_EQ(fields.header.referenceCount, 0u);
    CHECK_EQ(fields.header.compiledSize, 0u);
    CHECK_EQ(fields.header.variableCount, 0u);
    CHECK_EQ(fields.header.type, 0u);
    CHECK_EQ(fields.header.flags, 0u);
    CHECK(fields.header.is_object());
    CHECK(!fields.header.enabled());
    CHECK(fields.bytecode.empty());
    CHECK(fields.variables.empty());

    const Script script;
    CHECK_EQ(script.form_type(), 17u);
    CHECK_EQ(script.script_type(), 0u);
    CHECK_EQ(script.script_flags(), 0u);
    CHECK(!script.is_compiled());
    CHECK(script.bytecode().empty());
    CHECK(script.variables().empty());
}

TEST_CASE(decode_script_rejects_a_short_schr)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SCHR", std::vector<std::uint8_t>(19, 0));

    const auto fields = decode_script(payload.data(), payload.size());
    CHECK(!fields.error.empty());
    CHECK(fields.error.find("SCHR") != std::string::npos);
}

TEST_CASE(decode_script_reads_the_first_20_bytes_of_a_long_schr)
{
    // GetChunkData(&m_header, 0) copies exactly sizeof(ScriptHeaderData); a wider chunk leaves its tail unread.
    auto wide = schr(0, 7, 21, 2, kScriptTypeEffect, kScriptFlagEnabled);
    wide.push_back(0xaa);
    wide.push_back(0xbb);
    wide.push_back(0xcc);
    wide.push_back(0xdd);
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SCHR", wide);

    const auto fields = decode_script(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.header.referenceCount, 7u);
    CHECK_EQ(fields.header.compiledSize, 21u);
    CHECK_EQ(fields.header.variableCount, 2u);
    CHECK_EQ(fields.header.type, 0x100u);
    CHECK(fields.header.is_effect());
    CHECK(fields.header.enabled());
}

TEST_CASE(decode_script_ignores_unknown_tags_and_reads_past_them)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(7, 0xaa));
    put_tag(payload, "SCHR", schr(0, 2, 4, 0, kScriptTypeObject, kScriptFlagEnabled));
    put_tag(payload, "SCDA", std::vector<std::uint8_t>{0x11, 0x22, 0x33, 0x44});

    const auto fields = decode_script(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.header.referenceCount, 2u);
    CHECK_EQ(fields.bytecode.size(), 4u);
    CHECK_EQ(fields.bytecode[3], 0x44u);
}

TEST_CASE(script_constructs_through_the_factory)
{
    register_script_form();

    const std::vector<std::uint8_t> bytecode{0x1d, 0x00, 0x00, 0x00, 0x10, 0x00, 0x08, 0x00};
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VFactoryScript"));
    put_tag(payload, "SCHR", schr(0, 4, static_cast<std::uint32_t>(bytecode.size()), 1, kScriptTypeQuest,
                                  kScriptFlagEnabled));
    put_tag(payload, "SCDA", bytecode);
    put_tag(payload, "SLSD", std::vector<std::uint8_t>(24, 0));
    put_tag(payload, "SCVR", text("iStage"));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(17, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 17u);

    auto* script = static_cast<Script*>(form);
    CHECK_EQ(script->editor_id(), std::string("VFactoryScript"));
    CHECK_EQ(script->script_type(), 1u);
    CHECK(script->is_quest());
    CHECK(script->enabled());
    CHECK(script->is_compiled());
    CHECK_EQ(script->header().referenceCount, 4u);
    CHECK_EQ(script->bytecode().size(), bytecode.size());
    CHECK_EQ(script->bytecode()[1], 0x00u);
    CHECK_EQ(script->variables().size(), 1u);
    CHECK_EQ(script->variables()[0], std::string("iStage"));
    script->~Script();
}

TEST_CASE(script_factory_refuses_a_malformed_record)
{
    register_script_form();
    std::vector<std::uint8_t> payload;
    put_tag(payload, "SCHR", std::vector<std::uint8_t>(4, 0));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    CHECK(construct_form(17, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
