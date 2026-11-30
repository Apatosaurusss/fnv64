#include "plugin_header.hpp"
#include "read_only_file.hpp"
#include "zlib_decode.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <vector>

namespace
{
constexpr std::uint64_t kRecordHeaderSize = 24;
constexpr std::uint64_t kSubrecordHeaderSize = 6;
constexpr std::uint32_t kMaximumHeaderRecordSize = 16u * 1024u * 1024u;

std::uint16_t read_u16(const std::uint8_t* bytes)
{
    return static_cast<std::uint16_t>(bytes[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[1]) << 8);
}

std::uint32_t read_u32(const std::uint8_t* bytes)
{
    return static_cast<std::uint32_t>(bytes[0]) |
           (static_cast<std::uint32_t>(bytes[1]) << 8) |
           (static_cast<std::uint32_t>(bytes[2]) << 16) |
           (static_cast<std::uint32_t>(bytes[3]) << 24);
}

std::uint64_t read_u64(const std::uint8_t* bytes)
{
    return static_cast<std::uint64_t>(read_u32(bytes)) |
           (static_cast<std::uint64_t>(read_u32(bytes + 4)) << 32);
}

std::string read_tag(const std::uint8_t* bytes)
{
    return std::string(reinterpret_cast<const char*>(bytes), 4);
}

PluginHeaderResult fail(const char* message)
{
    PluginHeaderResult result;
    result.error = message;
    return result;
}

std::string read_string(const std::vector<std::uint8_t>& bytes)
{
    if (bytes.empty())
        return {};
    auto end = bytes.size();
    while (end > 0 && bytes[end - 1] == 0)
        --end;
    return std::string(reinterpret_cast<const char*>(bytes.data()), end);
}
PluginHeaderResult decode_header(ReadOnlyFile& input)
{
    const auto fileSize = input.size();
    if (fileSize < kRecordHeaderSize)
        return fail("Plugin is shorter than a TES4 record header");

    std::array<std::uint8_t, kRecordHeaderSize> recordHeader{};
    if (!input.read_exact(recordHeader.data(), recordHeader.size()))
        return fail("Truncated TES4 record header");
    if (read_tag(recordHeader.data()) != "TES4")
        return fail("Plugin does not start with a TES4 record");

    const auto payloadSize = read_u32(recordHeader.data() + 4);
    if (payloadSize > kMaximumHeaderRecordSize)
        return fail("TES4 header record exceeds the safety limit");
    if (payloadSize > fileSize - kRecordHeaderSize)
        return fail("TES4 header record exceeds plugin file size");

    PluginHeader header{};
    header.recordFlags = read_u32(recordHeader.data() + 8);
    header.formId = read_u32(recordHeader.data() + 12);
    std::vector<std::uint8_t> payload(payloadSize);
    if (!input.read_exact(payload.data(), payload.size()))
        return fail("Truncated TES4 header record");

    const auto index = index_plugin_subrecords(payload);
    if (!index.error.empty())
        return fail(index.error.c_str());
    std::optional<std::string> pendingMaster;
    bool foundHedr = false;
    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto dataSize = field.payloadSize;
        const auto* data = payload.data() + field.payloadOffset;
        if (tag == "HEDR")
        {
            if (foundHedr || dataSize != 12)
                return fail("Invalid TES4 HEDR subrecord");
            const auto versionBits = read_u32(data);
            std::memcpy(&header.formatVersion, &versionBits, sizeof(versionBits));
            if (!std::isfinite(header.formatVersion))
                return fail("TES4 format version is not finite");
            header.recordCount = read_u32(data + 4);
            header.nextObjectId = read_u32(data + 8);
            foundHedr = true;
        }
        else if (tag == "MAST")
        {
            if (pendingMaster)
                return fail("TES4 MAST is missing its DATA size subrecord");
            pendingMaster = read_string(std::vector<std::uint8_t>(data, data + dataSize));
            if (pendingMaster->empty())
                return fail("TES4 MAST filename is empty");
        }
        else if (tag == "DATA" && pendingMaster)
        {
            if (dataSize != 8)
                return fail("TES4 master DATA size must be 64-bit");
            header.masters.push_back({*pendingMaster, read_u64(data)});
            pendingMaster.reset();
        }

    }

    if (pendingMaster)
        return fail("TES4 MAST is missing its DATA size subrecord");
    if (!foundHedr)
        return fail("TES4 header has no HEDR subrecord");

    PluginHeaderResult result;
    result.valid = true;
    result.header = std::move(header);
    return result;
}

} // namespace

PluginSubrecordIndex index_plugin_subrecords(const std::vector<std::uint8_t>& payload)
{
    constexpr std::size_t maximumSubrecords = 1u << 20;
    PluginSubrecordIndex result;
    std::optional<std::uint32_t> extendedSize;
    std::size_t cursor = 0;
    while (cursor < payload.size())
    {
        if (payload.size() - cursor < kSubrecordHeaderSize)
            return {{}, "Truncated subrecord header"};
        const auto* header = payload.data() + cursor;
        const auto shortSize = read_u16(header + 4);
        cursor += kSubrecordHeaderSize;
        if (std::memcmp(header, "XXXX", 4) == 0)
        {
            if (extendedSize || shortSize != 4 || payload.size() - cursor < 4)
                return {{}, "Invalid extended subrecord size"};
            extendedSize = read_u32(payload.data() + cursor);
            cursor += 4;
            continue;
        }

        const auto size = extendedSize.value_or(shortSize);
        extendedSize.reset();
        if (size > payload.size() - cursor)
            return {{}, "Subrecord exceeds payload bounds"};
        if (result.fields.size() == maximumSubrecords)
            return {{}, "Subrecord count exceeds supported limit"};
        PluginSubrecord entry{{}, cursor, size};
        std::memcpy(entry.type.data(), header, entry.type.size());
        result.fields.push_back(entry);
        cursor += size;
    }
    if (extendedSize)
        return {{}, "Extended size has no following subrecord"};
    return result;
}

PluginHeaderResult read_plugin_header(const std::string& path)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    if (!input)
        return fail("Cannot open plugin");
    return decode_header(input);
}

PluginIndex index_plugin(const std::string& path)
{
    PluginIndex result;
    const auto reject = [&result](const std::string& reason, PluginOffset offset) {
        result.records.clear();
        result.groupCount = 0;
        result.error = reason + " at byte " + std::to_string(offset);
        return std::move(result);
    };

    ReadOnlyFile input(std::filesystem::u8path(path));
    if (!input)
        return reject("Cannot open or size plugin", 0);
    const auto fileSize = input.size();
    result.metadata = decode_header(input);
    if (!result.metadata.valid)
        return reject(result.metadata.error, 0);

    auto offset = input.position();
    std::vector<PluginOffset> groupEnds{fileSize};
    while (offset < fileSize)
    {
        while (groupEnds.size() > 1 && offset == groupEnds.back())
            groupEnds.pop_back();

        const auto remaining = groupEnds.back() - offset;
        if (remaining < kRecordHeaderSize)
            return reject("Truncated record or group header", offset);
        std::array<std::uint8_t, kRecordHeaderSize> bytes{};
        if (!input.read_exact(bytes.data(), bytes.size()))
            return reject("Cannot read record or group header", offset);

        const auto length = read_u32(bytes.data() + 4);
        const auto payloadOffset = offset + kRecordHeaderSize;
        if (std::memcmp(bytes.data(), "GRUP", 4) == 0)
        {
            // GRUP length includes its header. Record length covers only its payload.
            if (length < kRecordHeaderSize || length > remaining)
                return reject("Group extends beyond its container", offset);
            if (groupEnds.size() > 64)
                return reject("Group nesting exceeds the supported limit", offset);
            groupEnds.push_back(offset + length);
            ++result.groupCount;
            offset = payloadOffset;
            continue;
        }

        if (length > remaining - kRecordHeaderSize)
            return reject("Record payload extends beyond its container", offset);
        PluginRecord record{};
        std::memcpy(record.type.data(), bytes.data(), record.type.size());
        record.formId = read_u32(bytes.data() + 12);
        record.flags = read_u32(bytes.data() + 8);
        record.payloadSize = length;
        record.payloadOffset = payloadOffset;
        result.records.push_back(record);
        offset = payloadOffset + length;
        if (length != 0 && !input.seek(offset))
            return reject("Cannot skip record payload", payloadOffset);
    }

    std::sort(result.records.begin(), result.records.end(), [](const auto& left, const auto& right) {
        if (left.formId != right.formId)
            return left.formId < right.formId;
        return left.payloadOffset < right.payloadOffset;
    });
    return result;
}

PluginPayload read_plugin_record(const std::string& path, const PluginRecord& record)
{
    constexpr std::uint32_t compressedFlag = 0x00040000u;
    constexpr std::uint32_t maximumPayloadSize = 128u * 1024u * 1024u;
    ReadOnlyFile input(std::filesystem::u8path(path));
    if (!input)
        return {{}, "Cannot open or size plugin"};
    const auto fileSize = input.size();
    if (record.payloadOffset > fileSize || record.payloadSize > fileSize - record.payloadOffset)
        return {{}, "Record payload extends beyond plugin"};
    if (record.payloadSize > maximumPayloadSize)
        return {{}, "Stored record payload exceeds 128 MiB"};
    if (record.payloadOffset < kRecordHeaderSize ||
        !input.seek(record.payloadOffset - kRecordHeaderSize))
        return {{}, "Cannot seek to indexed record header"};
    std::array<std::uint8_t, kRecordHeaderSize> header{};
    if (!input.read_exact(header.data(), header.size()) ||
        std::memcmp(header.data(), record.type.data(), record.type.size()) != 0 ||
        read_u32(header.data() + 4) != record.payloadSize ||
        read_u32(header.data() + 8) != record.flags ||
        read_u32(header.data() + 12) != record.formId)
        return {{}, "Plugin record header no longer matches its index"};

    std::vector<std::uint8_t> stored(record.payloadSize);
    if (!input.read_exact(stored.data(), stored.size()))
        return {{}, "Cannot read record payload"};
    if (!(record.flags & compressedFlag))
        return {std::move(stored), {}};

    constexpr std::size_t prefixSize = 4;
    if (stored.size() <= prefixSize)
        return {{}, "Compressed record lacks a size prefix or zlib data"};
    const auto decodedSize = read_u32(stored.data());
    if (decodedSize > maximumPayloadSize)
        return {{}, "Decoded record payload exceeds 128 MiB"};
    std::vector<std::uint8_t> decoded(std::max(decodedSize, 1u));
    const auto compressedSize = static_cast<uInt>(stored.size() - prefixSize);
    if (!decode_zlib(stored.data() + prefixSize, compressedSize, decoded.data(),
                     static_cast<uInt>(decoded.size()), decodedSize))
        return {{}, "Invalid compressed record or decoded size mismatch"};
    decoded.resize(decodedSize);
    return {std::move(decoded), {}};
}

namespace
{
constexpr std::size_t maxPlugins = 255;
constexpr FormId objectMask = 0x00ffffff;
constexpr const char* orderError = "Plugin order must contain between 1 and 255 files";

std::string filename_key(std::string name)
{
    for (auto& ch : name)
        if (ch >= 'A' && ch <= 'Z')
            ch = static_cast<char>(ch - 'A' + 'a');
    return name;
}

FormId resolve_file_id(std::size_t sourceSlot, const std::vector<std::size_t>& masters, FormId fileLocalId)
{
    const auto objectId = fileLocalId & objectMask;
    const auto localSlot = static_cast<std::size_t>(fileLocalId >> 24);
    auto ownerSlot = localSlot < masters.size() ? masters[localSlot] : sourceSlot;
    // Reserved low object IDs use slot zero. See reference ReadFormHeader.
    if (objectId != 0 && objectId <= 0x7ff)
        ownerSlot = 0;
    return (static_cast<FormId>(ownerSlot) << 24) | objectId;
}

struct LoadedPlugin
{
    std::string name;
    std::vector<std::size_t> masters;
};

class PluginOrder
{
public:
    std::string add(const std::string& path, const PluginHeaderResult& metadata)
    {
        LoadedPlugin plugin{std::filesystem::u8path(path).filename().u8string(), {}};
        auto key = filename_key(plugin.name);
        if (slots_.find(key) != slots_.end())
            return "Duplicate plugin filename: " + plugin.name;
        if (!metadata.valid)
            return plugin.name + ": " + metadata.error;
        for (const auto& master : metadata.header.masters)
        {
            const auto found = slots_.find(filename_key(master.name));
            if (found == slots_.end())
                return plugin.name + " requires an earlier plugin: " + master.name;
            plugin.masters.push_back(found->second);
        }
        slots_.emplace(std::move(key), plugins_.size());
        plugins_.push_back(std::move(plugin));
        return {};
    }

    const std::string& name(std::size_t slot) const { return plugins_[slot].name; }

    const std::vector<std::size_t>& masters(std::size_t slot) const { return plugins_[slot].masters; }

    FormId resolve(std::size_t sourceSlot, FormId fileLocalId) const
    {
        return resolve_file_id(sourceSlot, masters(sourceSlot), fileLocalId);
    }

private:
    std::vector<LoadedPlugin> plugins_;
    std::unordered_map<std::string, std::size_t> slots_;
};
}

PluginFormResolution resolve_plugin_form_id(const std::vector<std::string>& paths, FormId fileLocalId)
{
    if (paths.empty() || paths.size() > maxPlugins)
        return {0, {}, orderError};
    PluginOrder order;
    for (const auto& path : paths)
    {
        auto error = order.add(path, read_plugin_header(path));
        if (!error.empty())
            return {0, {}, std::move(error)};
    }
    const auto formId = order.resolve(paths.size() - 1, fileLocalId);
    return {formId, order.name(formId >> 24), {}};
}

namespace
{
template <typename ReadRecords>
std::string visit_plugin_records(const std::vector<std::string>& paths, ReadRecords readRecords)
{
    if (paths.empty() || paths.size() > maxPlugins)
        return orderError;
    PluginOrder order;
    for (std::size_t slot = 0; slot < paths.size(); ++slot)
    {
        const auto index = index_plugin(paths[slot]);
        if (!index.error.empty())
            return paths[slot] + ": " + index.error;
        if (auto error = order.add(paths[slot], index.metadata); !error.empty())
            return error;
        readRecords(slot, order, index.records);
    }
    return {};
}
}

LoadedFormLookup find_loaded_form(const std::vector<std::string>& paths, FormId loadOrderId)
{
    LoadedFormLookup result;
    auto error = visit_plugin_records(paths, [&](std::size_t slot, const PluginOrder& order, const auto& records) {
        const auto firstMatch = static_cast<std::ptrdiff_t>(result.matches.size());
        for (const auto& record : records)
            if ((record.formId & objectMask) == (loadOrderId & objectMask) &&
                order.resolve(slot, record.formId) == loadOrderId)
                result.matches.push_back({order.name(slot), record});
        std::sort(result.matches.begin() + firstMatch, result.matches.end(), [](const auto& left, const auto& right) {
            return left.record.payloadOffset < right.record.payloadOffset;
        });
    });
    if (!error.empty())
        return {{}, std::move(error)};
    return result;
}

LoadedFormCatalog index_loaded_forms(const std::vector<std::string>& paths)
{
    LoadedFormCatalog catalog;
    auto error = visit_plugin_records(paths, [&](std::size_t slot, const PluginOrder& order, const auto& records) {
        catalog.masterSlots_.push_back(order.masters(slot));
        for (const auto& record : records)
            catalog.records.push_back({order.resolve(slot, record.formId), slot, record});
    });
    if (!error.empty())
    {
        LoadedFormCatalog failed;
        failed.error = std::move(error);
        return failed;
    }
    catalog.sourcePaths = paths;
    std::sort(catalog.records.begin(), catalog.records.end(), [](const auto& left, const auto& right) {
        if (left.resolvedId != right.resolvedId)
            return left.resolvedId < right.resolvedId;
        if (left.sourceSlot != right.sourceSlot)
            return left.sourceSlot < right.sourceSlot;
        return left.record.payloadOffset < right.record.payloadOffset;
    });
    return catalog;
}

const LoadedFormRecord* LoadedFormCatalog::winner(FormId id) const
{
    auto end = std::upper_bound(records.begin(), records.end(), id, [](FormId key, const LoadedFormRecord& record) {
        return key < record.resolvedId;
    });
    if (end == records.begin())
        return nullptr;
    --end;
    return end->resolvedId == id ? &*end : nullptr;
}

LoadedFormPayload LoadedFormCatalog::read_winner(FormId id) const
{
    if (!error.empty())
        return {{}, {}, {}, {}, error};
    const auto* entry = winner(id);
    if (!entry)
        return {{}, {}, {}, {}, "No plugin record matches the resolved FormID"};
    if (entry->sourceSlot >= sourcePaths.size())
        return {{}, {}, {}, {}, "Invalid source slot in loaded form catalog"};
    const auto& path = sourcePaths[entry->sourceSlot];
    auto payload = read_plugin_record(path, entry->record);
    if (!payload.error.empty())
        return {{}, {}, {}, {}, path + ": " + payload.error};
    auto index = index_plugin_subrecords(payload.bytes);
    if (!index.error.empty())
        return {{}, {}, {}, {}, path + ": " + index.error};
    return {*entry, path, std::move(payload.bytes), std::move(index.fields), {}};
}

std::optional<FormId> LoadedFormCatalog::resolve_file_form_id(std::size_t sourceSlot, FormId fileLocalId) const
{
    if (sourceSlot >= masterSlots_.size())
        return std::nullopt;
    return resolve_file_id(sourceSlot, masterSlots_[sourceSlot], fileLocalId);
}
