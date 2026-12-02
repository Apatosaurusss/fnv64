#include "form_factory.hpp"
#include "tes_debris.hpp"
#include "test_support.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

// One DATA entry: u8 chance, the model path C string, then the optional u8 flags.
std::vector<std::uint8_t> debris_entry(std::uint8_t chance, const char* path, bool withFlags,
                                       std::uint8_t flags)
{
    std::vector<std::uint8_t> data;
    data.push_back(chance);
    data.insert(data.end(), path, path + std::strlen(path) + 1);
    if (withFlags)
        data.push_back(flags);
    return data;
}
} // namespace

TEST_CASE(decode_debris_reads_editor_id_and_data_entries)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("MyDebris"));

    // BGSDebris has no bound-data member; the 12-byte OBND is read and dropped.
    put_tag(payload, "OBND", std::vector<std::uint8_t>(12, 0));

    // Lower chance is inserted first on disk, but DebrisSortFunction puts the greater chance first.
    put_tag(payload, "DATA", debris_entry(25, "Debris\\wood.nif", true, 1));
    put_tag(payload, "DATA", debris_entry(75, "Debris\\metal.nif", false, 0));

    // MODL is FileEntryList model data, 24 bytes per texture entry; it must not add or change debris entries.
    put_tag(payload, "MODL", std::vector<std::uint8_t>(48, 0x5a));

    // No case in BGSDebris::Load, so this must not disturb the decoded values.
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(3, 0xaa));

    const auto fields = decode_debris(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("MyDebris"));
    CHECK_EQ(fields.models.size(), 2u);

    CHECK_EQ(fields.models[0].chance, 75u);
    CHECK_EQ(fields.models[0].path, std::string("Debris\\metal.nif"));
    CHECK_EQ(fields.models[0].flags, 0u);   // no byte after the terminator -> zero-filled

    CHECK_EQ(fields.models[1].chance, 25u);
    CHECK_EQ(fields.models[1].path, std::string("Debris\\wood.nif"));
    CHECK_EQ(fields.models[1].flags, 1u);
}

TEST_CASE(decode_debris_zero_fills_short_data_chunks)
{
    std::vector<std::uint8_t> payload;

    // A path whose terminator is present but whose flags byte is missing: flags stays zero.
    put_tag(payload, "DATA", debris_entry(50, "a", false, 0));

    // A path with no terminator in the chunk: the whole remainder is the path and flags stays zero.
    std::vector<std::uint8_t> unterminated;
    unterminated.push_back(60);
    unterminated.push_back('b');
    put_tag(payload, "DATA", unterminated);

    // Only the chance byte: the zero-filled path is empty, so AddDebrisData refuses the entry.
    put_tag(payload, "DATA", std::vector<std::uint8_t>{70});

    // An empty chunk has no first byte and adds no entry.
    put_tag(payload, "DATA", std::vector<std::uint8_t>{});

    // A zero chance is refused even when the path is valid, and the trailing flags byte is still read.
    put_tag(payload, "DATA", debris_entry(0, "c", true, 9));

    // A short OBND zero-fills the 12-byte reader rather than failing.
    put_tag(payload, "OBND", std::vector<std::uint8_t>(3, 0x7f));

    const auto fields = decode_debris(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.models.size(), 2u);

    CHECK_EQ(fields.models[0].chance, 60u);
    CHECK_EQ(fields.models[0].path, std::string("b"));
    CHECK_EQ(fields.models[0].flags, 0u);

    CHECK_EQ(fields.models[1].chance, 50u);
    CHECK_EQ(fields.models[1].path, std::string("a"));
    CHECK_EQ(fields.models[1].flags, 0u);
}

TEST_CASE(decode_debris_sorts_equal_chances_by_path)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", debris_entry(50, "z.nif", true, 2));
    put_tag(payload, "DATA", debris_entry(50, "a.nif", true, 3));

    const auto fields = decode_debris(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.models.size(), 2u);
    CHECK_EQ(fields.models[0].path, std::string("a.nif"));
    CHECK_EQ(fields.models[0].flags, 3u);
    CHECK_EQ(fields.models[1].path, std::string("z.nif"));
    CHECK_EQ(fields.models[1].flags, 2u);
}

TEST_CASE(debris_defaults_are_an_empty_list)
{
    const auto fields = decode_debris(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK(fields.models.empty());

    BGSDebris form;
    CHECK_EQ(form.form_type(), 82u);
    CHECK(form.editor_id().empty());
    CHECK(form.data().empty());
}

TEST_CASE(debris_constructs_through_the_factory)
{
    register_debris_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryDebris"));
    put_tag(payload, "DATA", debris_entry(30, "Debris\\concrete.nif", true, 4));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(82, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 82u);

    auto* debris = static_cast<BGSDebris*>(form);
    CHECK_EQ(debris->editor_id(), std::string("FactoryDebris"));
    CHECK_EQ(debris->data().size(), 1u);
    CHECK_EQ(debris->data()[0].chance, 30u);
    CHECK_EQ(debris->data()[0].path, std::string("Debris\\concrete.nif"));
    CHECK_EQ(debris->data()[0].flags, 4u);
    form->~FormBase();
}

TEST_CASE(debris_factory_refuses_a_malformed_record)
{
    register_debris_form();

    // A DATA header that promises more bytes than the payload holds is broken subrecord framing.
    std::vector<std::uint8_t> payload;
    const char tag[] = "DATA";
    payload.insert(payload.end(), tag, tag + 4);
    put_u16(payload, 20);
    payload.push_back(1);
    payload.push_back('x');

    const auto fields = decode_debris(payload.data(), payload.size());
    CHECK(!fields.error.empty());

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(82, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(!std::string(error).empty());
}
