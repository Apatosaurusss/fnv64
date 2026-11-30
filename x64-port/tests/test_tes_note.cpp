#include "form_factory.hpp"
#include "tes_note.hpp"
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

std::vector<std::uint8_t> data(std::uint8_t noteType, std::uint8_t flags)
{
    return std::vector<std::uint8_t>{noteType, flags};
}
} // namespace

TEST_CASE(decode_note_reads_type_flags_text_texture_and_model)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NoteText"));
    put_tag(payload, "FULL", text("A Note"));
    put_tag(payload, "DATA", data(1, 0x04));
    put_tag(payload, "MANT", text("The note body."));
    // TESTexture::ReadTextureData drops one leading backslash.
    put_tag(payload, "ICON", text("\\textures\\interface\\note.dds"));
    put_tag(payload, "MODL", text("meshes\\note.nif"));
    put_tag(payload, "ANAM", text("ignored"));

    const auto fields = decode_note(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("NoteText"));
    CHECK_EQ(fields.fullName, std::string("A Note"));
    CHECK_EQ(fields.noteType, 1u);
    CHECK_EQ(fields.flags, 0x04u);
    CHECK_EQ(fields.text, std::string("The note body."));
    CHECK_EQ(fields.texture, std::string("textures\\interface\\note.dds"));
    CHECK_EQ(fields.model, std::string("meshes\\note.nif"));
    // The read state comes from the save-game change flag, never from the plugin record.
    CHECK_EQ(fields.hasBeenRead, false);
}

// The FNV reader takes only the type byte. The port keeps a trailing flags byte when a record supplies one, and accepts
// a one-byte DATA chunk, which is what Load actually reads.
TEST_CASE(decode_note_keeps_the_optional_data_flags_byte)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{2});
    put_tag(payload, "MANX", text("textures\\interface\\image.dds"));
    put_tag(payload, "TNAM", text("text alias"));

    const auto fields = decode_note(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.noteType, 2u);
    CHECK_EQ(fields.flags, 0u);
    CHECK_EQ(fields.texture, std::string("textures\\interface\\image.dds"));
    CHECK_EQ(fields.text, std::string("text alias"));
}

// DESC is not a reference NOTE case, but it is accepted as a text alias for records written in the later-game naming.
TEST_CASE(decode_note_accepts_the_desc_text_alias)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", data(1, 0));
    put_tag(payload, "DESC", text("alias body"));

    const auto fields = decode_note(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.text, std::string("alias body"));
}

// A voice note's MANT is a TESTopic FormID, not text, and its MANX is outside the type-2 image case. The data class
// skips both rather than turning the four FormID bytes into a string.
TEST_CASE(decode_note_keeps_type_three_reference_chunks_out_of_the_text)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", data(3, 0));
    put_tag(payload, "MANT", std::vector<std::uint8_t>{0x78, 0x56, 0x34, 0x12});
    put_tag(payload, "MANX", text("textures\\interface\\image.dds"));

    const auto fields = decode_note(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.noteType, 3u);
    CHECK(fields.text.empty());
    CHECK(fields.texture.empty());
}

TEST_CASE(decode_note_leaves_reset_form_data_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(3, 0xaa));

    const auto fields = decode_note(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.fullName.empty());
    // ResetFormData sets cType = 0 (NT_SOUND) and no read state.
    CHECK_EQ(fields.noteType, 0u);
    CHECK_EQ(fields.flags, 0u);
    CHECK(fields.text.empty());
    CHECK(fields.texture.empty());
    CHECK(fields.model.empty());
    CHECK_EQ(fields.hasBeenRead, false);

    BGSNote note;
    CHECK_EQ(note.form_type(), 49u);
    CHECK_EQ(note.note_type(), 0u);
    CHECK_EQ(note.note_flags(), 0u);
    CHECK(note.editor_id().empty());
    CHECK(note.full_name().empty());
    CHECK(note.text().empty());
    CHECK(note.texture().empty());
    CHECK(note.model().empty());
    CHECK_EQ(note.has_been_read(), false);
    note.set_has_been_read(true);
    CHECK_EQ(note.has_been_read(), true);
}

TEST_CASE(decode_note_rejects_a_short_data_chunk)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", std::vector<std::uint8_t>{});
        const auto fields = decode_note(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        // A declared chunk whose payload is missing is a malformed subrecord walk, not a default.
        const std::uint8_t truncated[] = {'D', 'A', 'T', 'A', 0x04, 0x00, 0x01};
        const auto fields = decode_note(truncated, sizeof truncated);
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(note_constructs_through_the_factory)
{
    register_note_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("NoteText"));
    put_tag(payload, "FULL", text("A Note"));
    put_tag(payload, "DATA", data(1, 0x02));
    put_tag(payload, "MANT", text("The note body."));
    put_tag(payload, "ICON", text("textures\\interface\\note.dds"));
    put_tag(payload, "MODL", text("meshes\\note.nif"));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(49, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 49u);

    auto* note = static_cast<BGSNote*>(form);
    CHECK_EQ(note->editor_id(), std::string("NoteText"));
    CHECK_EQ(note->full_name(), std::string("A Note"));
    CHECK_EQ(note->note_type(), 1u);
    CHECK_EQ(note->note_flags(), 0x02u);
    CHECK_EQ(note->text(), std::string("The note body."));
    CHECK_EQ(note->texture(), std::string("textures\\interface\\note.dds"));
    CHECK_EQ(note->model(), std::string("meshes\\note.nif"));
    CHECK_EQ(note->has_been_read(), false);
    form->~FormBase();
}

TEST_CASE(note_factory_refuses_a_malformed_record)
{
    register_note_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(49, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}
