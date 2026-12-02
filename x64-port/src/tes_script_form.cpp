#include "tes_script_form.hpp"

#include <cstring>
#include <new>
#include <string>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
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

bool require_size(ScriptFields& result, const char* tag, std::size_t size, std::size_t minimum)
{
    if (size < minimum)
    {
        result.error = std::string("SCPT ") + tag + " is shorter than " + std::to_string(minimum) + " bytes";
        return false;
    }
    return true;
}
} // namespace

Script::Script(ScriptFields fields)
    : editorId_(std::move(fields.editorId)), header_(fields.header), bytecode_(std::move(fields.bytecode)),
      variables_(std::move(fields.variables))
{
    set_form_type(kFormType);
}

ScriptFields decode_script(const std::uint8_t* payload, std::size_t size)
{
    ScriptFields result;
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
        else if (tag == "SCHR")
        {
            // GetChunkData(&m_header, 0) copies sizeof(ScriptHeaderData); a shorter chunk is malformed and a longer one
            // leaves its tail unread. Offsets are the on-disk 20-byte layout documented in the header.
            if (!require_size(result, "SCHR", field.payloadSize, sizeof(ScriptHeader)))
                return result;
            result.header.unused = read_u32(data + 0x00);
            result.header.referenceCount = read_u32(data + 0x04);
            result.header.compiledSize = read_u32(data + 0x08);
            result.header.variableCount = read_u32(data + 0x0C);
            result.header.type = read_u16(data + 0x10);
            result.header.flags = read_u16(data + 0x12);
        }
        else if (tag == "SCDA")
        {
            // SetCompileData allocates compiledSize bytes and copies the chunk; keeping the chunk verbatim preserves
            // an uncompiled (zero-length) script and any trailing bytes the header does not count.
            result.bytecode.assign(data, data + field.payloadSize);
        }
        else if (tag == "SCVR")
        {
            // The reference attaches SCVR to the ScriptVariableInfo started by the preceding SLSD. SLSD's index and
            // flags are not read by this port, so names are kept in file order; every FNV SCVR chunk is a
            // NUL-terminated name (all 7,837 in FalloutNV.esm), never a bare 4-byte index.
            result.variables.push_back(read_c_string(data, field.payloadSize));
        }
        // SLSD, SCRO, SCRV, SCTX, SCHD, RNAM, OBND and every other tag are skipped. SLSD's data belongs to the
        // variable-entry record that this data class does not model, and the reference switch has no default case.
    }
    return result;
}

FormBase* construct_script_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_script(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) Script(std::move(fields));
}

void register_script_form()
{
    register_form_constructor(17, sizeof(Script), &construct_script_record);
}
