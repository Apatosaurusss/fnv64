#pragma once

#include <string>
#include <string_view>
#include <vector>

// Plugin and archive load order, as the engine builds it before any record is read.
//
// Reference: src/bssystem/archive.cpp `ArchiveManager::OpenMasterArchives` (0x00af4550) reads Plugins.txt and appends
// `<stem>.bsa` for each plugin that has one; src/fallout_shared/tesdatahandler.cpp (0x00463..) then globs
// `Data\<stem>*.bsa` for every compiled file whose master list is non-empty. The INI's `SArchiveList` is registered
// first, so a plugin archive loaded later overrides a core archive entry.

struct PluginListResult
{
    bool valid = false;
    // Active plugins in file order; comments, blank lines and CR/LF are removed.
    std::vector<std::string> plugins;
    std::string error;
};

// Parses Plugins.txt. `#` starts a comment. A leading `*` marks an entry active; if the file uses asterisks anywhere
// then only starred entries are active (a mod manager's format), otherwise every listed entry is (the engine's own).
PluginListResult parse_plugin_list(std::string_view text);

// The comma-separated list after `SArchiveList=` in an INI, or empty when the key is absent. Values are trimmed and
// empty entries dropped.
std::vector<std::string> parse_archive_list(std::string_view iniText);
std::vector<std::string> parse_archive_list_value(std::string_view value);

// One entry of the active plugin order. `hasMasters` is the reconstructed master list being non-empty, which is the
// engine's own test for "load this plugin's archives" — FalloutNV.esm has none, so it never globs `Fallout*.bsa`.
struct LoadOrderPlugin
{
    std::string name;
    bool hasMasters = false;
};

struct LoadOrderResult
{
    // Archive file names in load order: INI list first, then per-plugin archives, each only if present in Data.
    std::vector<std::string> archives;
    // INI archives that were not found in Data; the engine would fail to open them and carry on.
    std::vector<std::string> missing;
};

// Resolves the archive order from the INI list, the active plugins, and the `.bsa` names present in Data.
// Names are compared case-insensitively and each archive appears once, at its first position.
LoadOrderResult resolve_load_order(const std::vector<std::string>& iniArchives,
                                   const std::vector<LoadOrderPlugin>& plugins,
                                   const std::vector<std::string>& archivesInData);
