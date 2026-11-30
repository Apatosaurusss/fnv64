#include "save_index.hpp"
#include "read_only_file.hpp"

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <unordered_map>
#include <utility>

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

SaveChangeIndex read_save_changes(ReadOnlyFile& input, bool verifyEncodedHeaders, std::optional<FormId> filter)
{
    const auto save = read_save_index(input, {});
    if (!save.error.empty())
        return {{}, save.error};
    std::vector<std::uint32_t> references;
    if (filter && !find_matching_refs(input, save, *filter, references))
        return {{}, "Cannot read saved FormID table"};

    const auto sectionEnd = save.changeFormsEnd;
    if (save.changeFormsOffset < save.locationFieldsEnd ||
        save.changeFormsOffset > sectionEnd || sectionEnd > save.formTableOffset ||
        !input.seek(save.changeFormsOffset))
        return {{}, "Invalid change-form section range"};
    constexpr std::size_t headerSize = 9;
    constexpr std::uint32_t maxChangeForms = 1u << 20;
    if (save.changeFormCount > maxChangeForms ||
        save.changeFormCount > (sectionEnd - save.changeFormsOffset) / (headerSize + 1))
        return {{}, "Change-form count exceeds section or index capacity"};

    SaveChangeIndex result;
    if (!filter)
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
        if (payloadSize > sectionEnd - payloadOffset || !input.seek(payloadOffset + payloadSize))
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
        if (!filter || std::binary_search(references.begin(), references.end(), packed_value(form.reference)))
            result.forms.push_back(form);
    }
    if (input.position() != sectionEnd)
        return {{}, "Change-form records do not fill the declared section"};
    return result;
}
}

SaveChangeIndex index_save_changes(const std::string& path, bool verifyEncodedHeaders)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    return read_save_changes(input, verifyEncodedHeaders, {});
}

SaveChangeIndex find_save_changes(const std::string& path, FormId savedFormId)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    return read_save_changes(input, false, savedFormId);
}

SaveChangePayloads read_save_change_payloads(const std::string& path, FormId savedFormId, std::size_t byteBudget)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    auto index = read_save_changes(input, false, savedFormId);
    if (!index.error.empty())
        return {{}, std::move(index.error)};

    for (const auto& form : index.forms)
    {
        if (form.payloadSize > byteBudget)
            return {{}, "Matching save changes exceed the payload byte budget"};
        byteBudget -= form.payloadSize;
    }

    SaveChangePayloads result;
    result.changes.reserve(index.forms.size());
    for (const auto& form : index.forms)
    {
        if (!input.seek(form.payloadOffset))
            return {{}, "Cannot seek to change-form payload"};
        std::vector<std::uint8_t> bytes(form.payloadSize);
        if (!input.read_exact(bytes.data(), bytes.size()))
            return {{}, "Cannot read change-form payload"};
        result.changes.push_back({form, std::move(bytes)});
    }
    return result;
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

SaveFormRemap resolve_saved_ref(const std::string& path, PackedSaveRef bytes)
{
    // Reference BGSNumericIDIndex::GetNumericID (0x00853500).
    const auto value = packed_value(bytes);
    std::optional<std::uint32_t> tableIndex;
    if (value != 0 && !(value & createdFlag))
        tableIndex = value - 1;
    const auto save = inspect_save_index(path, tableIndex);
    if (!save.error.empty())
        return {{}, save.error};
    if (value & createdFlag)
        return {createdPrefix | (value & ~createdFlag), {}};
    if (value == 0)
        return {FormId{0}, {}};
    return {save.selectedFormId, {}};
}

SaveFormRemap remap_save_form(const SaveIndex& save, const std::vector<std::string>& activePlugins,
                             FormId savedFormId)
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

    // Reference RemapFormID (0x00846d80) preserves IDs created in the save.
    const auto savedSlot = savedFormId >> 24;
    if (savedSlot == createdSlot)
        return {savedFormId, {}};
    if (savedSlot >= save.plugins.size())
        return {{}, "FormID slot lies outside the saved plugin list"};
    const auto active = activeSlots.find(name_key(save.plugins[savedSlot]));
    if (active == activeSlots.end())
        return {{}, "FormID's saved plugin is absent from the active order"};
    return {(active->second << 24) | (savedFormId & objectMask), {}};
}
