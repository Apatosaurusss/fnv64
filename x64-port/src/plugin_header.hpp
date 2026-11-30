#pragma once

#include <cstdint>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <unordered_map>
#include <vector>

#include "form_store.hpp"
using PluginOffset = std::uint64_t;

struct PluginMaster
{
    std::string name;
    std::uint64_t declaredFileSize;
};

struct PluginHeader
{
    float formatVersion;
    std::uint32_t recordCount;
    std::uint32_t nextObjectId;
    std::uint32_t recordFlags;
    FormId formId;
    std::vector<PluginMaster> masters;
};

struct PluginHeaderResult
{
    bool valid = false;
    PluginHeader header{};
    std::string error;
};

// Reads the TES4 record and its header subrecords without mapping the original x86 TESFile class.
PluginHeaderResult read_plugin_header(const std::string& path);

struct PluginRecord
{
    std::array<char, 4> type;
    FormId formId;
    std::uint32_t flags;
    std::uint32_t payloadSize;
    PluginOffset payloadOffset;
};

struct PluginIndex
{
    PluginHeaderResult metadata;
    // Sorted by file-local FormID. Equal IDs retain file order.
    std::vector<PluginRecord> records;
    std::uint64_t groupCount = 0;
    std::string error;
};

PluginIndex index_plugin(const std::string& path);

struct PluginPayload
{
    std::vector<std::uint8_t> bytes;
    std::string error;
};

// Use an entry from an index of the same, unchanged plugin.
PluginPayload read_plugin_record(const std::string& path, const PluginRecord& record);

struct PluginSubrecord
{
    std::array<char, 4> type;
    std::size_t payloadOffset;
    std::uint32_t payloadSize;
};

struct PluginSubrecordIndex
{
    std::vector<PluginSubrecord> fields;
    std::string error;
};

// Offsets are relative to the decoded payload.
PluginSubrecordIndex index_plugin_subrecords(const std::vector<std::uint8_t>& payload);
// The same walk without copying the payload, for callers that already own the bytes.
PluginSubrecordIndex index_plugin_subrecords(const std::uint8_t* payload, std::size_t size);

using GameSettingValue = std::variant<std::int32_t, float, std::string>;

struct GameSettingRecord
{
    std::string key;
    GameSettingValue value;
    std::string error;
};

GameSettingRecord decode_game_setting(const std::vector<std::uint8_t>& payload);

struct LoadedGameSettings
{
    struct Entry
    {
        GameSettingValue value;
        std::string source;
    };
    std::unordered_map<std::string, Entry> entries;
    std::string error;
};

LoadedGameSettings load_game_settings(const std::vector<std::string>& paths);

struct FactionReaction
{
    FormId target;
    std::int32_t reaction;
    std::int32_t fightReaction;
};

struct FactionRecord
{
    std::optional<std::uint32_t> factionFlags;
    // Targets use the source plugin's FormID numbering.
    std::vector<FactionReaction> reactions;
    std::string error;
};

FactionRecord decode_plugin_faction(const std::vector<std::uint8_t>& payload);

struct LoadedFaction
{
    FactionRecord faction;
    std::uint32_t formFlags = 0;
    std::string error;
};

LoadedFaction load_plugin_faction(const std::vector<std::string>& paths, FormId id);

static_assert(sizeof(FormId) == 4, "Plugin FormIDs remain 32-bit serialized identifiers");

struct PluginFormResolution
{
    FormId formId = 0;
    std::string owner;
    std::string error;
};

// Resolve a record ID from the last plugin in an explicit, masters-first order.
PluginFormResolution resolve_plugin_form_id(const std::vector<std::string>& paths, FormId fileLocalId);

struct LoadedFormMatch
{
    std::string plugin;
    PluginRecord record;
};

struct LoadedFormLookup
{
    // Matches are in load order. The last match takes precedence.
    std::vector<LoadedFormMatch> matches;
    std::string error;
};

LoadedFormLookup find_loaded_form(const std::vector<std::string>& paths, FormId loadOrderId);

struct LoadedFormRegistryResult
{
    std::size_t liveCount = 0;
    // Records whose FormID was already live when a later plugin defined it again.
    std::size_t overrides = 0;
    std::optional<LoadedFormMatch> winner;
    std::string error;
    std::size_t winnerSource = 0;
};

LoadedFormRegistryResult index_loaded_forms(const std::vector<std::string>& paths, FormId requested);
