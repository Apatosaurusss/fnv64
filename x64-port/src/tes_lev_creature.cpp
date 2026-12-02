#include "tes_lev_creature.hpp"

#include <algorithm>
#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
// LVLO and COED are 12 bytes, LVLG 4 and LVLD/LVLF one. These are the widths the reference passes to GetChunkData.
constexpr std::size_t kLvloSize = 12;
constexpr std::size_t kLvloFormOffset = 4;
constexpr std::size_t kLvloCountOffset = 8;
constexpr std::size_t kCoedSize = 12;
constexpr std::size_t kCoedHealthOffset = 8;
constexpr std::size_t kGlobalSize = 4;
constexpr std::size_t kBoundSize = 12;

std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

float read_f32(const std::uint8_t* data) noexcept
{
    const std::uint32_t bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// TESFile::GetChunkData copies min(chunkSize, width) bytes into a dest the caller has already zeroed. Short chunks
// therefore zero-fill; oversized chunks are truncated to the fixed width.
template <std::size_t N>
void copy_fixed(std::uint8_t (&dest)[N], const std::uint8_t* data, std::uint32_t size) noexcept
{
    std::memset(dest, 0, N);
    const std::size_t available = std::min<std::size_t>(size, N);
    if (available != 0)
        std::memcpy(dest, data, available);
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}
} // namespace

TESLevCreature::TESLevCreature(LvlcFields fields)
    : editorId_(std::move(fields.editorId)), model_(std::move(fields.model)), bounds_(fields.bounds),
      listFlags_(fields.listFlags), chanceNone_(fields.chanceNone), chanceGlobal_(fields.chanceGlobal),
      entries_(std::move(fields.entries))
{
    set_form_type(kFormType);
}

LvlcFields decode_lvlc(const std::uint8_t* payload, std::size_t size)
{
    LvlcFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    // COED belongs to the LVLO before it. The reference keeps a last-entry pointer, attaches the extra and resets the
    // pointer to null, so a COED with no preceding entry (or a second COED) is dropped.
    std::size_t lastEntry = result.entries.size();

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
            std::uint8_t bytes[kBoundSize];
            copy_fixed(bytes, data, field.payloadSize);
            for (int axis = 0; axis < 3; ++axis)
            {
                result.bounds.min[axis] = static_cast<std::int16_t>(read_u16(bytes + axis * 2));
                result.bounds.max[axis] = static_cast<std::int16_t>(read_u16(bytes + 6 + axis * 2));
            }
            result.bounds.present = true;
        }
        else if (tag == "MODL")
        {
            // Only MODL is a path. MODT is a 24-byte-entry texture list, MODD/MOSD are one-byte model flags and MODS is
            // the count-prefixed texture-swap list (UnpackTextureSwapChunkData); reading any of those as a string would
            // overwrite the model.
            result.model = read_c_string(data, field.payloadSize);
        }
        else if (tag == "LVLF")
        {
            // cLLFlags, one byte. An empty chunk leaves the previous value, as GetChunkData writes nothing.
            if (field.payloadSize != 0)
                result.listFlags = data[0];
        }
        else if (tag == "LVLD")
        {
            // cChanceNone, one byte. An empty chunk leaves the initialization default.
            if (field.payloadSize != 0)
                result.chanceNone = data[0];
        }
        else if (tag == "LVLO")
        {
            // The reference memsets the 12-byte LEVELED_OBJECT_FILE and calls GetChunkData(&entry, 12); the padding
            // words at +0x02 and +0x0a stay zero and a short chunk zero-fills the tail.
            std::uint8_t bytes[kLvloSize];
            copy_fixed(bytes, data, field.payloadSize);
            LvlcEntry entry;
            entry.level = read_u16(bytes);
            entry.form = read_u32(bytes + kLvloFormOffset);
            entry.count = read_u16(bytes + kLvloCountOffset);
            result.entries.push_back(entry);
            lastEntry = result.entries.size() - 1;
        }
        else if (tag == "COED")
        {
            if (lastEntry < result.entries.size())
            {
                std::uint8_t bytes[kCoedSize];
                copy_fixed(bytes, data, field.payloadSize);
                LvlcEntryExtra extra;
                extra.form = read_u32(bytes);
                extra.rankOrGlobal = read_u32(bytes + 4);
                extra.health = read_f32(bytes + kCoedHealthOffset);
                result.entries[lastEntry].extra = extra;
                result.entries[lastEntry].hasExtra = true;
                lastEntry = result.entries.size(); // consumed; the next COED needs a new LVLO
            }
        }
        else if (tag == "LVLG")
        {
            // The reference zeroes its local FormID, reads the word and stores it as pChanceGlobal, so an empty chunk
            // clears the link.
            std::uint8_t bytes[kGlobalSize];
            copy_fixed(bytes, data, field.payloadSize);
            result.chanceGlobal = read_u32(bytes);
        }
        // MODT/MODD/MOSD/MODS are model data and the texture-swap list and have no consumer here. Everything else is
        // ignored because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_lvlc_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_lvlc(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESLevCreature(std::move(fields));
}

void register_lvlc_form()
{
    register_form_constructor(44, sizeof(TESLevCreature), &construct_lvlc_record);
}
