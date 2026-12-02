#include "form_factory.hpp"
#include "tes_object_alch.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <new>
#include <string>
#include <vector>

namespace
{
struct FactoryForm : FormBase
{
    std::size_t bytes = 0;
};

int constructorCalls = 0;
unsigned char lastRecordByte = 0;

FormBase* make_factory_form(void* memory, const void* record, std::size_t recordBytes)
{
    ++constructorCalls;
    auto* form = new (memory) FactoryForm();
    form->bytes = recordBytes;
    if (recordBytes)
        lastRecordByte = static_cast<const unsigned char*>(record)[0];
    return form;
}

void append_subrecord(std::vector<std::uint8_t>& payload, const char* type, const std::string& data)
{
    payload.insert(payload.end(), type, type + 4);
    payload.push_back(static_cast<std::uint8_t>(data.size()));
    payload.push_back(static_cast<std::uint8_t>(data.size() >> 8));
    payload.insert(payload.end(), data.begin(), data.end());
}
} // namespace

TEST_CASE(form_factory_inventory_matches_the_reference_switch)
{
    CHECK_EQ(kReferenceFormTypeCount, 104u);

    // Sorted by type, no duplicate, and the sizes the reference's own assertions carry.
    std::uint8_t previous = 0;
    for (std::size_t i = 0; i < kReferenceFormTypeCount; ++i)
    {
        const auto& entry = kReferenceFormTypes[i];
        CHECK(entry.type > previous);
        previous = entry.type;
        CHECK(entry.name != nullptr);
        CHECK(entry.referenceSize > 0u);
        CHECK_EQ(reference_form_type(entry.type), &entry);
    }

    CHECK_EQ(reference_form_type(6)->referenceSize, 0x28u);     // TESGlobal
    CHECK_EQ(reference_form_type(24)->referenceSize, 0x190u);   // TESObjectARMO
    CHECK_EQ(reference_form_type(32)->referenceSize, 0x58u);    // TESObjectSTAT
    CHECK_EQ(reference_form_type(42)->referenceSize, 0x20cu);   // TESNPC
    CHECK_EQ(reference_form_type(65)->referenceSize, 0xecu);    // TESWorldSpace
    CHECK_EQ(std::string(reference_form_type(120)->name), std::string("BGSSleepDeprivationStage"));
}

TEST_CASE(form_factory_has_no_case_for_the_types_construct_object_handles)
{
    // TESDataHandler::ConstructObject allocates these itself, so the factory has no case and must not pretend to.
    const std::uint8_t handledByConstructObject[] = {0, 1, 2, 3, 56, 59, 60, 61, 62, 63, 64, 69, 70, 100, 105};
    for (const auto type : handledByConstructObject)
        CHECK(reference_form_type(type) == nullptr);

    // 68 and 80 are in the type table but unhandled by the engine at all.
    CHECK(reference_form_type(68) == nullptr);
    CHECK(reference_form_type(80) == nullptr);
    CHECK(reference_form_type(0) == nullptr);
}

TEST_CASE(form_factory_dispatches_to_a_registered_constructor)
{
    // Type 3 (GMST) has no factory row and no form port, so no other test can claim the slot. The factory-row
    // assertion stays on a real type above; this case is only about dispatch.
    constexpr std::uint8_t stub = 3;
    CHECK(reference_form_type(stub) == nullptr);

    CHECK(register_object_constructor(stub, sizeof(FactoryForm), &make_factory_form));
    CHECK_EQ(register_object_constructor(stub, sizeof(FactoryForm), &make_factory_form), false);   // one constructor per type

    alignas(FormBase) unsigned char memory[64] = {};
    const unsigned char record[4] = {0xab, 0, 0, 0};
    const char* error = "unchanged";
    FormBase* form = construct_form(stub, memory, record, sizeof(record), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(constructorCalls, 1);
    CHECK_EQ(lastRecordByte, 0xabu);
    CHECK_EQ(static_cast<FactoryForm*>(form)->bytes, sizeof(record));
}

TEST_CASE(form_factory_refuses_what_it_cannot_construct)
{
    alignas(FormBase) unsigned char memory[64] = {};

    const char* error = nullptr;
    CHECK(construct_form(0, memory, nullptr, 0, &error) == nullptr);    // type 0 is NONE, never constructible
    CHECK(error != nullptr);
    CHECK(std::string(error).find("ConstructObject") != std::string::npos);

    error = nullptr;
    CHECK(construct_form(32, memory, nullptr, 0, &error) == nullptr);   // TESObjectSTAT is a factory case, unported
    CHECK(error != nullptr);
    CHECK(std::string(error).find("not ported") != std::string::npos);

    error = nullptr;
    CHECK(construct_form(200, memory, nullptr, 0, &error) == nullptr);
    CHECK(error != nullptr);

    // Registering against a type the factory does not own is refused.
    CHECK_EQ(register_form_constructor(3, &make_factory_form), false);
}

TEST_CASE(form_factory_decode_editor_id_reads_the_first_edid)
{
    // EDID does not have to be the first chunk, and the terminator is optional.
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "FULL", std::string("Chair\0", 6));
    append_subrecord(payload, "EDID", std::string("FurnitureChair\0", 15));

    std::string editorId = "stale";
    CHECK(decode_editor_id(payload.data(), payload.size(), &editorId));
    CHECK_EQ(editorId, std::string("FurnitureChair"));

    payload.clear();
    append_subrecord(payload, "EDID", std::string("NoTerminator", 12));
    CHECK(decode_editor_id(payload.data(), payload.size(), &editorId));
    CHECK_EQ(editorId, std::string("NoTerminator"));
}

TEST_CASE(form_factory_decode_editor_id_reports_an_absent_edid)
{
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "FULL", std::string("No editor id\0", 13));

    std::string editorId = "stale";
    CHECK_EQ(decode_editor_id(payload.data(), payload.size(), &editorId), false);
    CHECK(editorId.empty());

    // An empty record has no EDID either, and a null out has nothing to report into.
    CHECK_EQ(decode_editor_id(nullptr, 0, &editorId), false);
    CHECK(editorId.empty());
    CHECK_EQ(decode_editor_id(payload.data(), payload.size(), nullptr), false);
}

TEST_CASE(form_factory_decode_editor_id_ends_at_an_embedded_nul)
{
    // The chunk carries text after the terminator; the C-string rule cuts at the first NUL.
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "EDID", std::string("Door\0Ignored", 12));

    std::string editorId;
    CHECK(decode_editor_id(payload.data(), payload.size(), &editorId));
    CHECK_EQ(editorId, std::string("Door"));
}

TEST_CASE(form_factory_decode_editor_id_keeps_the_first_duplicate)
{
    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "EDID", std::string("First\0", 6));
    append_subrecord(payload, "EDID", std::string("Second\0", 7));

    std::string editorId;
    CHECK(decode_editor_id(payload.data(), payload.size(), &editorId));
    CHECK_EQ(editorId, std::string("First"));
}

TEST_CASE(form_factory_decode_editor_id_rejects_a_truncated_subrecord)
{
    // Declares four bytes of payload but supplies two; the walk fails, so there is no ID to report.
    const std::vector<std::uint8_t> payload{'E', 'D', 'I', 'D', 4, 0, 'a', 'b'};

    std::string editorId = "stale";
    CHECK_EQ(decode_editor_id(payload.data(), payload.size(), &editorId), false);
    CHECK(editorId.empty());
}

TEST_CASE(form_factory_construct_form_fills_the_editor_id_out_param)
{
    // ALCH (type 47) keeps the decoded EDID on the object. Its only registration is construct_alch_record, so whether
    // register_builtin_forms or this call reaches it first, the slot holds the same constructor: no conflicting
    // registration can occupy type 47, and the factory stub above is type 3, a different slot.
    register_alch_form();

    std::vector<std::uint8_t> payload;
    append_subrecord(payload, "EDID", std::string("Stimpak\0", 8));
    append_subrecord(payload, "FULL", std::string("Stimpak\0", 8));

    alignas(FormBase) unsigned char memory[2048] = {};
    const char* error = nullptr;
    std::string editorId;
    FormBase* form = construct_form(AlchemyItem::kFormType, memory, payload.data(), payload.size(), &error, &editorId);
    CHECK(form != nullptr);
    CHECK(error == nullptr);

    auto* alch = static_cast<AlchemyItem*>(form);
    CHECK_EQ(editorId, std::string("Stimpak"));
    CHECK_EQ(editorId, alch->editor_id());
    form->~FormBase();
}
