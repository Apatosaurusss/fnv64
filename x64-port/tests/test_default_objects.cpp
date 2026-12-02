#include "form_factory.hpp"
#include "tes_default_objects.hpp"
#include "test_support.hpp"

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

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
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

std::vector<std::uint8_t> words(const std::vector<std::uint32_t>& ids)
{
    std::vector<std::uint8_t> data;
    for (const auto id : ids)
        put_u32(data, id);
    return data;
}
} // namespace

TEST_CASE(decode_default_objects_reads_a_full_data_chunk_in_enum_order)
{
    // The retail shape: EDID followed by one DATA chunk holding every DEFAULT_OBJECT slot.
    std::vector<std::uint32_t> ids;
    for (std::size_t i = 0; i < kDefaultObjectCount; ++i)
        ids.push_back(0x00010000u + static_cast<std::uint32_t>(i));

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("DefaultObjectManager"));
    put_tag(payload, "DATA", words(ids));

    const auto fields = decode_default_objects(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("DefaultObjectManager"));
    CHECK_EQ(fields.objects.size(), kDefaultObjectCount);
    CHECK_EQ(fields.objects[0], 0x00010000u);
    CHECK_EQ(fields.objects[1], 0x00010001u);
    CHECK_EQ(fields.objects[32], 0x00010020u);
    CHECK_EQ(fields.objects[33], 0x00010021u);
}

TEST_CASE(decode_default_objects_appends_across_data_chunks)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", words({0x0000000au, 0x0000000bu}));
    put_tag(payload, "ZZZZ", std::vector<std::uint8_t>(5, 0xaa));   // no case in BGSDefaultObjectManager::Load
    put_tag(payload, "DATA", words({0x0000000cu}));

    const auto fields = decode_default_objects(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.objects[0], 0x0000000au);
    CHECK_EQ(fields.objects[1], 0x0000000bu);
    CHECK_EQ(fields.objects[2], 0x0000000cu);
}

TEST_CASE(decode_default_objects_leaves_unfilled_slots_zero)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Partial"));
    put_tag(payload, "DATA", words({0x00000011u, 0x00000022u}));

    const auto fields = decode_default_objects(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.objects[0], 0x00000011u);
    CHECK_EQ(fields.objects[1], 0x00000022u);
    for (std::size_t i = 2; i < kDefaultObjectCount; ++i)
        CHECK_EQ(fields.objects[i], 0u);
}

TEST_CASE(default_objects_defaults_to_zero_slots)
{
    // No subrecords at all: the constructor's ResetFormData() leaves an empty array.
    const auto fields = decode_default_objects(nullptr, 0);
    CHECK(fields.error.empty());
    CHECK(fields.editorId.empty());
    CHECK_EQ(fields.objects.size(), 34u);
    for (const auto id : fields.objects)
        CHECK_EQ(id, 0u);

    BGSDefaultObjectManager form;
    CHECK_EQ(form.form_type(), 100u);
    CHECK(form.editor_id().empty());
    CHECK_EQ(form.objects().size(), 34u);
    CHECK_EQ(form.default_object(0), 0u);
    CHECK_EQ(form.default_object(33), 0u);
    CHECK_EQ(form.default_object(34), 0u);
}

TEST_CASE(default_objects_index_access_covers_exactly_the_enum_slots)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", words({0x00000001u, 0x00000002u, 0x00000003u}));

    BGSDefaultObjectManager form(decode_default_objects(payload.data(), payload.size()));
    CHECK_EQ(form.default_object(0), 0x00000001u);
    CHECK_EQ(form.default_object(1), 0x00000002u);
    CHECK_EQ(form.default_object(2), 0x00000003u);
    CHECK_EQ(form.default_object(3), 0u);
    CHECK_EQ(form.default_object(kDefaultObjectCount - 1), 0u);
    CHECK_EQ(form.default_object(kDefaultObjectCount), 0u);
    CHECK_EQ(form.default_object(1000), 0u);
}

TEST_CASE(decode_default_objects_rejects_a_short_data_chunk)
{
    for (const auto& data : {std::vector<std::uint8_t>{}, std::vector<std::uint8_t>{1},
                             std::vector<std::uint8_t>{1, 2}, std::vector<std::uint8_t>{1, 2, 3},
                             std::vector<std::uint8_t>{1, 2, 3, 4, 5}})
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DATA", data);

        const auto fields = decode_default_objects(payload.data(), payload.size());
        CHECK(!fields.error.empty());
        CHECK(fields.error.find("DATA") != std::string::npos);
    }
}

TEST_CASE(default_objects_constructs_through_the_factory)
{
    register_default_objects_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryDefaults"));
    put_tag(payload, "DATA", words({0x0000abcd, 0x0000abce, 0x0000abcf}));

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(BGSDefaultObjectManager::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 100u);

    auto* defaults = static_cast<BGSDefaultObjectManager*>(form);
    CHECK_EQ(defaults->editor_id(), std::string("FactoryDefaults"));
    CHECK_EQ(defaults->objects()[0], 0x0000abcdu);
    CHECK_EQ(defaults->objects()[1], 0x0000abceu);
    CHECK_EQ(defaults->objects()[2], 0x0000abcfu);
    CHECK_EQ(defaults->default_object(3), 0u);
    CHECK_EQ(defaults->default_object(kDefaultObjectCount), 0u);
    form->~FormBase();
}

TEST_CASE(default_objects_factory_refuses_a_short_data_chunk)
{
    register_default_objects_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DATA", std::vector<std::uint8_t>{1, 2, 3});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(BGSDefaultObjectManager::kFormType, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr && *error != '\0');
}
