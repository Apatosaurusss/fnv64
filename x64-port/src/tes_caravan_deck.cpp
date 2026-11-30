#include "tes_caravan_deck.hpp"

#include <array>
#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// CaravanDeckData::m_iValue is signed; copy the bits so a value with the sign bit set is not implementation-defined.
std::int32_t read_s32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    std::int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// TESFile::GetChunkData writes only the bytes the chunk actually holds; the rest of the destination keeps whatever
// the caller put there. The port reads through this helper so the remaining bytes are zero, matching the reference's
// zero-initialised / alloca'd destination.
template <std::size_t N>
std::array<std::uint8_t, N> read_zero_filled(const std::uint8_t* data, std::size_t size) noexcept
{
    std::array<std::uint8_t, N> block{};
    std::memcpy(block.data(), data, size < N ? size : N);
    return block;
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and an embedded NUL ends the text.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// GetChunkData(editorID, 512): an oversized chunk writes a terminator at byte 511 and copies 511 bytes, so the editor
// ID is capped there. A chunk of 512 bytes or less is copied whole; the port then stops at the first NUL or the chunk
// end.
std::string read_editor_id(const std::uint8_t* data, std::size_t size)
{
    const auto copied = size > TESCaravanDeck::kEditorIdBytes ? TESCaravanDeck::kEditorIdBytes - 1 : size;
    return read_c_string(data, copied);
}
} // namespace

TESCaravanDeck::TESCaravanDeck(CaravanDeckFields fields)
    : editorId_(std::move(fields.editorId)), fullName_(std::move(fields.fullName)), data_(fields.data),
      cards_(std::move(fields.cards))
{
    set_form_type(kFormType);
}

CaravanDeckFields decode_caravan_deck(const std::uint8_t* payload, std::size_t size)
{
    CaravanDeckFields result;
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
        const std::size_t chunk = field.payloadSize;

        if (tag == "EDID")
        {
            // The reference alloca's GetChunkSize() bytes but passes 512 as the reader's maximum.
            result.editorId = read_editor_id(data, chunk);
        }
        else if (tag == "FULL")
        {
            // TESFullNameLoader::LoadFullNameChunk reads the whole chunk (GetChunkData(buffer, 0)); an empty chunk
            // calls SetName(0) and clears the name.
            result.fullName = chunk == 0 ? std::string() : read_c_string(data, chunk);
        }
        else if (tag == "DATA")
        {
            // ReadTypedData(&data, 4). A short chunk copies what it has into the zeroed member, so the top bytes and
            // a signed value both come out as the zero-fill leaves them.
            result.data.value = read_s32(read_zero_filled<TESCaravanDeck::kDataBytes>(data, chunk).data());
        }
        else if (tag == "CARD")
        {
            // One 4-byte FormID per chunk. Record order is kept; the reference AddHead's, so its list is reversed.
            result.cards.push_back(read_u32(read_zero_filled<TESCaravanDeck::kCardIdBytes>(data, chunk).data()));
        }
        // OBND has no member here (the reference call resolves to the TESForm default); every other tag is ignored
        // because the reference switch has no default case.
    }
    return result;
}

FormBase* construct_caravan_deck_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_caravan_deck(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESCaravanDeck(std::move(fields));
}

void register_caravan_deck_form()
{
    register_form_constructor(TESCaravanDeck::kFormType, sizeof(TESCaravanDeck), &construct_caravan_deck_record);
}
