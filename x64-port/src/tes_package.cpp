#include "tes_package.hpp"

#include <cstring>
#include <new>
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

// Load reaches every fixed-size chunk through GetChunkData, which copies the available bytes into a zeroed block. A
// short chunk therefore keeps its leading bytes and zero-fills the rest; a longer chunk contributes its leading bytes.
template <std::size_t N>
std::array<std::uint8_t, N> read_zero_filled(const std::uint8_t* data, std::size_t size) noexcept
{
    std::array<std::uint8_t, N> block{};
    std::memcpy(block.data(), data, size < N ? size : N);
    return block;
}

PackageLocation read_location(const std::uint8_t* data, std::size_t size) noexcept
{
    const auto block = read_zero_filled<PackageLocation::kSerializedBytes>(data, size);
    PackageLocation location;
    location.type = static_cast<std::int32_t>(read_u32(block.data()));
    location.object = read_u32(block.data() + 4);
    location.radius = static_cast<std::int32_t>(read_u32(block.data() + 8));
    return location;
}

PackageTarget read_target(const std::uint8_t* data, std::size_t size) noexcept
{
    const auto block = read_zero_filled<PackageTarget::kSerializedBytes>(data, size);
    PackageTarget target;
    target.type = static_cast<std::int32_t>(read_u32(block.data()));
    target.object = read_u32(block.data() + 4);
    target.count = static_cast<std::int32_t>(read_u32(block.data() + 8));
    target.unknown = read_u32(block.data() + 12);
    return target;
}
} // namespace

TESPackage::TESPackage(PackageFields fields)
    : editorId_(std::move(fields.editorId)), data_(fields.data), locations_(std::move(fields.locations)),
      secondLocations_(std::move(fields.secondLocations)), targets_(std::move(fields.targets)),
      secondTargets_(std::move(fields.secondTargets)), conditions_(std::move(fields.conditions))
{
    set_form_type(kFormType);
}

PackageFields decode_package(const std::uint8_t* payload, std::size_t size)
{
    PackageFields result;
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
            result.editorId = read_c_string(data, chunk);
        }
        else if (tag == "PKDT")
        {
            // PACKAGE_DATA: package flags, type, behavior flags and specific flags. Retail records carry both 12 and
            // 8 bytes; the short form leaves the trailing specific-flag word zero.
            const auto block = read_zero_filled<PackageData::kSerializedBytes>(data, chunk);
            result.data.packageFlags = read_u32(block.data());
            result.data.type = block[4];
            result.data.unused = block[5];
            result.data.behaviorFlags = read_u16(block.data() + 6);
            result.data.specificFlags = read_u32(block.data() + 8);
        }
        else if (tag == "PLDT")
        {
            result.locations.push_back(read_location(data, chunk));
        }
        else if (tag == "PLD2")
        {
            // Type-specific location record; sandbox and similar packages repeat it, so the list keeps record order.
            result.secondLocations.push_back(read_location(data, chunk));
        }
        else if (tag == "PTDT")
        {
            result.targets.push_back(read_target(data, chunk));
        }
        else if (tag == "PTD2")
        {
            result.secondTargets.push_back(read_target(data, chunk));
        }
        else if (tag == "CTDA")
        {
            // TESConditionItem is 0x1c bytes and TESConditionItem::Load copies that much through GetChunkData. The
            // condition itself is not decoded; the raw image is kept in record order and short chunks zero-fill.
            result.conditions.push_back(read_zero_filled<sizeof(ConditionBlob)>(data, chunk));
        }
        // OBND, PKDD, PKFD, PKE2, PKW2, PKW3, PKPT, PSDT, CNAM, the IDL* idle blocks, the POBA/POEA/POCA event
        // blocks and every other tag are skipped: the reference switch has no default case for them.
    }
    return result;
}

FormBase* construct_package_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_package(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESPackage(std::move(fields));
}

void register_package_form()
{
    register_form_constructor(TESPackage::kFormType, sizeof(TESPackage), &construct_package_record);
}
