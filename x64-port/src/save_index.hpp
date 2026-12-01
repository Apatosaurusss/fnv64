#pragma once

#include "plugin_header.hpp"
#include "tes_object_refr.hpp"

#include <optional>
#include <unordered_map>

class TESFaction;

struct SaveIndex
{
    std::vector<std::string> plugins;
    PluginOffset formTableOffset = 0;
    PluginOffset locationFieldsEnd = 0;
    PluginOffset changeFormsOffset = 0;
    PluginOffset changeFormsEnd = 0;
    std::uint32_t formCount = 0;
    std::uint32_t changeFormCount = 0;
    std::optional<FormId> selectedFormId;
    std::string error;
};

SaveIndex inspect_save_index(const std::string& path, std::optional<std::uint32_t> entryIndex = {});

struct SaveFormRemap
{
    std::optional<FormId> formId;
    std::string error;
};

using PackedSaveRef = std::array<std::uint8_t, 3>;

// Portable model of BGSSaveLoadFormIDMap::AddFormID / GetFormID. The caller supplies the result of
// TESDataHandler::FormIDExists so this map has no dependency on engine globals or 32-bit object layouts.
class SaveNumericIdMap
{
  public:
    explicit SaveNumericIdMap(bool zeroFormExists = false) { reset(zeroFormExists); }

    // Reset as the game does: clear both maps, reset the next index, then register null FormID zero.
    void reset(bool zeroFormExists = false);

    // Existing forms keep their FormID as the numeric ID. Other forms get a stable insertion-order index.
    // Returns empty only if the 23-bit ordinary index space is exhausted by the created-ID marker.
    std::optional<std::uint32_t> add_form_id(FormId formId, bool formIdExists);

    // Resolve a saved numeric ID by the same direct-ID-first rule as GetFormID.
    std::optional<FormId> get_form_id(std::uint32_t numericId, bool formIdExists) const;

  private:
    std::unordered_map<FormId, std::uint32_t> formToNumericId_;
    std::unordered_map<std::uint32_t, FormId> numericIdToForm_;
    std::uint32_t nextIndex_ = 0;
};

struct SavedReference
{
    SaveIndex index;
    std::optional<FormId> formId;
};

struct SavedReferenceBatch
{
    SaveIndex index;
    std::vector<FormId> formIds;
    std::string error;
};

struct SaveChangeForm
{
    PluginOffset payloadOffset;
    std::uint32_t payloadSize;
    std::uint32_t changeFlags;
    PackedSaveRef reference;
    std::uint8_t type;
    std::uint8_t version;
    std::uint8_t lengthWidth;
};

struct EncodedSaveChangeHeader
{
    std::array<std::uint8_t, 13> bytes{};
    std::size_t size = 0;
};

// Returns size zero if the fields cannot be represented in their wire widths.
EncodedSaveChangeHeader encode_save_change_header(const SaveChangeForm& form);

struct SaveChangeIndex
{
    std::vector<SaveChangeForm> forms;
    std::string error;
};

SaveChangeIndex index_save_changes(const std::string& path, bool verifyEncodedHeaders = false);
SaveChangeIndex find_save_changes(const std::string& path, FormId savedFormId);

struct SaveChangePayload
{
    SaveChangeForm header;
    std::vector<std::uint8_t> bytes;
};

struct SaveChangePayloadResult
{
    std::vector<SaveChangePayload> changes;
    std::string error;
};

SaveChangePayloadResult read_save_change_payloads(const std::string& path, FormId savedFormId);

// The caller positions the cursor at the TESForm::LoadGame portion of the payload.
// On a truncated flags field, the cursor and destination flags are unchanged.
bool apply_saved_base_form_flags(const SaveChangePayload& change, std::size_t& cursor,
                                 bool isReference, std::uint32_t& formFlags);

std::optional<std::uint32_t> read_saved_element_count(const SaveChangePayload& change, std::size_t& cursor);

struct SavedFactionReaction
{
    PackedSaveRef target;
    std::int32_t reaction;
    std::int32_t fightReaction;
};

// Success with no value means the reaction list was not changed.
struct SavedFactionReactions
{
    std::optional<std::vector<SavedFactionReaction>> reactions;
    std::string error;
};

SavedFactionReactions read_saved_faction_reactions(const SaveChangePayload& change, std::size_t& cursor);
// Reconstructs the wire order from the decoded list order.
std::optional<std::vector<std::uint8_t>> reencode_saved_faction_reactions(
    const std::vector<SavedFactionReaction>& reactions, unsigned countWidth = 0);

constexpr std::uint8_t kFactionChangeType = 34;
struct SavedFactionChange
{
    std::optional<std::uint32_t> baseFlagBits;
    std::optional<std::uint32_t> rawBaseFlags;
    std::optional<std::vector<SavedFactionReaction>> reactions;
    std::optional<std::uint32_t> factionFlags;
    std::optional<std::array<std::int32_t, 2>> crimeCounts;
    std::string error;
    unsigned reactionCountWidth = 0;
};

SavedFactionChange decode_saved_faction_change(const SaveChangePayload& change);
std::optional<std::vector<std::uint8_t>> reencode_saved_faction_change(const SavedFactionChange& change);

struct SavedFactionVerification
{
    std::size_t count = 0;
    std::size_t payloadBytes = 0;
    std::string error;
};

SavedFactionVerification verify_saved_faction_changes(const std::string& path);

struct RestoredFaction
{
    LoadedFaction state;
    FormId formId = 0; // remapped active-load-order ID
    std::optional<std::array<std::int32_t, 2>> crimeCounts;
    std::size_t changesApplied = 0;
    std::string error;
};

RestoredFaction restore_saved_faction(const std::string& savePath, FormId savedId,
                                     const std::vector<std::string>& activePaths);
// Applies a fully restored FACT to its matching, already plugin-loaded x64 form.
bool apply_restored_faction(TESFaction& form, const RestoredFaction& restored);

constexpr std::uint8_t kReferenceChangeType = 0;
struct SavedReferenceChange
{
    RefrSaveState state;
    std::string error;
};

SavedReferenceChange decode_saved_reference_change(const SaveChangePayload& change);

struct RestoredReference
{
    FormId formId = 0;
    RefrSaveState state;
    std::size_t changesApplied = 0;
    std::string error;
};

RestoredReference restore_saved_reference(const std::string& savePath, FormId savedId,
                                          const std::vector<std::string>& activePaths);
// Applies the currently supported base-flag and scale payloads to the matching live reference.
bool apply_restored_reference(TESObjectREFR& form, const RestoredReference& restored);

// A map value is a 23-bit index, zero for null, or a created FormID.
std::optional<PackedSaveRef> pack_save_ref(std::uint32_t mapValue);
SavedReference inspect_saved_reference(const std::string& path, PackedSaveRef bytes);
SavedReferenceBatch resolve_saved_references(const std::string& path, const std::vector<PackedSaveRef>& refs);
SaveFormRemap resolve_saved_ref(const std::string& path, PackedSaveRef bytes);

// The input ID uses the save's plugin order. The output uses the supplied order.
SaveFormRemap remap_save_form(const SaveIndex& save, const std::vector<std::string>& activePlugins,
                             FormId savedFormId);

struct SaveFormRemapBatch
{
    std::vector<FormId> formIds;
    std::string error;
};

SaveFormRemapBatch remap_save_forms(const SaveIndex& save, const std::vector<std::string>& activePlugins,
                                   const std::vector<FormId>& savedFormIds);
