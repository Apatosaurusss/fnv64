#pragma once

#include <cstdint>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

using FormId = std::uint32_t;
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

struct LoadedFormRecord
{
    FormId resolvedId;
    std::size_t sourceSlot;
    PluginRecord record;
};

struct LoadedFormPayload
{
    LoadedFormRecord source{};
    std::string sourcePath;
    std::vector<std::uint8_t> bytes;
    // Offsets are relative to bytes, including after copies and moves of this result.
    std::vector<PluginSubrecord> fields;
    std::string error;
};

struct LoadedFormCatalog
{
    // Paths are owned and stored once, in load order.
    std::vector<std::string> sourcePaths;
    // Sorted by resolved ID, then source slot and on-disk position.
    std::vector<LoadedFormRecord> records;
    std::string error;

    // The pointer remains valid while the catalog is alive and its records are unchanged.
    const LoadedFormRecord* winner(FormId id) const;
    LoadedFormPayload read_winner(FormId id) const;

    // Applies the same file-local ID rules as the record index using the source plugin's master order.
    std::optional<FormId> resolve_file_form_id(std::size_t sourceSlot, FormId fileLocalId) const;

private:
    friend LoadedFormCatalog index_loaded_forms(const std::vector<std::string>& paths);
    std::vector<std::vector<std::size_t>> masterSlots_;
};

// Indexes metadata only. Payloads can be read later from an unchanged source plugin.
LoadedFormCatalog index_loaded_forms(const std::vector<std::string>& paths);
