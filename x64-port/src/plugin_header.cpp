#include "plugin_header.hpp"
#include "form_type.hpp"
#include <deque>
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

PluginSubrecordIndex index_plugin_subrecords(const std::uint8_t* payload, std::size_t size)
{
    constexpr std::size_t maximumSubrecords = 1u << 20;
    PluginSubrecordIndex result;
    std::optional<std::uint32_t> extendedSize;
    std::size_t cursor = 0;
    while (cursor < size)
    {
        if (size - cursor < kSubrecordHeaderSize)
            return {{}, "Truncated subrecord header"};
        const auto* header = payload + cursor;
        const auto shortSize = read_u16(header + 4);
        cursor += kSubrecordHeaderSize;
        if (std::memcmp(header, "XXXX", 4) == 0)
        {
            if (extendedSize || shortSize != 4 || size - cursor < 4)
                return {{}, "Invalid extended subrecord size"};
            extendedSize = read_u32(payload + cursor);
            cursor += 4;
            continue;
        }

        const auto declared = extendedSize.value_or(shortSize);
        extendedSize.reset();
        if (declared > size - cursor)
            return {{}, "Subrecord exceeds payload bounds"};
        if (result.fields.size() == maximumSubrecords)
            return {{}, "Subrecord count exceeds supported limit"};
        PluginSubrecord entry{{}, cursor, declared};
        std::memcpy(entry.type.data(), header, entry.type.size());
        result.fields.push_back(entry);
        cursor += declared;
    }
    if (extendedSize)
        return {{}, "Extended size has no following subrecord"};
    return result;
}

PluginSubrecordIndex index_plugin_subrecords(const std::vector<std::uint8_t>& payload)
{
    return index_plugin_subrecords(payload.data(), payload.size());
}

PluginHeaderResult read_plugin_header(const std::string& path)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    if (!input)
        return fail("Cannot open plugin");
    return decode_header(input);
}

static PluginIndex index_plugin_file(ReadOnlyFile& input)
{
    PluginIndex result;
    const auto reject = [&result](const std::string& reason, PluginOffset offset) {
        result.records.clear();
        result.groupCount = 0;
        result.error = reason + " at byte " + std::to_string(offset);
        return std::move(result);
    };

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

PluginIndex index_plugin(const std::string& path)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    return index_plugin_file(input);
}

static PluginPayload read_plugin_record_file(ReadOnlyFile& input, const PluginRecord& record)
{
    constexpr std::uint32_t compressedFlag = 0x00040000u;
    constexpr std::uint32_t maximumPayloadSize = 128u * 1024u * 1024u;
    if (!input)
        return {{}, "Cannot open or size plugin"};
    const auto fileSize = input.size();
    if (record.payloadOffset > fileSize || record.payloadSize > fileSize - record.payloadOffset)
        return {{}, "Record payload extends beyond plugin"};
    if (record.payloadSize > maximumPayloadSize)
        return {{}, "Stored record payload exceeds 128 MiB"};
    if (!input.seek(record.payloadOffset))
        return {{}, "Cannot seek to record payload"};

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

PluginPayload read_plugin_record(const std::string& path, const PluginRecord& record)
{
    ReadOnlyFile input(std::filesystem::u8path(path));
    return read_plugin_record_file(input, record);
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

    FormId resolve(std::size_t sourceSlot, FormId fileLocalId) const
    {
        const auto objectId = fileLocalId & objectMask;
        const auto localSlot = static_cast<std::size_t>(fileLocalId >> 24);
        const auto& masters = plugins_[sourceSlot].masters;
        auto ownerSlot = localSlot < masters.size() ? masters[localSlot] : sourceSlot;
        // Reserved low object IDs use slot zero. See reference ReadFormHeader.
        if (objectId != 0 && objectId <= 0x7ff)
            ownerSlot = 0;
        return (static_cast<FormId>(ownerSlot) << 24) | objectId;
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
            return {{}, std::move(error)};
    }
    const auto formId = order.resolve(paths.size() - 1, fileLocalId);
    return {formId, order.name(formId >> 24), {}};
}

LoadedFormLookup find_loaded_form(const std::vector<std::string>& paths, FormId loadOrderId)
{
    if (paths.empty() || paths.size() > maxPlugins)
        return {{}, orderError};
    PluginOrder order;
    LoadedFormLookup result;
    for (std::size_t slot = 0; slot < paths.size(); ++slot)
    {
        const auto index = index_plugin(paths[slot]);
        if (!index.error.empty())
            return {{}, paths[slot] + ": " + index.error};
        auto error = order.add(paths[slot], index.metadata);
        if (!error.empty())
            return {{}, std::move(error)};

        const auto firstMatch = static_cast<std::ptrdiff_t>(result.matches.size());
        for (const auto& record : index.records)
            if ((record.formId & objectMask) == (loadOrderId & objectMask) &&
                order.resolve(slot, record.formId) == loadOrderId)
                result.matches.push_back({order.name(slot), record});
        std::sort(result.matches.begin() + firstMatch, result.matches.end(), [](const auto& left, const auto& right) {
            return left.record.payloadOffset < right.record.payloadOffset;
        });
    }
    return result;
}

namespace
{
struct RegisteredRecord
{
    std::size_t source;
    PluginRecord record;
};
struct LoadedRecordIndex
{
    PluginOrder order;
    std::deque<RegisteredRecord> records;
    FormStore registry;
    // Records whose FormID was already live when a later plugin defined it again.
    std::size_t overrides = 0;

    const RegisteredRecord* find(FormId id) const
    {
        const auto handle = registry.find(id);
        return handle ? static_cast<const RegisteredRecord*>(registry.get(*handle)) : nullptr;
    }
};

std::string populate_loaded_records(const std::vector<std::string>& paths, LoadedRecordIndex& loaded)
{
    if (paths.empty() || paths.size() > maxPlugins)
        return orderError;
    auto& [order, records, registry, overrides] = loaded;
    for (std::size_t slot = 0; slot < paths.size(); ++slot)
    {
        const auto index = index_plugin(paths[slot]);
        if (!index.error.empty())
            return paths[slot] + ": " + index.error;
        auto error = order.add(paths[slot], index.metadata);
        if (!error.empty())
            return error;

        for (const auto& record : index.records)
        {
            const auto id = order.resolve(slot, record.formId);
            if (const auto handle = registry.find(id))
            {
                auto& current = *static_cast<RegisteredRecord*>(registry.get(*handle));
                if (current.source != slot || current.record.payloadOffset < record.payloadOffset)
                    current = {slot, record};
                ++loaded.overrides;
                continue;
            }
            char signature[5] = {record.type[0], record.type[1], record.type[2], record.type[3], 0};
            const std::uint8_t formType = form_type::from_signature(form_type::pack_signature(signature));
            records.push_back({slot, record});
            if (registry.add(id, formType, &records.back()) == kInvalidHandle)
                return "Loaded form registry exhausted its handle slots";
        }
    }
    return {};
}
}

LoadedFormRegistryResult index_loaded_forms(const std::vector<std::string>& paths, FormId requested)
{
    LoadedRecordIndex loaded;
    auto error = populate_loaded_records(paths, loaded);
    if (!error.empty())
        return {0, 0, {}, std::move(error), 0};
    LoadedFormRegistryResult result;
    result.liveCount = loaded.registry.size();
    result.overrides = loaded.overrides;
    if (const auto* entry = loaded.find(requested))
    {
        result.winner = LoadedFormMatch{loaded.order.name(entry->source), entry->record};
        result.winnerSource = entry->source;
    }
    return result;
}

LoadedFaction load_plugin_faction(const std::vector<std::string>& paths, FormId id)
{
    LoadedRecordIndex loaded;
    auto error = populate_loaded_records(paths, loaded);
    if (!error.empty())
        return {{}, 0, std::move(error)};
    const auto* entry = loaded.find(id);
    if (!entry)
        return {{}, 0, "Faction FormID is absent from the active order"};
    const auto& record = entry->record;
    if (std::string_view(record.type.data(), record.type.size()) != "FACT")
        return {{}, 0, "Winning plugin record is not a faction"};
    const auto payload = read_plugin_record(paths[entry->source], record);
    if (!payload.error.empty())
        return {{}, 0, payload.error};
    auto faction = decode_plugin_faction(payload.bytes);
    if (!faction.error.empty())
        return {{}, 0, std::move(faction.error)};

    for (auto& reaction : faction.reactions)
        if (reaction.target != 0)
            reaction.target = loaded.order.resolve(entry->source, reaction.target);
    // TESReactionForm::InitItem discards plugin reactions whose target cannot be found.
    auto& reactions = faction.reactions;
    reactions.erase(std::remove_if(reactions.begin(), reactions.end(), [&loaded](const auto& reaction) {
        return reaction.target == 0 || !loaded.find(reaction.target);
    }), reactions.end());
    return {std::move(faction), record.flags, {}};
}

FactionRecord decode_plugin_faction(const std::vector<std::uint8_t>& payload)
{
    const auto index = index_plugin_subrecords(payload);
    if (!index.error.empty())
        return {{}, {}, index.error};
    FactionRecord result;
    // TESFaction::Load (0x005fcb70) appends XNAM entries in file order.
    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        if (tag == "DATA")
        {
            if (field.payloadSize != 4)
                return {{}, {}, "Unsupported FACT DATA width"};
            result.factionFlags = read_u32(payload.data() + field.payloadOffset);
        }
        else if (tag == "XNAM")
        {
            if (field.payloadSize != 12)
                return {{}, {}, "Invalid FACT XNAM width"};
            const auto* data = payload.data() + field.payloadOffset;
            FactionReaction entry{read_u32(data), 0, 0};
            const auto reaction = read_u32(data + 4);
            const auto fight = read_u32(data + 8);
            std::memcpy(&entry.reaction, &reaction, sizeof(reaction));
            std::memcpy(&entry.fightReaction, &fight, sizeof(fight));
            result.reactions.push_back(entry);
        }
    }
    return result;
}

LoadedGameSettings load_game_settings(const std::vector<std::string>& paths)
{
    if (paths.empty() || paths.size() > maxPlugins)
        return {{}, orderError};
    PluginOrder order;
    LoadedGameSettings result;
    for (std::size_t slot = 0; slot < paths.size(); ++slot)
    {
        const auto& path = paths[slot];
        ReadOnlyFile input(std::filesystem::u8path(path));
        const auto index = index_plugin_file(input);
        if (!index.error.empty())
            return {{}, path + ": " + index.error};
        const auto error = order.add(path, index.metadata);
        if (!error.empty())
            return {{}, error};
        std::vector<const PluginRecord*> settings;
        for (const auto& record : index.records)
            if (std::string_view(record.type.data(), record.type.size()) == "GMST")
                settings.push_back(&record);
        std::sort(settings.begin(), settings.end(), [](const auto* left, const auto* right) {
            return left->payloadOffset < right->payloadOffset;
        });
        for (const auto* record : settings)
        {
            const auto payload = read_plugin_record_file(input, *record);
            if (!payload.error.empty())
                return {{}, path + ": " + payload.error};
            auto setting = decode_game_setting(payload.bytes);
            if (!setting.error.empty())
                return {{}, path + ": " + setting.error};
            result.entries.insert_or_assign(std::move(setting.key),
                LoadedGameSettings::Entry{std::move(setting.value), order.name(slot)});
        }
    }
    return result;
}

GameSettingRecord decode_game_setting(const std::vector<std::uint8_t>& payload)
{
    const auto fields = index_plugin_subrecords(payload);
    if (!fields.error.empty())
        return {{}, {}, fields.error};
    const auto is_tag = [](const PluginSubrecord& field, std::string_view tag) {
        return std::string_view(field.type.data(), field.type.size()) == tag;
    };
    if (fields.fields.size() != 2 || !is_tag(fields.fields[0], "EDID") || !is_tag(fields.fields[1], "DATA"))
        return {{}, {}, "Expected GMST EDID followed by DATA"};

    const auto read_text = [&payload](const PluginSubrecord& field) -> std::optional<std::string> {
        if (field.payloadSize == 0)
            return std::nullopt;
        const auto* text = reinterpret_cast<const char*>(payload.data() + field.payloadOffset);
        const auto* nul = std::memchr(text, 0, field.payloadSize);
        if (nul != text + field.payloadSize - 1)
            return std::nullopt;
        return std::string(text, field.payloadSize - 1);
    };
    auto key = read_text(fields.fields[0]);
    if (!key || key->empty())
        return {{}, {}, "Invalid GMST key"};
    const auto& data = fields.fields[1];
    // GameSettingCollection::ReadSetting (0x004f8860), types 3, 5, and 6.
    switch (key->front())
    {
    case 'i':
    case 'f':
    {
        if (data.payloadSize != 4)
            return {{}, {}, "Invalid GMST numeric value size"};
        const auto bits = read_u32(payload.data() + data.payloadOffset);
        if (key->front() == 'i')
        {
            std::int32_t value{};
            std::memcpy(&value, &bits, sizeof(value));
            return {std::move(*key), value, {}};
        }
        float value{};
        static_assert(sizeof(value) == sizeof(bits));
        std::memcpy(&value, &bits, sizeof(value));
        return {std::move(*key), value, {}};
    }
    case 's':
    case 'S':
    {
        auto value = read_text(data);
        if (!value)
            return {{}, {}, "Invalid GMST string value"};
        return {std::move(*key), std::move(*value), {}};
    }
    default:
        return {{}, {}, "Unsupported GMST key type"};
    }
}