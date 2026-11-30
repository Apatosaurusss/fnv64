#include "form_load_order.hpp"

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <unordered_map>

#include "form_load.hpp"
#include "plugin_header.hpp"
#include "tes_object_stat.hpp"

namespace
{
std::string folded(std::string_view text)
{
    std::string result(text);
    for (char& c : result)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return result;
}

// The record decoded, waiting for the arena block the registry is about to hand out.
struct StatJob
{
    StatFields fields;
};

FormBase* make_stat(void* memory, void* user)
{
    auto* job = static_cast<StatJob*>(user);
    return new (memory) TESObjectSTAT(std::move(job->fields));
}

void clear_stat(FormBase* form)
{
    static_cast<TESObjectSTAT*>(form)->reset();
}

void reload_stat(FormBase* form, void* user)
{
    static_cast<TESObjectSTAT*>(form)->assign(static_cast<StatJob*>(user)->fields);
}
} // namespace

FormId resolve_record_id(std::size_t slot, const std::vector<std::size_t>& masterSlots, FormId fileLocalId) noexcept
{
    const auto local = fileLocalId & 0x00ffffffu;
    // TESDataHandler::ConstructObject passes abNoExistingForms for the first compiled file, and the engine's
    // IsReservedFormID gives ids 1..0x7ff the first file's compile index whatever the high byte said.
    if (local != 0 && local <= 0x7ff)
        return local;
    const auto high = static_cast<std::size_t>(fileLocalId >> 24);
    const auto owner = high < masterSlots.size() ? masterSlots[high] : slot;
    return (static_cast<FormId>(owner) << 24) | local;
}

bool looks_up_existing_form(std::size_t slot, FormId resolvedId) noexcept
{
    if (slot != 0)
        return true;
    const auto local = resolvedId & 0x00ffffffu;
    return local != 0 && local <= 0x7ff;
}

StatLoadStats load_order_stats(FormRegistry& registry, const std::vector<std::string>& pluginPaths)
{
    StatLoadStats stats;
    if (pluginPaths.empty() || pluginPaths.size() > 255)
    {
        stats.error = "A load order needs 1 to 255 plugins";
        return stats;
    }

    std::vector<PluginHeader> headers;
    std::vector<std::vector<std::size_t>> masterSlots;
    std::unordered_map<std::string, std::size_t> slots;

    for (std::size_t slot = 0; slot < pluginPaths.size(); ++slot)
    {
        const auto header = read_plugin_header(pluginPaths[slot]);
        if (!header.valid)
        {
            stats.error = pluginPaths[slot] + ": " + header.error;
            return stats;
        }
        const auto name = folded(std::filesystem::u8path(pluginPaths[slot]).filename().string());
        if (slots.count(name) != 0)
        {
            stats.error = pluginPaths[slot] + ": duplicate plugin name in the load order";
            return stats;
        }

        std::vector<std::size_t> masters;
        masters.reserve(header.header.masters.size());
        for (const auto& master : header.header.masters)
        {
            const auto found = slots.find(folded(master.name));
            if (found == slots.end())
            {
                stats.error = pluginPaths[slot] + ": missing master " + master.name;
                return stats;
            }
            masters.push_back(found->second);
        }
        slots.emplace(name, slot);
        headers.push_back(header.header);
        masterSlots.push_back(std::move(masters));
    }

    stats.plugins = pluginPaths.size();
    for (std::size_t slot = 0; slot < pluginPaths.size(); ++slot)
    {
        const bool fileIsMaster = (headers[slot].recordFlags & kFormMasterFlag) != 0;
        auto index = index_plugin(pluginPaths[slot]);
        if (!index.error.empty())
        {
            stats.error = pluginPaths[slot] + ": " + index.error;
            return stats;
        }

        // ConstructObjectList walks the file physically; the index is sorted by FormID for lookup, not by load order.
        auto records = std::move(index.records);
        std::sort(records.begin(), records.end(), [](const PluginRecord& left, const PluginRecord& right) {
            return left.payloadOffset < right.payloadOffset;
        });

        for (const auto& record : records)
        {
            if (std::string_view(record.type.data(), record.type.size()) != "STAT")
                continue;
            ++stats.records;

            // TESForm::IsReservedFormID (0x0047c8xx family) tests only the masked local id: 1..0x7ff is reserved in
            // every file, whatever the plugin's own index is. The high byte must not enter the test.
            const auto local = record.formId & 0x00ffffffu;
            if (local != 0 && local <= 0x7ff)
                ++stats.reservedIds;
            const auto id = resolve_record_id(slot, masterSlots[slot], record.formId);

            // ConstructObject consults the live table before LoadForm runs, so a deleted or partial record does not
            // need a decodable payload.
            const auto live = looks_up_existing_form(slot, id) ? registry.find(id) : nullptr;
            if (live && (record.flags & (kFormDeletedFlag | kFormTemporaryFlag)) != 0)
            {
                if (live->form_type() != TESObjectSTAT::kFormType)
                {
                    ++stats.typeMismatches;
                    continue;
                }
                const auto handle = registry.handle_of(id);
                if (!handle)
                {
                    ++stats.failed;
                    if (stats.firstError.empty())
                        stats.firstError = "record lost its handle";
                    continue;
                }
                if ((record.flags & kFormDeletedFlag) != 0)
                {
                    if (!registry.mark_deleted(*handle))
                    {
                        ++stats.failed;
                        if (stats.firstError.empty())
                            stats.firstError = "deletion mark refused";
                        continue;
                    }
                    ++stats.deleted;
                    continue;
                }
                // 0x4000 carries only a flag update: merge into the existing word, never clear or reload.
                const bool wasMaster = (live->form_flags() & kFormMasterFlag) != 0;
                const auto flags = loaded_form_flags(live->form_flags() | record.flags, wasMaster, fileIsMaster, true);
                if (!registry.set_flags(*handle, flags))
                {
                    ++stats.failed;
                    if (stats.firstError.empty())
                        stats.firstError = "partial flag merge refused";
                    continue;
                }
                ++stats.partial;
                continue;
            }

            const auto payload = read_plugin_record(pluginPaths[slot], record);
            if (!payload.error.empty())
            {
                ++stats.failed;
                if (stats.firstError.empty())
                    stats.firstError = payload.error;
                continue;
            }
            auto fields = decode_stat(payload.bytes.data(), payload.bytes.size());
            if (!fields.error.empty())
            {
                ++stats.failed;
                if (stats.firstError.empty())
                    stats.firstError = fields.error;
                continue;
            }
            const auto editorId = fields.editorId;
            StatJob job{std::move(fields)};

            // The live form (if any) was resolved above, before the payload read.
            if (live)
            {
                // ConstructObject refuses a differing type before it touches the old object.
                if (live->form_type() != TESObjectSTAT::kFormType)
                {
                    ++stats.typeMismatches;
                    continue;
                }
                const auto handle = registry.handle_of(id);
                const bool wasMaster = (live->form_flags() & kFormMasterFlag) != 0;
                const auto flags = loaded_form_flags(record.flags, wasMaster, fileIsMaster, true);
                const FormOverride ops{&clear_stat, &reload_stat};
                if (!handle || !registry.override_form(*handle, TESObjectSTAT::kFormType, flags, ops, &job))
                {
                    ++stats.failed;
                    if (stats.firstError.empty())
                        stats.firstError = "override refused";
                    continue;
                }
                // An override leaves the editor-ID map alone unless the later record brings a new EDID.
                if (!editorId.empty())
                    registry.set_editor_id(*handle, editorId);
                live->set_source_file(1, static_cast<std::uint8_t>(slot));
                ++stats.overrides;
                continue;
            }

            const auto flags = loaded_form_flags(record.flags, false, fileIsMaster, true);
            const auto handle = registry.create(id, TESObjectSTAT::kFormType, flags, sizeof(TESObjectSTAT), &make_stat, &job);
            if (handle == kInvalidHandle)
            {
                ++stats.failed;
                if (stats.firstError.empty())
                    stats.firstError = "registry refused a stat";
                continue;
            }
            registry.get(handle)->set_source_file(0, static_cast<std::uint8_t>(slot));
            if (!editorId.empty())
                registry.set_editor_id(handle, editorId);
            ++stats.created;
        }
    }
    return stats;
}
