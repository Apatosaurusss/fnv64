#include "tes_object_anio.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "form_registry.hpp"
#include "plugin_header.hpp"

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

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// LoadForm reads the idle animation through GetChunkData(&formID), which requires a whole word; a shorter chunk is
// malformed.
bool read_form_id(const std::uint8_t* data, std::size_t size, FormId& out, const char* tag, std::string& error)
{
    if (size < 4)
    {
        error = std::string("ANIO ") + tag + " is shorter than 4 bytes";
        return false;
    }
    out = read_u32(data);
    return true;
}
} // namespace

TESObjectANIO::TESObjectANIO(AnioFields fields)
    : model_(std::move(fields.model)), bounds_(fields.bounds), fullName_(std::move(fields.fullName)),
      idleAnim_(fields.idleAnim)
{
    set_form_type(kFormType);
}

AnioReferenceResolution TESObjectANIO::resolve_idle_anim_reference(const FormRegistry& registry)
{
    AnioReferenceResolution result;
    if (idleAnim_ != 0 && registry.find_as<TESObjectANIO>(idleAnim_) == nullptr)
    {
        idleAnim_ = 0;
        result.missingIdleAnimation = true;
    }
    return result;
}

AnioFields decode_anio(const std::uint8_t* payload, std::size_t size)
{
    AnioFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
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
            // readOBNDSubRecord reads 12 bytes unconditionally; a shorter chunk is a malformed record, not a default.
            if (field.payloadSize < 12)
            {
                result.error = "ANIO OBND is shorter than 12 bytes";
                return result;
            }
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = read_s16(data + axis * 2);
                result.bounds.max[axis] = read_s16(data + 6 + axis * 2);
            }
            result.bounds.present = true;
        }
        else if (tag == "MODL")
        {
            // MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is the count-prefixed
            // texture-swap list (TESModel::LoadModelData); LoadModelData is called for all four, but only MODL is a path,
            // so the others are consumed and ignored. Reading any of them as a string would overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "FULL")
        {
            // The retail switch has no FULL case and TESObjectANIO has no TESFullName base, so the engine ignores the
            // tag; the port keeps the string on the record contract, and records without it keep the empty default.
            result.fullName = read_c_string(data, field.payloadSize);
        }
        else if (tag == "DATA")
        {
            // pIdleAnim at +0x38, stored as a FormID until InitItem (0x00511a90) remaps and resolves it.
            if (!read_form_id(data, field.payloadSize, result.idleAnim, "DATA", result.error))
                return result;
        }
        // MODS is a count-prefixed texture-swap list and MODT/MODD/MOSD are model data; everything else is ignored
        // because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_anio_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_anio(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESObjectANIO(std::move(fields));
}

void register_anio_form()
{
    register_form_constructor(77, sizeof(TESObjectANIO), &construct_anio_record);
}
