#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_registry.hpp"

// One file-local FormID resolved to its runtime value, as TESFile::ReadFormHeader (0x00472bc0) does it:
//
//   pMaster = GetMasterFile((id >> 24) + 1);          // high byte names a master, or the file itself
//   id = (pMaster ? pMaster->compileIndex : compileIndex) << 24 | (id & 0xffffff);
//   if (local != 0 && local <= 0x7ff) id &= 0xffffff; // reserved range belongs to the first loaded file
//
// masterSlots[i] is the compile index of the plugin's i-th master in MAST order. A high byte at or past the master count
// names the plugin itself.
FormId resolve_record_id(std::size_t slot, const std::vector<std::size_t>& masterSlots, FormId fileLocalId) noexcept;

// TESDataHandler::ConstructObject (0x00467bd0) guards its live-form lookup with
//     if (!abNoExistingForms || IsReservedFormID(file->GetFormID()))
// where abNoExistingForms is true only for the first compiled file (slot 0). So a first-file record looks up an existing
// form only in the reserved 1..0x7ff range; every record in every later file always looks up and can override.
bool looks_up_existing_form(std::size_t slot, FormId resolvedId) noexcept;

struct StatLoadStats
{
    std::size_t plugins = 0;
    std::size_t records = 0;
    std::size_t created = 0;
    std::size_t overrides = 0;
    std::size_t deleted = 0;
    std::size_t partial = 0;
    std::size_t failed = 0;
    std::size_t typeMismatches = 0;
    std::size_t reservedIds = 0;
    std::string firstError;
    std::string error;      // fatal: nothing was loaded
};

// Loads every STAT record from an ordered plugin list into one registry. Reproduces the engine's rules that matter for
// identity: compile index by position, hard failure on a missing master or duplicate file name, the reserved 1..0x7ff
// range, physical record order within a file, and an in-place override (same object, cleared and reloaded).
//
// The flag-only paths of ConstructObject are kept separate from that override:
//   - a 0x4000 record with a live form merges flags into the existing word (clear 0x8, OR 0x2, append source slot 1)
//     and returns before the payload is read;
//   - a 0x4000 record without a live form has the bit cleared when its resolved high byte is this file's compile index,
//     and fails the record otherwise;
//   - a 0x20 record with a live form still decodes its payload and overrides in place, skipping the clear step, because
//     the record word itself carries the deleted bit.
//
// Records are read in payloadOffset order because ConstructObjectList walks the file physically; PluginIndex sorts by
// FormID for lookup, which is not load order.
StatLoadStats load_order_stats(FormRegistry& registry, const std::vector<std::string>& pluginPaths);
