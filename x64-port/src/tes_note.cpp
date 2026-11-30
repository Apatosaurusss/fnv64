#include "tes_note.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// TESTexture::ReadTextureData strips one leading backslash after reading the chunk (0x0048e3d0), and an empty chunk
// clears the name. Keeping the strip here makes a dumped ICON/MANX match the reference's stored path.
std::string read_texture_path(const std::uint8_t* data, std::size_t size)
{
    std::string path = read_c_string(data, size);
    if (!path.empty() && path.front() == '\\')
        path.erase(0, 1);
    return path;
}
} // namespace

BGSNote::BGSNote(NoteFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), noteType_(fields.noteType),
      flags_(fields.flags), text_(std::move(fields.text)), texture_(std::move(fields.texture)),
      model_(std::move(fields.model)), hasBeenRead_(fields.hasBeenRead)
{
    set_form_type(kFormType);
}

void BGSNote::reset() noexcept
{
    editorId_.clear();
    fullName_.clear();
    noteType_ = 0;
    flags_ = 0;
    text_.clear();
    texture_.clear();
    model_.clear();
    hasBeenRead_ = false;
}

void BGSNote::assign(const NoteFields& fields)
{
    editorId_ = fields.editorId;
    fullName_ = fields.fullName;
    noteType_ = fields.noteType;
    flags_ = fields.flags;
    text_ = fields.text;
    texture_ = fields.texture;
    model_ = fields.model;
    hasBeenRead_ = fields.hasBeenRead;
}

NoteFields decode_note(const std::uint8_t* payload, std::size_t size)
{
    NoteFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // DATA can follow the type-specific chunks it governs, so read the type byte before deciding what MANT and MANX
    // mean. Load calls GetChunkData(&type, 1) unconditionally, so an empty chunk cannot fill the type; a record with
    // several DATA chunks keeps the last one, like the reference's repeated SetNoteType calls.
    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        if (tag != "DATA")
            continue;
        const auto* data = payload + field.payloadOffset;
        if (field.payloadSize < 1)
        {
            result.error = "NOTE DATA is shorter than 1 byte";
            return result;
        }
        result.noteType = data[0];
        // The FNV writer only emits the type byte; a trailing flags byte is kept when another producer supplies it.
        result.flags = 0;
        if (field.payloadSize >= 2)
            result.flags = data[1];
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Already read above.
        }
        else if (tag == "MANT")
        {
            // TESDescription::ReadDescriptionFromFile stores the chunk offset, so the text itself is the payload. Only
            // NT_TEXT stores text here; for NT_VOICE the same tag is a TESTopic FormID and is not a string.
            if (result.noteType == 1)
                result.text = read_c_string(data, field.payloadSize);
        }
        else if (tag == "TNAM" || tag == "DESC")
        {
            // Later-game text names. DESC is not a reference NOTE case; TNAM is not an FNV NOTE tag either.
            result.text = read_c_string(data, field.payloadSize);
        }
        else if (tag == "ICON")
        {
            // TESTexture::ReadTextureData (0x0048e3d0) on the note icon; for NT_IMAGE this is also the note image.
            result.texture = read_texture_path(data, field.payloadSize);
        }
        else if (tag == "MANX")
        {
            // GetNoteImage()->AssignTextureName, only when the note type is NT_IMAGE.
            if (result.noteType == 2)
                result.texture = read_texture_path(data, field.payloadSize);
        }
        else if (tag == "MODL")
        {
            // MODL is the .nif path. MODT is the model's texture list and is skipped rather than read as a string.
            result.model = read_c_string(data, field.payloadSize);
        }
        // OBND, MODT/MODD/MOSD/MODS, MANY/MANZ, MANO, MANS and every other tag are ignored by this data class; the
        // reference switch handles some of them in other components, which are not part of NoteFields.
    }
    return result;
}

FormBase* construct_note_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_note(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) BGSNote(std::move(fields));
}

void register_note_form()
{
    register_form_constructor(49, sizeof(BGSNote), &construct_note_record);
}
