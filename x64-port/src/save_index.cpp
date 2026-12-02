#include "save_index.hpp"
#include "read_only_file.hpp"
#include "tes_faction.hpp"
#include "tes_object_refr.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <string_view>
#include <unordered_map>

namespace
{
constexpr std::uint32_t createdFlag = 0x00800000;
constexpr FormId createdPrefix = 0xff000000;

std::uint32_t packed_value(PackedSaveRef bytes)
{
    return (static_cast<std::uint32_t>(bytes[0]) << 16) |
           (static_cast<std::uint32_t>(bytes[1]) << 8) | bytes[2];
}

std::uint32_t read_le(const unsigned char* bytes, unsigned count)
{
    std::uint32_t value = 0;
    for (unsigned i = 0; i < count; ++i)
        value |= static_cast<std::uint32_t>(bytes[i]) << (i * 8);
    return value;
}

SaveIndex fail(const char* error)
{
    SaveIndex result;
    result.error = error;
    return result;
}
}

namespace
{
SaveIndex read_save_index(ReadOnlyFile& input, std::optional<std::uint32_t> entryIndex)
{
    if (!input)
        return fail("Cannot open or size save");
    const auto fileSize = input.size();

    // Version 48 PC header with the fixed 64-byte language field.
    constexpr std::size_t widthOffset = 85;
    constexpr std::size_t heightOffset = 90;
    unsigned char header[heightOffset + 5]{};
    if (!input.read_exact(header, sizeof(header)) ||
        std::string_view(reinterpret_cast<const char*>(header), 11) != "FO3SAVEGAME")
        return fail("Invalid or truncated save header");
    if (read_le(header + 15, 4) != 48 || header[19] != '|' || header[84] != '|' ||
        header[89] != '|' || header[94] != '|')
        return fail("Unsupported save header layout");

    const PluginOffset imageOffset = 15ull + read_le(header + 11, 4);
    const PluginOffset width = read_le(header + widthOffset, 4);
    const PluginOffset height = read_le(header + heightOffset, 4);
    if (imageOffset < sizeof(header) || imageOffset >= fileSize ||
        width == 0 || height == 0 || height > (fileSize - imageOffset - 1) / 3 / width)
        return fail("Screenshot range exceeds save bounds");
    const auto pluginOffset = imageOffset + width * height * 3 + 1;
    if (fileSize - pluginOffset < 4 || !input.seek(pluginOffset))
        return fail("Missing plugin block");

    unsigned char sizeBytes[4]{};
    if (!input.read_exact(sizeBytes, sizeof(sizeBytes)))
        return fail("Cannot read plugin block size");
    const auto blockSize = read_le(sizeBytes, 4);
    constexpr auto maxPluginBlock = 2u + 255u * (65535u + 4u);
    if (blockSize < 2 || blockSize > maxPluginBlock || blockSize > fileSize - pluginOffset - 4)
        return fail("Plugin block exceeds save bounds");

    std::vector<unsigned char> block(blockSize);
    if (!input.read_exact(block.data(), block.size()) || block[1] != '|')
        return fail("Invalid plugin block");

    SaveIndex result;
    std::size_t cursor = 2;
    for (unsigned i = 0; i < block[0]; ++i)
    {
        if (block.size() - cursor < 4 || block[cursor + 2] != '|')
            return fail("Truncated save plugin entry");
        const auto length = read_le(block.data() + cursor, 2);
        if (length == 0 || length > block.size() - cursor - 4 || block[cursor + 3 + length] != '|')
            return fail("Invalid save plugin name length");
        result.plugins.emplace_back(reinterpret_cast<const char*>(block.data() + cursor + 3), length);
        cursor += 4 + length;
    }
    if (cursor != block.size())
        return fail("Plugin count does not match block size");

    const PluginOffset locationTable = pluginOffset + 4 + blockSize;
    unsigned char locations[32]{};
    if (!input.read_exact(locations, sizeof(locations)))
        return fail("Missing file location table");
    result.formTableOffset = read_le(locations, 4);
    result.changeFormsOffset = read_le(locations + 12, 4);
    result.changeFormsEnd = read_le(locations + 16, 4);
    result.changeFormCount = read_le(locations + 28, 4);
    result.locationFieldsEnd = locationTable + sizeof(locations);
    if (result.formTableOffset < result.locationFieldsEnd || result.formTableOffset > fileSize ||
        fileSize - result.formTableOffset < 4 ||
        !input.seek(result.formTableOffset) ||
        !input.read_exact(sizeBytes, sizeof(sizeBytes)))
        return fail("Invalid FormID table offset");
    result.formCount = read_le(sizeBytes, 4);
    if (result.formCount > (fileSize - result.formTableOffset - 4) / sizeof(FormId))
        return fail("FormID table exceeds save bounds");
    if (entryIndex)
    {
        if (*entryIndex >= result.formCount)
            return fail("FormID table index out of range");
        const auto entryOffset = result.formTableOffset + 4 + static_cast<PluginOffset>(*entryIndex) * sizeof(FormId);
        if (!input.seek(entryOffset) || !input.read_exact(sizeBytes, sizeof(sizeBytes)))
            return fail("Cannot read FormID table entry");
        result.selectedFormId = read_le(sizeBytes, 4);
    }
    return result;
}
}

SaveIndex inspect_save_index(const std::string& path, std::optional<std::uint32_t> entryIndex)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    return read_save_index(input, entryIndex);
}

EncodedSaveChangeHeader encode_save_change_header(const SaveChangeForm& form)
{
    if (form.type > 0x3f)
        return {};

    std::uint8_t sizeKind;
    switch (form.lengthWidth)
    {
    case 1:
        if (form.payloadSize > 0xff)
            return {};
        sizeKind = 0;
        break;
    case 2:
        if (form.payloadSize > 0xffff)
            return {};
        sizeKind = 1;
        break;
    case 4:
        sizeKind = 2;
        break;
    default:
        return {};
    }

    EncodedSaveChangeHeader result;
    std::copy(form.reference.begin(), form.reference.end(), result.bytes.begin());
    for (unsigned i = 0; i < 4; ++i)
        result.bytes[3 + i] = static_cast<std::uint8_t>(form.changeFlags >> (8 * i));
    result.bytes[7] = static_cast<std::uint8_t>((sizeKind << 6) | form.type);
    result.bytes[8] = form.version;
    for (unsigned i = 0; i < form.lengthWidth; ++i)
        result.bytes[9 + i] = static_cast<std::uint8_t>(form.payloadSize >> (8 * i));
    result.size = 9 + form.lengthWidth;
    return result;
}

namespace
{
bool find_matching_refs(ReadOnlyFile& input, const SaveIndex& save, FormId id,
                        std::vector<std::uint32_t>& references)
{
    if (id == 0)
    {
        references.push_back(0);
        return true;
    }
    const auto count = std::min(save.formCount, createdFlag - 1);
    // The cursor is just past the FormID count. Read entries in bounded batches.
    std::array<unsigned char, 4096> bytes{};
    constexpr auto entriesPerBatch = static_cast<std::uint32_t>(4096 / sizeof(FormId));
    for (std::uint32_t first = 0; first < count;)
    {
        const auto batch = std::min(count - first, entriesPerBatch);
        if (!input.read_exact(bytes.data(), batch * sizeof(FormId)))
            return false;
        for (std::uint32_t i = 0; i < batch; ++i)
            if (read_le(bytes.data() + i * sizeof(FormId), sizeof(FormId)) == id)
                references.push_back(first + i + 1);
        first += batch;
    }
    if ((id & 0xff000000u) == createdPrefix)
        if (const auto packed = pack_save_ref(id))
            references.push_back(packed_value(*packed));
    return true;
}

SaveChangeIndex read_save_changes(ReadOnlyFile& input, const SaveIndex& save, bool verifyEncodedHeaders,
                                  std::optional<FormId> filter, std::vector<SaveChangePayload>* payloads = nullptr,
                                  std::optional<std::uint8_t> type = {})
{
    if (!save.error.empty())
        return {{}, save.error};
    std::vector<std::uint32_t> references;
    if (filter && (!input.seek(save.formTableOffset + sizeof(FormId)) ||
                   !find_matching_refs(input, save, *filter, references)))
        return {{}, "Cannot read saved FormID table"};

    const auto sectionEnd = save.changeFormsEnd;
    if (save.changeFormsOffset < save.locationFieldsEnd ||
        save.changeFormsOffset > sectionEnd || sectionEnd > save.formTableOffset ||
        !input.seek(save.changeFormsOffset))
        return {{}, "Invalid change-form section range"};
    constexpr std::size_t headerSize = 9;
    constexpr std::uint32_t maxChangeForms = 1u << 20;
    constexpr std::size_t maxSelectedBytes = 128u * 1024u * 1024u;
    std::size_t selectedBytes = 0;
    if (save.changeFormCount > maxChangeForms ||
        save.changeFormCount > (sectionEnd - save.changeFormsOffset) / (headerSize + 1))
        return {{}, "Change-form count exceeds section or index capacity"};

    SaveChangeIndex result;
    if (!filter && !payloads)
        result.forms.reserve(save.changeFormCount);
    // Reference LoadHeader (0x008644b0) reads nine bytes, then a 1-, 2-, or 4-byte size.
    for (std::uint32_t i = 0; i < save.changeFormCount; ++i)
    {
        const auto offset = input.position();
        unsigned char header[headerSize]{};
        if (sectionEnd - offset < headerSize || !input.read_exact(header, sizeof(header)))
            return {{}, "Truncated change-form header at byte " + std::to_string(offset)};
        const auto sizeKind = header[7] >> 6;
        if (sizeKind == 3)
            return {{}, "Invalid change-form size kind at byte " + std::to_string(offset)};
        const auto width = 1u << sizeKind;
        unsigned char length[4]{};
        if (width > sectionEnd - input.position() || !input.read_exact(length, width))
            return {{}, "Truncated change-form size at byte " + std::to_string(offset)};

        const auto payloadOffset = input.position();
        const auto payloadSize = read_le(length, width);
        if (payloadSize > sectionEnd - payloadOffset)
            return {{}, "Change-form payload exceeds section at byte " + std::to_string(offset)};
        const SaveChangeForm form{payloadOffset, payloadSize, read_le(header + 3, 4),
                                  {header[0], header[1], header[2]},
                                  static_cast<std::uint8_t>(header[7] & 0x3f), header[8],
                                  static_cast<std::uint8_t>(width)};
        if (verifyEncodedHeaders)
        {
            const auto encoded = encode_save_change_header(form);
            if (encoded.size != headerSize + width ||
                !std::equal(header, header + headerSize, encoded.bytes.begin()) ||
                !std::equal(length, length + width, encoded.bytes.begin() + headerSize))
                return {{}, "Change-form header round trip differs at byte " + std::to_string(offset)};
        }
        const bool matches = (!type || form.type == *type) && (!filter ||
            std::binary_search(references.begin(), references.end(), packed_value(form.reference)));
        if (payloads && matches)
        {
            // BGSLoadFormBuffer::ReadFormData (0x00864540) reads the declared byte count.
            if (payloadSize > maxSelectedBytes - selectedBytes)
                return {{}, "Selected change-form payloads exceed 128 MiB"};
            SaveChangePayload payload{form, std::vector<std::uint8_t>(payloadSize)};
            if (!input.read_exact(payload.bytes.data(), payload.bytes.size()))
                return {{}, "Cannot read change-form payload at byte " + std::to_string(payloadOffset)};
            selectedBytes += payloadSize;
            payloads->push_back(std::move(payload));
        }
        else
        {
            if (!input.seek(payloadOffset + payloadSize))
                return {{}, "Cannot skip change-form payload at byte " + std::to_string(payloadOffset)};
            if (matches)
                result.forms.push_back(form);
        }
    }
    if (input.position() != sectionEnd)
        return {{}, "Change-form records do not fill the declared section"};
    return result;
}
}

void SaveNumericIdMap::reset(bool zeroFormExists)
{
    formToNumericId_.clear();
    numericIdToForm_.clear();
    nextIndex_ = 0;
    (void)add_form_id(0, zeroFormExists);
}

std::optional<std::uint32_t> SaveNumericIdMap::add_form_id(FormId formId, bool formIdExists)
{
    // BGSSaveLoadFormIDMap::AddFormID (0x00846c90) returns live IDs unchanged before consulting its maps.
    if (formIdExists)
        return formId;
    if (const auto found = formToNumericId_.find(formId); found != formToNumericId_.end())
        return found->second;

    // Packed change-form headers reserve bit 0x800000 for IDs created in the save.
    constexpr std::uint32_t maxMappedId = 0x007fffff;
    if (nextIndex_ > maxMappedId)
        return std::nullopt;
    const auto index = nextIndex_++;
    formToNumericId_.emplace(formId, index);
    numericIdToForm_.emplace(index, formId);
    return index;
}

std::optional<FormId> SaveNumericIdMap::get_form_id(std::uint32_t numericId, bool formIdExists) const
{
    // BGSSaveLoadFormIDMap::GetFormID (0x00846d20) uses direct-ID-first, then inverse-map lookup.
    if (formIdExists)
        return numericId;
    if (const auto found = numericIdToForm_.find(numericId); found != numericIdToForm_.end())
        return found->second;
    return std::nullopt;
}

SaveChangeIndex index_save_changes(const std::string& path, bool verifyEncodedHeaders)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    return read_save_changes(input, read_save_index(input, {}), verifyEncodedHeaders, {});
}

SaveChangeIndex find_save_changes(const std::string& path, FormId savedFormId)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    return read_save_changes(input, read_save_index(input, {}), false, savedFormId);
}

SaveChangePayloadResult read_save_change_payloads(const std::string& path, FormId savedFormId)
{
    SaveChangePayloadResult result;
    ReadOnlyFile input(std::filesystem::u8path(path));
    auto index = read_save_changes(input, read_save_index(input, {}), false, savedFormId, &result.changes);
    if (!index.error.empty())
        return {{}, std::move(index.error)};
    return result;
}

static bool saved_field_fits(const SaveChangePayload& change, std::size_t cursor, std::size_t width)
{
    // BGSLoadGameBuffer::ReadTypedData (0x00864820) consumes a trailing spacer.
    return cursor < change.bytes.size() && width < change.bytes.size() - cursor &&
           change.bytes[cursor + width] == '|';
}

bool apply_saved_base_form_flags(const SaveChangePayload& change, std::size_t& cursor,
                                 bool isReference, std::uint32_t& formFlags)
{
    // TESForm::LoadGame (0x00484da0) reads a dword only for change bit 0.
    if ((change.header.changeFlags & 1u) == 0)
        return true;
    constexpr std::size_t wireSize = 4;
    if (!saved_field_fits(change, cursor, wireSize))
        return false;

    const auto savedFlags = read_le(change.bytes.data() + cursor, wireSize);
    const std::uint32_t mask = isReference ? 0x00912860u : 0x40000c20u;
    formFlags = (formFlags & ~mask) | (savedFlags & mask);
    cursor += wireSize + 1;
    return true;
}

std::optional<std::uint32_t> read_saved_element_count(const SaveChangePayload& change, std::size_t& cursor)
{
    // BGSLoadGameBuffer::ReadElementCount (0x00864a60): low two bits select the wire width.
    if (cursor >= change.bytes.size())
        return std::nullopt;
    const auto kind = change.bytes[cursor] & 3u;
    if (kind == 3u)
        return std::nullopt;
    const auto width = 1u << kind;
    if (!saved_field_fits(change, cursor, width))
        return std::nullopt;
    const auto value = read_le(change.bytes.data() + cursor, width) >> 2;
    cursor += width + 1;
    return value;
}

SavedFactionReactions read_saved_faction_reactions(const SaveChangePayload& change, std::size_t& cursor)
{
    // TESReactionForm::LoadGame reads a count, then a packed ID and two signed dwords.
    if ((change.header.changeFlags & 4u) == 0)
        return {};
    constexpr std::size_t entrySize = (3 + 1) + (4 + 1) + (4 + 1);
    auto next = cursor;
    const auto count = read_saved_element_count(change, next);
    if (!count || *count > (change.bytes.size() - next) / entrySize)
        return {{}, "Invalid saved faction reaction list length"};

    std::vector<SavedFactionReaction> reactions;
    reactions.reserve(*count);
    for (std::uint32_t i = 0; i < *count; ++i, next += entrySize)
    {
        if (!saved_field_fits(change, next, 3) ||
            !saved_field_fits(change, next + 4, 4) ||
            !saved_field_fits(change, next + 9, 4))
            return {{}, "Invalid saved faction reaction field spacer"};
        const auto* bytes = change.bytes.data() + next;
        SavedFactionReaction reaction{{bytes[0], bytes[1], bytes[2]}, 0, 0};
        const auto reactionBits = read_le(bytes + 4, 4);
        const auto fightBits = read_le(bytes + 9, 4);
        std::memcpy(&reaction.reaction, &reactionBits, sizeof(reaction.reaction));
        std::memcpy(&reaction.fightReaction, &fightBits, sizeof(reaction.fightReaction));
        reactions.push_back(reaction);
    }
    // The reference inserts each decoded entry at the head of the list.
    std::reverse(reactions.begin(), reactions.end());
    cursor = next;
    return {std::move(reactions), {}};
}

std::optional<PackedSaveRef> pack_save_ref(std::uint32_t mapValue)
{
    // Reference BGSNumericIDIndex::SetNumericID (0x00853570).
    const bool created = (mapValue & 0xff000000) == createdPrefix;
    const auto value = created ? mapValue & 0x00ffffff : mapValue;
    if (value >= createdFlag)
        return {};
    const auto encoded = created ? value | createdFlag : value;
    return PackedSaveRef{static_cast<std::uint8_t>(encoded >> 16),
                         static_cast<std::uint8_t>(encoded >> 8),
                         static_cast<std::uint8_t>(encoded)};
}

std::optional<std::vector<std::uint8_t>> reencode_saved_faction_reactions(
    const std::vector<SavedFactionReaction>& reactions, unsigned countWidth)
{
    if (reactions.size() >= 0x40000000u)
        return std::nullopt;
    const auto count = static_cast<std::uint32_t>(reactions.size());
    const auto minimumWidth = count < 0x40u ? 1u : (count < 0x4000u ? 2u : 4u);
    const auto width = countWidth == 0 ? minimumWidth : countWidth;
    if ((width != 1 && width != 2 && width != 4) || width < minimumWidth)
        return std::nullopt;
    const auto kind = width == 1 ? 0u : (width == 2 ? 1u : 2u);
    std::vector<std::uint8_t> bytes;
    bytes.reserve(width + 1 + 14 * reactions.size());
    const auto field = [&bytes](std::uint32_t value, unsigned size) {
        for (unsigned i = 0; i < size; ++i)
            bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
        bytes.push_back('|');
    };
    field((count << 2) | kind, width);
    for (auto it = reactions.rbegin(); it != reactions.rend(); ++it)
    {
        bytes.insert(bytes.end(), it->target.begin(), it->target.end());
        bytes.push_back('|');
        field(static_cast<std::uint32_t>(it->reaction), 4);
        field(static_cast<std::uint32_t>(it->fightReaction), 4);
    }
    return bytes;
}

SavedFactionChange decode_saved_faction_change(const SaveChangePayload& change)
{
    const auto fail = [](const char* message) {
        SavedFactionChange result;
        result.error = message;
        return result;
    };
    constexpr std::uint32_t supportedFlags = 0x80000007u;
    if (change.header.type != kFactionChangeType || (change.header.changeFlags & ~supportedFlags) != 0)
        return fail("Unsupported faction change type or flags");
    SavedFactionChange result;
    std::size_t cursor = 0;
    std::uint32_t baseFlagBits = 0;
    if (!apply_saved_base_form_flags(change, cursor, false, baseFlagBits))
        return fail("Invalid faction base flags field");
    if ((change.header.changeFlags & 1u) != 0)
    {
        result.baseFlagBits = baseFlagBits;
        result.rawBaseFlags = read_le(change.bytes.data(), 4);
    }
    const auto reactionStart = cursor;
    auto reactions = read_saved_faction_reactions(change, cursor);
    if (!reactions.error.empty())
        return fail(reactions.error.c_str());
    result.reactions = std::move(reactions.reactions);
    if (result.reactions)
        result.reactionCountWidth = 1u << (change.bytes[reactionStart] & 3u);

    // TESFaction::LoadGame (0x005fd730) reads faction flags, then major and minor counts.
    const auto read_dword = [&]() -> std::optional<std::uint32_t> {
        if (!saved_field_fits(change, cursor, 4))
            return std::nullopt;
        const auto value = read_le(change.bytes.data() + cursor, 4);
        cursor += 5;
        return value;
    };
    if ((change.header.changeFlags & 2u) != 0)
    {
        result.factionFlags = read_dword();
        if (!result.factionFlags)
            return fail("Invalid saved faction flags field");
    }
    if ((change.header.changeFlags & 0x80000000u) != 0)
    {
        std::array<std::int32_t, 2> counts{};
        for (auto& count : counts)
        {
            const auto bits = read_dword();
            if (!bits)
                return fail("Invalid saved faction crime count");
            std::memcpy(&count, &*bits, sizeof(count));
        }
        result.crimeCounts = counts;
    }
    if (cursor != change.bytes.size())
        return fail("Trailing bytes in saved faction change");
    return result;
}

std::optional<std::vector<std::uint8_t>> reencode_saved_faction_change(const SavedFactionChange& change)
{
    if (!change.error.empty())
        return std::nullopt;
    std::vector<std::uint8_t> bytes;
    const auto append_dword = [&bytes](std::uint32_t value) {
        for (unsigned i = 0; i < 4; ++i)
            bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
        bytes.push_back('|');
    };
    if (change.rawBaseFlags)
        append_dword(*change.rawBaseFlags);
    if (change.reactions)
    {
        const auto encoded = reencode_saved_faction_reactions(*change.reactions, change.reactionCountWidth);
        if (!encoded)
            return std::nullopt;
        bytes.insert(bytes.end(), encoded->begin(), encoded->end());
    }
    if (change.factionFlags)
        append_dword(*change.factionFlags);
    if (change.crimeCounts)
        for (const auto count : *change.crimeCounts)
            append_dword(static_cast<std::uint32_t>(count));
    return bytes;
}

SavedFactionVerification verify_saved_faction_changes(const std::string& path)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    std::vector<SaveChangePayload> changes;
    const auto scan = read_save_changes(input, read_save_index(input, {}), false, {}, &changes, kFactionChangeType);
    if (!scan.error.empty())
        return {0, 0, scan.error};
    SavedFactionVerification result;
    for (const auto& change : changes)
    {
        const auto decoded = decode_saved_faction_change(change);
        const auto encoded = reencode_saved_faction_change(decoded);
        if (!encoded || *encoded != change.bytes)
        {
            result.error = "Faction payload at byte " + std::to_string(change.header.payloadOffset) + ": " +
                (decoded.error.empty() ? "bytes differ after re-encoding" : decoded.error);
            return result;
        }
        ++result.count;
        result.payloadBytes += change.bytes.size();
    }
    return result;
}

static SaveFormRemapBatch resolve_saved_reference_ids(ReadOnlyFile& input, const SaveIndex& index,
                                                      const std::vector<PackedSaveRef>& refs)
{
    if (!index.error.empty())
        return {{}, index.error};
    SaveFormRemapBatch result;
    result.formIds.reserve(refs.size());
    for (const auto& ref : refs)
    {
        const auto value = packed_value(ref);
        if (value == 0 || (value & createdFlag))
        {
            result.formIds.push_back(value == 0 ? 0 : createdPrefix | (value & ~createdFlag));
            continue;
        }
        if (value > index.formCount)
            return {{}, "FormID table index out of range"};
        const auto offset = index.formTableOffset + 4 +
                            static_cast<PluginOffset>(value - 1) * sizeof(FormId);
        unsigned char bytes[4]{};
        if (!input.seek(offset) || !input.read_exact(bytes, sizeof(bytes)))
            return {{}, "Cannot read FormID table entry"};
        result.formIds.push_back(read_le(bytes, sizeof(bytes)));
    }
    return result;
}

SavedReferenceBatch resolve_saved_references(const std::string& path, const std::vector<PackedSaveRef>& refs)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    auto index = read_save_index(input, {});
    auto resolved = resolve_saved_reference_ids(input, index, refs);
    return {std::move(index), std::move(resolved.formIds), std::move(resolved.error)};
}

SavedReference inspect_saved_reference(const std::string& path, PackedSaveRef bytes)
{
    // Reference BGSNumericIDIndex::GetNumericID (0x00853500).
    const auto value = packed_value(bytes);
    std::optional<std::uint32_t> tableIndex;
    if (value != 0 && !(value & createdFlag))
        tableIndex = value - 1;
    SavedReference result{inspect_save_index(path, tableIndex), std::nullopt};
    if (!result.index.error.empty())
        return result;
    if (value & createdFlag)
        result.formId = createdPrefix | (value & ~createdFlag);
    else if (value == 0)
        result.formId = FormId{0};
    else
        result.formId = result.index.selectedFormId;
    return result;
}

SaveFormRemap resolve_saved_ref(const std::string& path, PackedSaveRef bytes)
{
    auto result = inspect_saved_reference(path, bytes);
    return {result.formId, std::move(result.index.error)};
}

SaveFormRemapBatch remap_save_forms(const SaveIndex& save, const std::vector<std::string>& activePlugins,
                                   const std::vector<FormId>& savedFormIds)
{
    constexpr FormId createdSlot = 0xff;
    constexpr FormId objectMask = 0x00ffffff;
    if (!save.error.empty())
        return {{}, save.error};
    if (activePlugins.empty() || activePlugins.size() > createdSlot)
        return {{}, "Active order must contain between 1 and 255 plugin names"};

    const auto name_key = [](std::string name) {
        for (auto& ch : name)
            if (ch >= 'A' && ch <= 'Z')
                ch = static_cast<char>(ch - 'A' + 'a');
        return name;
    };

    std::unordered_map<std::string, FormId> activeSlots;
    for (std::size_t i = 0; i < activePlugins.size(); ++i)
    {
        if (activePlugins[i].empty() ||
            !activeSlots.emplace(name_key(activePlugins[i]), static_cast<FormId>(i)).second)
            return {{}, "Empty or duplicate plugin name in active order"};
    }

    std::vector<std::optional<FormId>> remappedSlots(save.plugins.size());
    for (std::size_t i = 0; i < save.plugins.size(); ++i)
        if (const auto active = activeSlots.find(name_key(save.plugins[i])); active != activeSlots.end())
            remappedSlots[i] = active->second;

    SaveFormRemapBatch result;
    result.formIds.reserve(savedFormIds.size());
    for (const auto savedFormId : savedFormIds)
    {
        const auto savedSlot = savedFormId >> 24;
        // Null stays null. Reference RemapFormID (0x00846d80) preserves created IDs.
        if (savedFormId == 0 || savedSlot == createdSlot)
        {
            result.formIds.push_back(savedFormId);
            continue;
        }
        if (savedSlot >= remappedSlots.size())
            return {{}, "FormID slot lies outside the saved plugin list"};
        const auto active = remappedSlots[savedSlot];
        if (!active)
            return {{}, "Saved plugin is absent from the active order: " + save.plugins[savedSlot]};
        result.formIds.push_back((*active << 24) | (savedFormId & objectMask));
    }
    return result;
}

SaveFormRemap remap_save_form(const SaveIndex& save, const std::vector<std::string>& activePlugins,
                             FormId savedFormId)
{
    auto result = remap_save_forms(save, activePlugins, {savedFormId});
    if (!result.error.empty())
        return {{}, std::move(result.error)};
    return {result.formIds.front(), {}};
}

RestoredFaction restore_saved_faction(const std::string& savePath, FormId savedId,
                                     const std::vector<std::string>& activePaths)
{
    const auto fail = [](std::string error) -> RestoredFaction {
        return {{}, 0, {}, 0, std::move(error)};
    };
    if (savedId == 0 || is_created_form_id(savedId))
        return fail("Faction restore requires a plugin FormID");
    std::vector<std::string> activeNames;
    activeNames.reserve(activePaths.size());
    for (const auto& path : activePaths)
        activeNames.push_back(std::filesystem::u8path(path).filename().u8string());
    ReadOnlyFile input(std::filesystem::u8path(savePath));
    const auto save = read_save_index(input, {});
    const auto activeId = remap_save_form(save, activeNames, savedId);
    if (!activeId.formId)
        return fail(activeId.error);

    RestoredFaction result;
    result.formId = *activeId.formId;
    result.state = load_plugin_faction(activePaths, *activeId.formId);
    if (!result.state.error.empty())
        return fail(result.state.error);
    std::vector<SaveChangePayload> changes;
    const auto scan = read_save_changes(input, save, false, savedId, &changes);
    if (!scan.error.empty())
        return fail(scan.error);

    for (const auto& change : changes)
    {
        const auto decoded = decode_saved_faction_change(change);
        if (!decoded.error.empty())
            return fail(decoded.error);
        std::size_t cursor = 0;
        if (!apply_saved_base_form_flags(change, cursor, false, result.state.formFlags))
            return fail("Invalid faction base flags field");
        if (decoded.factionFlags)
            result.state.faction.factionFlags = decoded.factionFlags;
        if (decoded.crimeCounts)
            result.crimeCounts = decoded.crimeCounts;
        if (decoded.reactions)
        {
            std::vector<PackedSaveRef> targets;
            targets.reserve(decoded.reactions->size());
            for (const auto& reaction : *decoded.reactions)
                targets.push_back(reaction.target);
            const auto saved = resolve_saved_reference_ids(input, save, targets);
            if (!saved.error.empty())
                return fail(saved.error);
            const auto active = remap_save_forms(save, activeNames, saved.formIds);
            if (!active.error.empty())
                return fail(active.error);
            auto& reactions = result.state.faction.reactions;
            reactions.clear();
            reactions.reserve(active.formIds.size());
            for (std::size_t i = 0; i < active.formIds.size(); ++i)
            {
                const auto& entry = (*decoded.reactions)[i];
                reactions.push_back({active.formIds[i], entry.reaction, entry.fightReaction});
            }
        }
        ++result.changesApplied;
    }
    return result;
}

bool apply_restored_faction(TESFaction& form, const RestoredFaction& restored)
{
    if (!restored.error.empty() || restored.formId == 0 || form.form_type() != TESFaction::kFormType ||
        form.form_id() != restored.formId || !restored.state.error.empty() ||
        !restored.state.faction.error.empty())
        return false;

    FactionSaveState state;
    state.formFlags = restored.state.formFlags;
    state.factionFlags = restored.state.faction.factionFlags;
    state.reactions.emplace();
    state.reactions->reserve(restored.state.faction.reactions.size());
    for (const auto& reaction : restored.state.faction.reactions)
        state.reactions->push_back({reaction.target, reaction.reaction, reaction.fightReaction});
    state.crimeCounts = restored.crimeCounts;
    form.apply_save_state(state);
    return true;
}

RestoredReference restore_saved_reference(const std::string& savePath, FormId savedId,
                                          const std::vector<std::string>& activePaths)
{
    const auto fail = [](std::string error) -> RestoredReference {
        RestoredReference result;
        result.error = std::move(error);
        return result;
    };
    if (savedId == 0 || is_created_form_id(savedId))
        return fail("Reference restore requires a plugin FormID");

    std::vector<std::string> activeNames;
    activeNames.reserve(activePaths.size());
    for (const auto& path : activePaths)
        activeNames.push_back(std::filesystem::u8path(path).filename().u8string());
    ReadOnlyFile input(std::filesystem::u8path(savePath));
    const auto save = read_save_index(input, {});
    const auto activeId = remap_save_form(save, activeNames, savedId);
    if (!activeId.formId)
        return fail(activeId.error);

    RestoredReference result;
    result.formId = *activeId.formId;
    std::vector<SaveChangePayload> changes;
    const auto scan = read_save_changes(input, save, false, savedId, &changes);
    if (!scan.error.empty())
        return fail(scan.error);
    for (const auto& change : changes)
    {
        const auto decoded = decode_saved_reference_change(change);
        if (!decoded.error.empty())
            return fail(decoded.error);
        if (decoded.state.formFlags)
            result.state.formFlags = decoded.state.formFlags;
        if (decoded.state.scale)
            result.state.scale = decoded.state.scale;
        ++result.changesApplied;
    }
    return result;
}

SavedReferenceChange decode_saved_reference_change(const SaveChangePayload& change)
{
    constexpr std::uint32_t kFlags = 0x1u;
    constexpr std::uint32_t kScale = 0x10u;
    SavedReferenceChange result;
    if (change.header.type != kReferenceChangeType)
    {
        result.error = "Change form is not a REFR";
        return result;
    }
    if ((change.header.changeFlags & ~(kFlags | kScale)) != 0)
    {
        result.error = "REFR change contains unsupported extra-data, inventory, or header-only state";
        return result;
    }

    std::size_t cursor = 0;
    std::uint32_t flags = 0;
    if ((change.header.changeFlags & kFlags) != 0)
    {
        if (!apply_saved_base_form_flags(change, cursor, true, flags))
        {
            result.error = "Invalid REFR base flags field";
            return result;
        }
        result.state.formFlags = flags;
    }
    if ((change.header.changeFlags & kScale) != 0)
    {
        if (!saved_field_fits(change, cursor, 4))
        {
            result.error = "Invalid REFR scale field";
            return result;
        }
        const auto bits = read_le(change.bytes.data() + cursor, 4);
        float scale = 0.0f;
        std::memcpy(&scale, &bits, sizeof(scale));
        result.state.scale = scale;
        cursor += 5;
    }
    if (cursor != change.bytes.size())
        result.error = "REFR change has unconsumed payload bytes";
    return result;
}

bool apply_restored_reference(TESObjectREFR& form, const RestoredReference& restored)
{
    if (!restored.error.empty() || restored.formId == 0 || form.form_type() != 58 ||
        form.form_id() != restored.formId)
        return false;
    form.apply_save_state(restored.state);
    return true;
}
