#include "save_change_writer.hpp"

#include "save_form_type.hpp"

#include <cstddef>

namespace
{
constexpr std::uint8_t kChangeFormFlags = 0x1;
constexpr std::uint8_t kChangeValue = 0x2;
constexpr std::uint8_t kChangeFullName = 0x4;

constexpr std::uint8_t kSeparator = 0x7c;
constexpr std::uint8_t kChangeFormVersion = 0x1b;

// Compact save-type indices from save_form_type.hpp's table.
constexpr std::uint8_t kActiSaveType = 12;
constexpr std::uint8_t kLighSaveType = 21;
constexpr std::uint8_t kMiscSaveType = 22;
constexpr std::uint8_t kStatSaveType = 23;

static_assert(save_form_type::to_enum(kActiSaveType) == 21, "ACTI compact save type");
static_assert(save_form_type::to_enum(kLighSaveType) == 30, "LIGH compact save type");
static_assert(save_form_type::to_enum(kMiscSaveType) == 31, "MISC compact save type");
static_assert(save_form_type::to_enum(kStatSaveType) == 32, "STAT compact save type");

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

bool write_base_object_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                              std::uint32_t formFlags, std::uint32_t value, std::uint8_t saveTypeIndex)
{
    // Only the bits this writer emits may appear in the header: a phantom 0x4 on MISC would tell a reader to expect a
    // name field that was never written.
    const std::uint32_t applicable = kChangeFormFlags | kChangeValue;
    const std::uint32_t flags = changeFlags & applicable;
    if (flags == 0)
        return false;

    std::vector<std::uint8_t> payload;
    if (flags & kChangeFormFlags)
        append_field(formFlags, payload);
    if (flags & kChangeValue)
        append_field(value, payload);
    return append_change(out, tableIndex, flags, saveTypeIndex, payload);
}
} // namespace

bool write_stat_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                       std::uint32_t formFlags)
{
    // STAT has no value component: only flag 0x1 is meaningful, and anything else must not reach the header.
    const std::uint32_t flags = changeFlags & kChangeFormFlags;
    if (flags == 0)
        return false;

    std::vector<std::uint8_t> payload;
    append_field(formFlags, payload);
    return append_change(out, tableIndex, flags, kStatSaveType, payload);
}

bool write_misc_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                       std::uint32_t formFlags, std::uint32_t value)
{
    return write_base_object_change(out, tableIndex, changeFlags, formFlags, value, kMiscSaveType);
}

bool write_ligh_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                       std::uint32_t formFlags, std::uint32_t value)
{
    return write_base_object_change(out, tableIndex, changeFlags, formFlags, value, kLighSaveType);
}

bool write_acti_change(std::vector<std::uint8_t>& out, std::uint32_t tableIndex, std::uint32_t changeFlags,
                       std::uint32_t formFlags, std::string_view fullName)
{
    const std::uint32_t applicable = kChangeFormFlags | kChangeFullName;
    const std::uint32_t flags = changeFlags & applicable;
    if (flags == 0)
        return false;
    if (fullName.size() > 0xffffu)
        return false;

    std::vector<std::uint8_t> payload;
    if (flags & kChangeFormFlags)
        append_field(formFlags, payload);
    if (flags & kChangeFullName)
        append_name(fullName, payload);
    return append_change(out, tableIndex, flags, kActiSaveType, payload);
}
