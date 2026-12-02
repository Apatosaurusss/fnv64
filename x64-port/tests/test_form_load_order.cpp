#include "form_load_order.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "form_load.hpp"
#include "tes_object_stat.hpp"

TEST_CASE(resolve_record_id_maps_masters_self_and_reserved_ids)
{
    // A plugin in slot 3 whose masters are slots 0 and 1, as FalloutNV.esm + a DLC would be.
    const std::vector<std::size_t> masters{0, 1};

    CHECK_EQ(resolve_record_id(3, masters, 0x00001000), 0x00001000u);   // master 0 -> slot 0
    CHECK_EQ(resolve_record_id(3, masters, 0x01001000), 0x01001000u);   // master 1 -> slot 1
    CHECK_EQ(resolve_record_id(3, masters, 0x02001000), 0x03001000u);   // high byte == master count: the plugin
    CHECK_EQ(resolve_record_id(3, masters, 0x05001000), 0x03001000u);   // past the list: the plugin
    CHECK_EQ(resolve_record_id(3, masters, 0x020007ff), 0x000007ffu);   // reserved 1..0x7ff: first file
    CHECK_EQ(resolve_record_id(3, masters, 0x010007ff), 0x000007ffu);

    // Local id 0 is not reserved, and a high byte naming a master still applies.
    CHECK_EQ(resolve_record_id(3, masters, 0x02000000), 0x03000000u);
    CHECK_EQ(resolve_record_id(3, masters, 0x01000000), 0x01000000u);
}

TEST_CASE(first_file_looks_up_only_reserved_ids)
{
    // ConstructObject's guard: abNoExistingForms is true only for the first compiled file, so slot 0 consults the live
    // table only for the reserved 1..0x7ff range. Every later file always looks up and can override.
    CHECK(looks_up_existing_form(0, 0x00000012u));
    CHECK(looks_up_existing_form(0, 0x000007ffu));
    CHECK_EQ(looks_up_existing_form(0, 0x00000800u), false);
    CHECK_EQ(looks_up_existing_form(0, 0x00001234u), false);
    CHECK_EQ(looks_up_existing_form(0, 0u), false);       // local id 0 is not reserved
    CHECK(looks_up_existing_form(1, 0x01001234u));
    CHECK(looks_up_existing_form(1, 0x00001234u));
}

TEST_CASE(resolve_record_id_with_no_masters_uses_the_plugin_slot)
{
    const std::vector<std::size_t> none;
    CHECK_EQ(resolve_record_id(0, none, 0x00001234), 0x00001234u);
    CHECK_EQ(resolve_record_id(2, none, 0x05001234), 0x02001234u);
}

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xff));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>((value >> shift) & 0xff));
}

void put_u64(std::vector<std::uint8_t>& out, std::uint64_t value)
{
    put_u32(out, static_cast<std::uint32_t>(value & 0xffffffffu));
    put_u32(out, static_cast<std::uint32_t>(value >> 32));
}

void add_subrecord(std::vector<std::uint8_t>& out, const char* tag, const void* data, std::size_t size)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(size));
    const auto* bytes = static_cast<const std::uint8_t*>(data);
    out.insert(out.end(), bytes, bytes + size);
}

// A NUL-terminated string subrecord, which is how EDID and MAST are stored.
void add_text(std::vector<std::uint8_t>& out, const char* tag, std::string_view text)
{
    add_subrecord(out, tag, text.data(), text.size() + 1);
}

// The parts of a STAT record these cases observe. OBND is left out: a truncated one makes the payload undecodable.
std::vector<std::uint8_t> stat_payload(std::string_view editorId, std::string_view model)
{
    std::vector<std::uint8_t> payload;
    if (!editorId.empty())
        add_text(payload, "EDID", editorId);
    add_text(payload, "MODL", model);
    return payload;
}

void add_record(std::vector<std::uint8_t>& out, const char* type, FormId id, std::uint32_t flags,
                const std::vector<std::uint8_t>& payload)
{
    out.insert(out.end(), type, type + 4);
    put_u32(out, static_cast<std::uint32_t>(payload.size()));
    put_u32(out, flags);
    put_u32(out, id);
    // The 24-byte header carries a version and an unknown word after the FormID; both are irrelevant here.
    put_u32(out, 0);
    put_u32(out, 0);
    out.insert(out.end(), payload.begin(), payload.end());
}

struct StatRecord
{
    FormId formId = 0;
    std::uint32_t flags = 0;
    std::vector<std::uint8_t> payload;
};

// Generates throwaway plugins in the system temp directory and removes them when the case ends.
class PluginSet
{
public:
    PluginSet() = default;
    PluginSet(const PluginSet&) = delete;
    PluginSet& operator=(const PluginSet&) = delete;
    ~PluginSet()
    {
        for (const auto& path : paths_)
        {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
    }

    // A minimal TES4 (HEDR plus optional MAST/DATA pairs) followed by top-level STAT records, the shape both
    // read_plugin_header and index_plugin accept.
    std::string write(const char* name, bool master, std::initializer_list<const char*> masters,
                      std::initializer_list<StatRecord> records)
    {
        std::vector<std::uint8_t> header;
        const float version = 0.94f;
        std::uint32_t versionBits = 0;
        std::memcpy(&versionBits, &version, sizeof(versionBits));
        std::vector<std::uint8_t> hedr;
        put_u32(hedr, versionBits);
        put_u32(hedr, static_cast<std::uint32_t>(records.size()));
        put_u32(hedr, 0);
        add_subrecord(header, "HEDR", hedr.data(), hedr.size());
        for (const char* masterName : masters)
        {
            add_text(header, "MAST", masterName);
            std::vector<std::uint8_t> size;
            put_u64(size, 0);
            add_subrecord(header, "DATA", size.data(), size.size());
        }

        std::vector<std::uint8_t> bytes;
        add_record(bytes, "TES4", 0, master ? kFormMasterFlag : 0u, header);
        for (const auto& record : records)
            add_record(bytes, "STAT", record.formId, record.flags, record.payload);

        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        output.close();
        paths_.push_back(path);
        return path.string();
    }

private:
    std::vector<std::filesystem::path> paths_;
};
} // namespace

TEST_CASE(partial_record_merges_flags_into_the_live_form_without_reading_the_payload)
{
    // ConstructObject returns before LoadForm when 0x4000 meets a live form, so the record's payload is never decoded.
    // The patch payload here cannot decode, which is the assertion that the early return happened.
    PluginSet plugins;
    const auto base = plugins.write("fnv64-partial-base.esm", true, {},
                                    {{0x00001000, 0x00000008, stat_payload("BaseStat", "meshes/base.nif")}});
    const std::uint8_t shortBounds[4] = {};
    std::vector<std::uint8_t> broken;
    add_subrecord(broken, "OBND", shortBounds, sizeof(shortBounds));
    const auto patch = plugins.write("fnv64-partial-patch.esp", false, {"fnv64-partial-base.esm"},
                                     {{0x00001000, 0x00004000, broken}});

    FormRegistry registry;
    const auto stats = load_order_stats(registry, {base, patch});

    CHECK_EQ(stats.records, 2u);
    CHECK_EQ(stats.created, 1u);
    CHECK_EQ(stats.partial, 1u);
    CHECK_EQ(stats.overrides, 0u);
    CHECK_EQ(stats.deleted, 0u);
    CHECK_EQ(stats.failed, 0u);

    auto* stat = registry.find_as<TESObjectSTAT>(0x00001000);
    CHECK(stat != nullptr);
    // No clear and no reload: the first record's data survives and the editor-ID map is untouched.
    CHECK_EQ(stat->model(), std::string("meshes/base.nif"));
    CHECK_EQ(registry.find_by_editor_id("BaseStat"), stat);
    // Live flags were 0xB (master 0x1, altered 0x2, initialized 0x8). The merge drops 0x8 and adds nothing but the
    // altered bit, and it never copies the record's 0x4000 into the word.
    CHECK_EQ(stat->form_flags(), 0x00000003u);
    CHECK_EQ(stat->source_file(0), 0u);
    CHECK_EQ(stat->source_file(1), 1u);
}

TEST_CASE(partial_record_without_a_live_form_clears_the_bit_or_fails_on_the_high_byte)
{
    PluginSet plugins;
    const auto base = plugins.write("fnv64-orphan-base.esm", true, {}, {});
    // High byte 1 is this file's compile index: the 0x4000 bit is erroneous and is cleared, so the record loads.
    // High byte 0 names the master, which has no such form: the record fails.
    const auto patch = plugins.write("fnv64-orphan-patch.esp", false, {"fnv64-orphan-base.esm"},
                                     {{0x01002000, 0x00004000, stat_payload("SelfPartial", "meshes/self.nif")},
                                      {0x00003000, 0x00004000, stat_payload("ForeignPartial", "meshes/foreign.nif")}});

    FormRegistry registry;
    const auto stats = load_order_stats(registry, {base, patch});

    CHECK_EQ(stats.records, 2u);
    CHECK_EQ(stats.created, 1u);
    CHECK_EQ(stats.partial, 0u);
    CHECK_EQ(stats.failed, 1u);
    CHECK(!stats.firstError.empty());

    auto* self = registry.find_as<TESObjectSTAT>(0x01002000);
    CHECK(self != nullptr);
    CHECK_EQ(self->model(), std::string("meshes/self.nif"));
    CHECK_EQ(registry.find_by_editor_id("SelfPartial"), self);
    // The cleared record word, plus the altered bit; 0x4000 must not survive into the live form.
    CHECK_EQ(self->form_flags(), 0x00000002u);

    CHECK(registry.find(0x00003000) == nullptr);
    CHECK(registry.find_by_editor_id("ForeignPartial") == nullptr);
}

TEST_CASE(deleted_record_with_a_payload_overrides_the_live_form_without_a_clear)
{
    // 0x20 does not short-circuit: ConstructObject only skips the clear step, then LoadForm applies the payload. The
    // record word itself carries the deleted bit, so no separate mark_deleted is made and the form stays resolvable.
    PluginSet plugins;
    const auto base = plugins.write("fnv64-deleted-base.esm", true, {},
                                    {{0x00001000, 0x00000000, stat_payload("OldStat", "meshes/old.nif")}});
    const auto patch = plugins.write("fnv64-deleted-patch.esp", false, {"fnv64-deleted-base.esm"},
                                     {{0x00001000, 0x00000020, stat_payload("DeletedStat", "meshes/new.nif")}});

    FormRegistry registry;
    const auto stats = load_order_stats(registry, {base, patch});

    CHECK_EQ(stats.records, 2u);
    CHECK_EQ(stats.created, 1u);
    CHECK_EQ(stats.deleted, 1u);
    CHECK_EQ(stats.overrides, 0u);
    CHECK_EQ(stats.partial, 0u);
    CHECK_EQ(stats.failed, 0u);

    auto* stat = registry.find_as<TESObjectSTAT>(0x00001000);
    CHECK(stat != nullptr);
    CHECK_EQ(stat->form_id(), 0x00001000u);
    // The payload ran: the model changed and the later EDID replaced the first one in the map.
    CHECK_EQ(stat->model(), std::string("meshes/new.nif"));
    CHECK_EQ(registry.find_by_editor_id("DeletedStat"), stat);
    CHECK(registry.find_by_editor_id("OldStat") == nullptr);
    // 0x20 comes from the record word; the master bit is kept from the live form and the altered bit is added.
    CHECK_EQ(stat->form_flags(), 0x00000023u);
    CHECK_EQ(stat->source_file(1), 1u);
}

