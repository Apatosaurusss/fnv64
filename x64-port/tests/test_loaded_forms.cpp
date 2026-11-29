#include "plugin_header.hpp"
#include "test_support.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace
{
using Bytes = std::vector<std::uint8_t>;

void append_number(Bytes& bytes, std::uint32_t value, unsigned width)
{
    for (unsigned i = 0; i < width; ++i)
        bytes.push_back(static_cast<std::uint8_t>(value >> (i * 8)));
}

void append_field(Bytes& bytes, std::string_view tag, const Bytes& value)
{
    bytes.insert(bytes.end(), tag.begin(), tag.end());
    append_number(bytes, static_cast<std::uint32_t>(value.size()), 2);
    bytes.insert(bytes.end(), value.begin(), value.end());
}

void append_record(Bytes& bytes, std::string_view tag, FormId id, const Bytes& payload)
{
    bytes.insert(bytes.end(), tag.begin(), tag.end());
    append_number(bytes, static_cast<std::uint32_t>(payload.size()), 4);
    append_number(bytes, 0, 4);
    append_number(bytes, id, 4);
    bytes.insert(bytes.end(), 8, 0);
    bytes.insert(bytes.end(), payload.begin(), payload.end());
}

struct PluginFixture
{
    std::filesystem::path directory = std::filesystem::temp_directory_path() /
        ("fnv64-catalog-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

    PluginFixture() { CHECK(std::filesystem::create_directory(directory)); }
    ~PluginFixture()
    {
        std::error_code ignored;
        std::filesystem::remove(directory / "Base.esm", ignored);
        std::filesystem::remove(directory / "Patch.esp", ignored);
        std::filesystem::remove(directory, ignored);
    }

    std::string write(const char* name, std::string_view master,
                      const std::vector<FormId>& ids)
    {
        Bytes payload;
        append_field(payload, "HEDR", Bytes(12));
        if (!master.empty())
        {
            Bytes title(master.begin(), master.end());
            title.push_back(0);
            append_field(payload, "MAST", title);
            append_field(payload, "DATA", Bytes(8));
        }
        Bytes file;
        append_record(file, "TES4", 0, payload);
        for (const auto id : ids)
            append_record(file, "TEST", id, {});
        const auto path = directory / name;
        std::ofstream output(path, std::ios::binary);
        output.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
        output.close();
        CHECK(static_cast<bool>(output));
        return path.u8string();
    }
};
}

TEST_CASE(loaded_form_catalog_owns_metadata_and_preserves_override_order)
{
    PluginFixture fixture;
    const auto base = fixture.write("Base.esm", "", {0x900, 0x800});
    const auto patch = fixture.write("Patch.esp", "base.esm", {0x800, 0x01000900, 0x800});
    const auto catalog = index_loaded_forms({base, patch});
    CHECK(catalog.error.empty());
    CHECK_EQ(catalog.records.size(), 5u);
    CHECK_EQ(catalog.sourcePaths[1], patch);
    CHECK_EQ(catalog.records.front().resolvedId, 0x800u);
    CHECK_EQ(catalog.records.front().sourceSlot, 0u);

    const auto* winner = catalog.winner(0x800);
    CHECK(winner != nullptr);
    CHECK_EQ(winner->sourceSlot, 1u);
    CHECK_EQ(winner->record.payloadOffset, catalog.records[1].record.payloadOffset + 48);

    const auto matches = find_loaded_form({base, patch}, 0x800);
    CHECK(matches.error.empty());
    CHECK_EQ(matches.matches.size(), 3u);
    CHECK_EQ(winner->record.payloadOffset, matches.matches.back().record.payloadOffset);
    CHECK(catalog.winner(0x901) == nullptr);
    CHECK(catalog.winner(0x01000900) != nullptr);
}

TEST_CASE(loaded_form_catalog_discards_partial_results_for_missing_masters)
{
    PluginFixture fixture;
    const auto base = fixture.write("Base.esm", "", {0x800});
    const auto patch = fixture.write("Patch.esp", "Missing.esm", {0x800});
    const auto catalog = index_loaded_forms({base, patch});
    CHECK(catalog.error.find("Missing.esm") != std::string::npos);
    CHECK(catalog.records.empty());
    CHECK(catalog.sourcePaths.empty());
    CHECK(index_loaded_forms({}).winner(0x800) == nullptr);
}
