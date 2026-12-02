#include "tes_note.hpp"

#include <algorithm>
#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_flags.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"
#include "tes_object_creature.hpp"
#include "tes_object_npc.hpp"
#include "tes_quest.hpp"
#include "tes_sound.hpp"
#include "tes_topic.hpp"

namespace
{
std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::int16_t read_s16(const std::uint8_t* data) noexcept
{
    return static_cast<std::int16_t>(read_u16(data));
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < sizeof(FormId))
    {
        error = std::string("NOTE ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}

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
    : editorId_(std::move(fields.editorId)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      noteType_(fields.noteType),
      flags_(fields.flags), text_(std::move(fields.text)), texture_(std::move(fields.texture)),
      model_(std::move(fields.model)), pickupSound_(fields.pickupSound), putdownSound_(fields.putdownSound),
      ownerQuests_(std::move(fields.ownerQuests)), noteSound_(fields.noteSound), noteTopic_(fields.noteTopic),
      noteSpeaker_(fields.noteSpeaker), hasBeenRead_(fields.hasBeenRead)
{
    set_form_type(kFormType);
}

void BGSNote::reset() noexcept
{
    editorId_.clear();
    bounds_ = {};
    fullName_.clear();
    noteType_ = 0;
    flags_ = 0;
    text_.clear();
    texture_.clear();
    model_.clear();
    pickupSound_ = 0;
    putdownSound_ = 0;
    ownerQuests_.clear();
    noteSound_ = 0;
    noteTopic_ = 0;
    noteSpeaker_ = 0;
    hasBeenRead_ = false;
}

void BGSNote::assign(const NoteFields& fields)
{
    editorId_ = fields.editorId;
    bounds_ = fields.bounds;
    fullName_ = fields.fullName;
    noteType_ = fields.noteType;
    flags_ = fields.flags;
    text_ = fields.text;
    texture_ = fields.texture;
    model_ = fields.model;
    pickupSound_ = fields.pickupSound;
    putdownSound_ = fields.putdownSound;
    ownerQuests_ = fields.ownerQuests;
    noteSound_ = fields.noteSound;
    noteTopic_ = fields.noteTopic;
    noteSpeaker_ = fields.noteSpeaker;
    hasBeenRead_ = fields.hasBeenRead;
}

BGSNote::ReferenceResolution BGSNote::resolve_references(FormRegistry& registry)
{
    ReferenceResolution result;
    if (form_flags::has(form_flags(), form_flags::Flag::Initialized))
    {
        result.alreadyInitialized = true;
        return result;
    }
    if (const auto handle = registry.handle_of(form_id()); handle && registry.get(*handle) != this)
    {
        result.error = "NOTE FormID resolves to a different live object";
        return result;
    }

    const auto originalOwnerCount = ownerQuests_.size();
    ownerQuests_.erase(std::remove_if(ownerQuests_.begin(), ownerQuests_.end(), [&registry](FormId id) {
                           return registry.find_as<TESQuest>(id) == nullptr;
                       }),
                       ownerQuests_.end());
    result.missingOwnerQuests = originalOwnerCount - ownerQuests_.size();

    if (pickupSound_ != 0 && registry.find_as<TESSound>(pickupSound_) == nullptr)
    {
        pickupSound_ = 0;
        result.missingPickupSound = true;
    }
    if (putdownSound_ != 0 && registry.find_as<TESSound>(putdownSound_) == nullptr)
    {
        putdownSound_ = 0;
        result.missingPutdownSound = true;
    }
    if (noteType_ == 0 && noteSound_ != 0 && registry.find_as<TESSound>(noteSound_) == nullptr)
    {
        noteSound_ = 0;
        result.missingNoteSound = true;
    }
    if (noteType_ == 3 && noteTopic_ != 0 && registry.find_as<TESTopic>(noteTopic_) == nullptr)
    {
        noteTopic_ = 0;
        result.missingTopic = true;
    }
    if (noteType_ == 3 && noteSpeaker_ != 0)
    {
        const auto* speaker = registry.find(noteSpeaker_);
        if (!speaker || (speaker->form_type() != TESNPC::kFormType && speaker->form_type() != TESCreature::kFormType))
        {
            noteSpeaker_ = 0;
            result.missingSpeaker = true;
        }
    }

    const auto initializedFlags = form_flags::with(form_flags(), form_flags::Flag::Initialized);
    if (const auto handle = registry.handle_of(form_id()))
    {
        if (!registry.set_flags(*handle, initializedFlags))
        {
            result.error = "NOTE initialization flag could not be synchronized with the registry";
            return result;
        }
    }
    else
        set_form_flags(initializedFlags);
    return result;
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
        else if (tag == "OBND")
        {
            if (field.payloadSize < 12)
            {
                result.error = "NOTE OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "FULL")
        {
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // Already read above.
        }
        else if (tag == "MANY")
        {
            if (!read_form_id(data, field.payloadSize, result.pickupSound, "MANY", result.error))
                return result;
        }
        else if (tag == "MANZ")
        {
            if (!read_form_id(data, field.payloadSize, result.putdownSound, "MANZ", result.error))
                return result;
        }
        else if (tag == "MANO")
        {
            FormId owner = 0;
            if (!read_form_id(data, field.payloadSize, owner, "MANO", result.error))
                return result;
            result.ownerQuests.insert(result.ownerQuests.begin(), owner);
        }
        else if (tag == "MANT")
        {
            if (result.noteType == 1)
                result.text = read_c_string(data, field.payloadSize);
            else if (result.noteType == 3 &&
                     !read_form_id(data, field.payloadSize, result.noteTopic, "MANT", result.error))
                return result;
        }
        else if (tag == "MANS")
        {
            if (result.noteType == 0 && !read_form_id(data, field.payloadSize, result.noteSound, "MANS", result.error))
                return result;
            if (result.noteType == 3 &&
                !read_form_id(data, field.payloadSize, result.noteSpeaker, "MANS", result.error))
                return result;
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
        // MODT/MODD/MOSD/MODS and every unrecognized tag are ignored because the reference switch has no default case.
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
