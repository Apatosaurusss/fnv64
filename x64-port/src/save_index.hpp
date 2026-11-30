#pragma once

#include "plugin_header.hpp"

#include <optional>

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
    SaveChangeForm form;
    std::vector<std::uint8_t> bytes;
};

struct SaveChangePayloads
{
    std::vector<SaveChangePayload> changes;
    std::string error;
};

// Reads matching payloads in file order. The byte budget is shared by every match.
SaveChangePayloads read_save_change_payloads(const std::string& path, FormId savedFormId, std::size_t byteBudget);

// A map value is a 23-bit index, zero for null, or a created FormID.
std::optional<PackedSaveRef> pack_save_ref(std::uint32_t mapValue);
SaveFormRemap resolve_saved_ref(const std::string& path, PackedSaveRef bytes);

// The input ID uses the save's plugin order. The output uses the supplied order.
SaveFormRemap remap_save_form(const SaveIndex& save, const std::vector<std::string>& activePlugins,
                             FormId savedFormId);
