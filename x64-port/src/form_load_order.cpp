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

// TESForm::SetInitializationState (iFormFlags & 0x8). ConstructObject's partial path clears it explicitly; that and
// SetAltered are the only flag changes the partial path makes, because it returns before TESFile::LoadForm.
constexpr std::uint32_t kFormInitializedFlag = 0x8;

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

            // 1. ConstructObject resolves the live table first, guarded by abNoExistingForms, and refuses a differing
            // type before it looks at the record's flags. A partial or deleted record still needs a live form of the
            // right type, but never a decodable payload to find it.
            auto* live = looks_up_existing_form(slot, id) ? registry.find(id) : nullptr;
            if (live && live->form_type() != TESObjectSTAT::kFormType)
            {
                ++stats.typeMismatches;
                continue;
            }

            // The flag word LoadForm would install. Branch 3 strips 0x4000 from this copy, mirroring the engine's
            // in-place clear of the file's record header.
            auto recordFlags = record.flags;

            // 2. bPartialForm: a live form, the 0x4000 bit, and a file that is not a master without masters. The
            // function returns before LoadForm, so nothing is cleared, reloaded or copied wholesale from the record.
            if (live && (recordFlags & kFormTemporaryFlag) != 0 && (!fileIsMaster || !masterSlots[slot].empty()))
            {
                // Flags start at the live word, so the master bit is preserved; the initialization bit is cleared
                // and the active file's altered bit is the only bit added. 0x4000 never enters iFormFlags.
                auto flags = live->form_flags() & ~kFormInitializedFlag;
                flags |= kFormAlteredFlag;
                const auto handle = registry.handle_of(id);
                if (!handle || !registry.set_flags(*handle, flags))
                {
                    ++stats.failed;
                    if (stats.firstError.empty())
                        stats.firstError = "partial flag merge refused";
                    continue;
                }
                // SetFile appends the file to the source list, which is slot 1 in the port.
                live->set_source_file(1, static_cast<std::uint8_t>(slot));
                ++stats.partial;
                continue;
            }

            // 3. "Partial form found with no matching original data." The compared high byte is the resolved one:
            // TESFile::ReadFormHeader rewrites GetFormID before ConstructObject ever sees it.
            if (!live && (recordFlags & kFormTemporaryFlag) != 0)
            {
                if ((id >> 24) != slot)
                {
                    ++stats.failed;
                    if (stats.firstError.empty())
                        stats.firstError = "partial form with no matching original data";
                    continue;
                }
                // It originated in this file, so the bit is erroneous: clear it and load the record normally.
                recordFlags &= ~kFormTemporaryFlag;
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

            // TESFile::LoadForm copies the record word, then the handler re-derives the master bit and marks the form
            // altered for an active file. A deleted record's word already carries 0x20, so nothing extra is marked.
            const bool deleted = (recordFlags & kFormDeletedFlag) != 0;
            const bool wasMaster = live && (live->form_flags() & kFormMasterFlag) != 0;
            const auto flags = loaded_form_flags(recordFlags, wasMaster, fileIsMaster, true);

            // 4. A live form is overridden in place, including a deleted one: the payload still runs, only the clear
            // step is skipped, because ConstructObject clears only when 0x20 is absent.
            if (live)
            {
                const auto handle = registry.handle_of(id);
                const FormOverride ops{deleted ? nullptr : &clear_stat, &reload_stat};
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
                if (deleted)
                    ++stats.deleted;
                else
                    ++stats.overrides;
                continue;
            }

            // 5. No live form: create it with the (possibly 0x4000-cleared) record word.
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
