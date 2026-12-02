#include "save_change_writer.hpp"

#include "save_index.hpp"
#include "save_form_type.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <utility>

namespace
{
constexpr std::uint8_t kChangeFormFlags = 0x1;
constexpr std::uint8_t kChangeValue = 0x2;
constexpr std::uint8_t kChangeFullName = 0x4;
constexpr std::uint32_t kChangeReferenceScale = 0x10;
constexpr std::uint32_t kChangeReferenceSetEmpty = 0x00200000;
constexpr std::uint32_t kChangeReferenceAction = 0x00400000;
constexpr std::uint32_t kReferenceSupportedFlags =
    kChangeFormFlags | kChangeReferenceScale | kChangeReferenceSetEmpty | kChangeReferenceAction;

constexpr std::uint8_t kSeparator = 0x7c;
constexpr std::uint8_t kChangeFormVersion = 0x1b;

// Compact save-type indices from save_form_type.hpp's table.
constexpr std::uint8_t kActiSaveType = 12;
constexpr std::uint8_t kLighSaveType = 21;
constexpr std::uint8_t kMiscSaveType = 22;
constexpr std::uint8_t kStatSaveType = 23;
constexpr std::uint8_t kRefrSaveType = 0;
constexpr std::uint8_t kFactionSaveType = 34;

static_assert(save_form_type::to_enum(kActiSaveType) == 21, "ACTI compact save type");
static_assert(save_form_type::to_enum(kLighSaveType) == 30, "LIGH compact save type");
static_assert(save_form_type::to_enum(kMiscSaveType) == 31, "MISC compact save type");
static_assert(save_form_type::to_enum(kStatSaveType) == 32, "STAT compact save type");
static_assert(save_form_type::to_enum(kRefrSaveType) == 58, "REFR compact save type");
static_assert(save_form_type::to_enum(kFactionSaveType) == 8, "FACT compact save type");

void append_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (unsigned shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xffu));
}

void append_field(std::uint32_t value, std::vector<std::uint8_t>& payload)
{
    append_u32(payload, value);
    payload.push_back(kSeparator);
}

void append_name(std::string_view name, std::vector<std::uint8_t>& payload)
{
    const auto length = static_cast<std::uint16_t>(name.size());
    payload.push_back(static_cast<std::uint8_t>(length & 0xffu));
    payload.push_back(static_cast<std::uint8_t>((length >> 8) & 0xffu));
    payload.push_back(kSeparator);
    payload.insert(payload.end(), name.begin(), name.end());
    payload.push_back(kSeparator);
}

// The payload length is measured after the 9-byte header and excludes the length field itself. Its width is
// 1 << sizeKind bytes: one up to 0xFF, two up to 0xFFFF, four above that.
bool append_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                   std::uint8_t saveTypeIndex, const std::vector<std::uint8_t>& payload)
{
    if (payload.size() > 0xffffffu)
        return false;

    const std::uint8_t sizeKind = payload.size() <= 0xffu ? 0 : payload.size() <= 0xffffu ? 1 : 2;
    const std::size_t lengthBytes = std::size_t{1} << sizeKind;

    out.reserve(out.size() + 9 + lengthBytes + payload.size());

    // Packed FormID table index, big-endian. 0x800000 marks a form created in the save.
    out.push_back(static_cast<std::uint8_t>((tableIndex >> 16) & 0xffu));
    out.push_back(static_cast<std::uint8_t>((tableIndex >> 8) & 0xffu));
    out.push_back(static_cast<std::uint8_t>(tableIndex & 0xffu));

    append_u32(out, changeFlags);
    out.push_back(static_cast<std::uint8_t>((sizeKind << 6) | (saveTypeIndex & 0x3fu)));
    out.push_back(kChangeFormVersion);

    const auto length = static_cast<std::uint32_t>(payload.size());
    for (std::size_t i = 0; i < lengthBytes; ++i)
        out.push_back(static_cast<std::uint8_t>((length >> (8 * i)) & 0xffu));

    out.insert(out.end(), payload.begin(), payload.end());
    return true;
}

SaveChangeWriteResult write_base_object_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                               std::uint32_t changeFlags, std::uint32_t formFlags,
                                               std::uint32_t value, std::uint8_t saveTypeIndex)
{
    const std::uint32_t applicable = kChangeFormFlags | kChangeValue;
    if ((changeFlags & ~applicable) != 0)
        return SaveChangeWriteResult::Unsupported;
    const std::uint32_t flags = changeFlags;
    if (flags == 0)
        return SaveChangeWriteResult::Omitted;

    std::vector<std::uint8_t> payload;
    if (flags & kChangeFormFlags)
        append_field(formFlags, payload);
    if (flags & kChangeValue)
        append_field(value, payload);
    return append_change(out, tableIndex, flags, saveTypeIndex, payload) ? SaveChangeWriteResult::Written
                                                                        : SaveChangeWriteResult::Unsupported;
}
} // namespace

SaveChangeWriteResult write_stat_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags)
{
    // STAT has no value component. Refuse flags whose payload behavior is not implemented.
    if ((changeFlags & ~kChangeFormFlags) != 0)
        return SaveChangeWriteResult::Unsupported;
    const std::uint32_t flags = changeFlags;
    if (flags == 0)
        return SaveChangeWriteResult::Omitted;

    std::vector<std::uint8_t> payload;
    append_field(formFlags, payload);
    return append_change(out, tableIndex, flags, kStatSaveType, payload) ? SaveChangeWriteResult::Written
                                                                        : SaveChangeWriteResult::Unsupported;
}

SaveChangeWriteResult write_misc_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags, std::uint32_t value)
{
    return write_base_object_change(out, tableIndex, changeFlags, formFlags, value, kMiscSaveType);
}

SaveChangeWriteResult write_ligh_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags, std::uint32_t value)
{
    return write_base_object_change(out, tableIndex, changeFlags, formFlags, value, kLighSaveType);
}

SaveChangeWriteResult write_acti_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags,
                                        std::string_view fullName)
{
    const std::uint32_t applicable = kChangeFormFlags | kChangeFullName;
    if ((changeFlags & ~applicable) != 0)
        return SaveChangeWriteResult::Unsupported;
    const std::uint32_t flags = changeFlags;
    if (flags == 0)
        return SaveChangeWriteResult::Omitted;
    if (fullName.size() > 0xffffu)
        return SaveChangeWriteResult::Unsupported;

    std::vector<std::uint8_t> payload;
    if (flags & kChangeFormFlags)
        append_field(formFlags, payload);
    if (flags & kChangeFullName)
        append_name(fullName, payload);
    return append_change(out, tableIndex, flags, kActiSaveType, payload) ? SaveChangeWriteResult::Written
                                                                        : SaveChangeWriteResult::Unsupported;
}

SaveChangeWriteResult write_refr_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                        std::uint32_t changeFlags, std::uint32_t formFlags, float scale)
{
    if ((changeFlags & ~kReferenceSupportedFlags) != 0)
        return SaveChangeWriteResult::Unsupported;
    if (changeFlags == 0)
        return SaveChangeWriteResult::Omitted;

    std::vector<std::uint8_t> payload;
    if (changeFlags & kChangeFormFlags)
        append_field(formFlags, payload);
    if (changeFlags & kChangeReferenceScale)
    {
        std::uint32_t scaleBits = 0;
        static_assert(sizeof(scaleBits) == sizeof(scale), "REFR scale is a 32-bit float");
        std::memcpy(&scaleBits, &scale, sizeof(scaleBits));
        append_field(scaleBits, payload);
    }
    if (!append_change(out, tableIndex, changeFlags, kRefrSaveType, payload))
        return SaveChangeWriteResult::Unsupported;
    return SaveChangeWriteResult::Written;
}

SaveChangeWriteResult write_faction_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex,
                                           std::uint32_t changeFlags, const SavedFactionChange& faction)
{
    constexpr std::uint32_t supportedFlags = 0x80000007u;
    if ((changeFlags & ~supportedFlags) != 0)
        return SaveChangeWriteResult::Unsupported;
    if (changeFlags == 0)
        return SaveChangeWriteResult::Omitted;

    const bool writesBaseFlags = (changeFlags & 0x1u) != 0;
    const bool writesReactions = (changeFlags & 0x4u) != 0;
    const bool writesFactionFlags = (changeFlags & 0x2u) != 0;
    const bool writesCrimeCounts = (changeFlags & 0x80000000u) != 0;
    if (!faction.error.empty() || faction.rawBaseFlags.has_value() != writesBaseFlags ||
        faction.reactions.has_value() != writesReactions || faction.factionFlags.has_value() != writesFactionFlags ||
        faction.crimeCounts.has_value() != writesCrimeCounts)
        return SaveChangeWriteResult::Unsupported;

    const auto payload = reencode_saved_faction_change(faction);
    if (!payload || !append_change(out, tableIndex, changeFlags, kFactionSaveType, *payload))
        return SaveChangeWriteResult::Unsupported;
    return SaveChangeWriteResult::Written;
}

std::optional<std::uint32_t> resolve_save_ref(const std::vector<std::uint32_t>& table, std::uint32_t formId)
{
    if (formId == 0)
        return 0u;

    // Reference BGSNumericIDIndex::SetNumericID: bit 0x800000 marks an id created in this save. Only the low 23 bits
    // remain, so a larger local id cannot be encoded and falls through to the ordinary table lookup.
    if ((formId & 0xff000000u) == 0xff000000u && (formId & 0x00ffffffu) < 0x00800000u)
        return (formId & 0x00ffffffu) | 0x00800000u;

    // Table indexes are one-based and capped at 0x7fffff so the result can never be mistaken for a created id.
    const auto scanned = std::min<std::size_t>(table.size(), 0x7fffffu);
    for (std::size_t i = 0; i < scanned; ++i)
        if (table[i] == formId)
            return static_cast<std::uint32_t>(i + 1);
    return std::nullopt;
}

std::optional<std::uint32_t> resolve_save_numeric_ref(SaveNumericIdMap& ids, std::uint32_t formId,
                                                       bool formIdExists)
{
    const auto numericId = ids.add_form_id(formId, formIdExists);
    if (!numericId)
        return std::nullopt;

    // BGSNumericIDIndex::SetNumericID (0x00853570) marks an FF file index before writing exactly three bytes.
    auto packed = *numericId;
    if ((packed >> 24) == 0xffu)
        packed |= 0x00800000u;
    return packed & 0x00ffffffu;
}

bool assemble_save_change_section(SaveChangeSection& section, std::uint32_t sectionStart,
                                  const std::vector<SaveChangeRecord>& records)
{
    section.bytes.clear();
    section.count = 0;
    section.error.clear();

    const auto fail = [&section](std::string message) {
        section.error = std::move(message);
        return false;
    };
    if (section.location.size() != 110)
        return fail("Save location block must be 110 bytes");

    const auto get = [&section](std::size_t offset) {
        return static_cast<std::uint32_t>(section.location[offset]) |
               (static_cast<std::uint32_t>(section.location[offset + 1]) << 8) |
               (static_cast<std::uint32_t>(section.location[offset + 2]) << 16) |
               (static_cast<std::uint32_t>(section.location[offset + 3]) << 24);
    };
    const auto put = [&section](std::size_t offset, std::uint32_t value) {
        for (unsigned shift = 0; shift < 32; shift += 8)
            section.location[offset + shift / 8] = static_cast<std::uint8_t>(value >> shift);
    };

    const auto oldEnd = get(0x10);
    if (oldEnd < sectionStart)
        return fail("Change-form section end precedes its start");

    std::vector<std::uint8_t> bytes;
    std::size_t emitted = 0;
    for (const auto& record : records)
    {
        std::vector<std::uint8_t> out;
        bool written = false;
        switch (record.type)
        {
        case kRefrSaveType:
        {
            const auto result = write_refr_change(out, record.tableIndex, record.changeFlags, record.formFlags,
                                                 record.scale);
            if (result == SaveChangeWriteResult::Unsupported)
                return fail("REFR change flags require an unported payload serializer");
            written = result == SaveChangeWriteResult::Written;
            break;
        }
        case kFactionSaveType:
        {
            if (!record.faction)
                return fail("FACT change record has no faction payload");
            const auto result = write_faction_change(out, record.tableIndex, record.changeFlags, *record.faction);
            if (result == SaveChangeWriteResult::Unsupported)
                return fail("FACT change flags or fields do not match the faction payload");
            written = result == SaveChangeWriteResult::Written;
            break;
        }
        case kActiSaveType:
            if ((record.changeFlags & ~(kChangeFormFlags | kChangeFullName)) != 0)
                return fail("ACTI change flags require an unported payload serializer");
            if (record.fullName.size() > 0xffffu)
                return fail("ACTI full name exceeds 65535 bytes");
            {
                const auto result = write_acti_change(out, record.tableIndex, record.changeFlags, record.formFlags,
                                                      record.fullName);
                if (result == SaveChangeWriteResult::Unsupported)
                    return fail("ACTI fields could not be serialized");
                written = result == SaveChangeWriteResult::Written;
            }
            break;
        case kLighSaveType:
            if ((record.changeFlags & ~(kChangeFormFlags | kChangeValue)) != 0)
                return fail("LIGH change flags require an unported payload serializer");
            {
                const auto result = write_ligh_change(out, record.tableIndex, record.changeFlags, record.formFlags,
                                                      record.value);
                if (result == SaveChangeWriteResult::Unsupported)
                    return fail("LIGH fields could not be serialized");
                written = result == SaveChangeWriteResult::Written;
            }
            break;
        case kMiscSaveType:
            if ((record.changeFlags & ~(kChangeFormFlags | kChangeValue)) != 0)
                return fail("MISC change flags require an unported payload serializer");
            {
                const auto result = write_misc_change(out, record.tableIndex, record.changeFlags, record.formFlags,
                                                      record.value);
                if (result == SaveChangeWriteResult::Unsupported)
                    return fail("MISC fields could not be serialized");
                written = result == SaveChangeWriteResult::Written;
            }
            break;
        case kStatSaveType:
            if ((record.changeFlags & ~kChangeFormFlags) != 0)
                return fail("STAT change flags require an unported payload serializer");
            {
                const auto result = write_stat_change(out, record.tableIndex, record.changeFlags, record.formFlags);
                if (result == SaveChangeWriteResult::Unsupported)
                    return fail("STAT fields could not be serialized");
                written = result == SaveChangeWriteResult::Written;
            }
            break;
        default:
            return fail("Unsupported change-form record type: " + std::to_string(record.type));
        }

        // No applicable change flag means the engine emits no change form for this object; it is not an error.
        if (!written)
            continue;
        bytes.insert(bytes.end(), out.begin(), out.end());
        ++emitted;
    }

    if (emitted > 0xffffffffu)
        return fail("Change-form record count exceeds 32 bits");
    if (static_cast<std::uint64_t>(sectionStart) + bytes.size() > 0xffffffffu)
        return fail("Change-form section exceeds 4 GiB");

    const auto end = sectionStart + static_cast<std::uint32_t>(bytes.size());
    const auto delta = static_cast<std::int64_t>(end) - static_cast<std::int64_t>(oldEnd);

    // Both later offsets must already sit after the old section, and the shift must keep them inside 32 bits. Validate
    // before writing so a malformed block is left untouched.
    std::uint32_t shifted[2] = {0, 0};
    constexpr std::size_t offsets[2] = {0x00, 0x04};
    constexpr const char* names[2] = {"+0x00", "+0x04"};
    for (unsigned i = 0; i < 2; ++i)
    {
        const auto old = get(offsets[i]);
        if (old < oldEnd)
            return fail(std::string("Location block field ") + names[i] +
                        " precedes the change-form section end");
        const auto value = static_cast<std::int64_t>(old) + delta;
        if (value < 0 || value > 0xffffffff)
            return fail(std::string("Shifted location block field ") + names[i] + " does not fit in 32 bits");
        shifted[i] = static_cast<std::uint32_t>(value);
    }

    section.bytes = std::move(bytes);
    section.count = static_cast<std::uint32_t>(emitted);
    put(0x0c, sectionStart);
    put(0x10, end);
    put(0x1c, section.count);
    put(0x00, shifted[0]);
    put(0x04, shifted[1]);
    return true;
}
