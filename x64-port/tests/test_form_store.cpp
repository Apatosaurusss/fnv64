#include "form_store.hpp"
#include "test_support.hpp"

#include <vector>

namespace
{
int anchor_a = 0;
int anchor_b = 0;
} // namespace

TEST_CASE(form_id_helpers_keep_the_disk_layout)
{
    CHECK_EQ(sizeof(FormId), 4);
    CHECK_EQ(sizeof(FormHandle), 4);

    const FormId id = make_form_id(0x05, 0x000800);
    CHECK_EQ(id, 0x05000800u);
    CHECK_EQ(form_id_plugin(id), 5);
    CHECK_EQ(form_id_local(id), 0x800u);
    CHECK_EQ(is_created_form_id(id), false);

    // The local id is masked, so a wider value cannot borrow bits from the plugin index.
    CHECK_EQ(make_form_id(0x07, 0x1234567u), 0x07234567u);

    const FormId created = make_form_id(kCreatedPlugin, 0x42);
    CHECK_EQ(is_created_form_id(created), true);
    CHECK_EQ(form_id_local(created), 0x42u);
}

TEST_CASE(form_store_adds_and_finds_forms)
{
    FormStore store;
    CHECK_EQ(store.size(), 0u);
    CHECK_EQ(store.find(0x00001234).has_value(), false);

    const auto handle = store.add(0x00001234, 6, &anchor_a);
    CHECK(handle != kInvalidHandle);
    CHECK_EQ(store.size(), 1u);
    CHECK_EQ(store.get(handle), static_cast<void*>(&anchor_a));

    const auto found = store.find(0x00001234);
    CHECK(found.has_value());
    CHECK_EQ(found.value(), handle);
}

TEST_CASE(form_store_replace_keeps_the_handle_and_swaps_the_form)
{
    FormStore store;
    const auto handle = store.add(0x00001234, 6, &anchor_a);
    const auto replaced = store.add(0x00001234, 6, &anchor_b);

    // A later plugin overrides an earlier entry: one live entry, same handle, new form.
    CHECK_EQ(store.size(), 1u);
    CHECK_EQ(handle, replaced);
    CHECK_EQ(store.get(handle), static_cast<void*>(&anchor_b));
}

TEST_CASE(form_store_removal_invalidates_the_handle)
{
    FormStore store;
    const auto handle = store.add(0x00001234, 6, &anchor_a);
    CHECK(store.remove(handle));
    CHECK_EQ(store.size(), 0u);
    CHECK_EQ(store.get(handle), nullptr);
    CHECK_EQ(store.find(0x00001234).has_value(), false);
    CHECK_EQ(store.remove(handle), false);   // already removed
    CHECK_EQ(store.remove(kInvalidHandle), false);
}

TEST_CASE(form_store_slot_reuse_cannot_alias_an_old_handle)
{
    FormStore store;
    const auto first = store.add(0x00000001, 3, &anchor_a);
    CHECK(store.remove(first));

    // The freed slot is reused, but the generation bump makes the old handle stale.
    const auto second = store.add(0x00000002, 3, &anchor_b);
    CHECK(second != first);
    CHECK_EQ(store.get(first), nullptr);
    CHECK_EQ(store.get(second), static_cast<void*>(&anchor_b));
}

TEST_CASE(form_store_retires_a_slot_before_generation_wrap)
{
    FormStore store;
    const auto first = store.add(0x00010000, 6, &anchor_a);
    auto current = first;
    for (std::uint32_t cycle = 0; cycle < 255; ++cycle)
    {
        CHECK(store.remove(current));
        CHECK_EQ(store.get(first), nullptr);
        if (cycle != 254)
            current = store.add(0x00020000 + cycle, 6, &anchor_b);
    }

    const auto afterRetirement = store.add(0x00030000, 6, &anchor_b);
    CHECK(afterRetirement != first);
    CHECK_EQ(store.get(first), nullptr);
    CHECK_EQ(store.get(afterRetirement), static_cast<void*>(&anchor_b));
}

TEST_CASE(form_store_lists_ids_in_order)
{
    FormStore store;
    store.add(0x00000003, 3, &anchor_a);
    store.add(0x00000001, 3, &anchor_a);
    store.add(0xff000002, 58, &anchor_a);

    const auto ids = store.ids();
    CHECK_EQ(ids.size(), 3u);
    CHECK_EQ(ids[0], 0x00000001u);
    CHECK_EQ(ids[1], 0x00000003u);
    CHECK_EQ(ids[2], 0xff000002u);
    CHECK_EQ(is_created_form_id(ids[2]), true);
}

TEST_CASE(form_store_handles_many_entries_and_mixed_removal)
{
    FormStore store;
    std::vector<FormHandle> handles;
    for (std::uint32_t i = 0; i < 2000; ++i)
        handles.push_back(store.add(make_form_id(static_cast<std::uint8_t>(i % 3), i), static_cast<std::uint8_t>(6), &anchor_a));
    CHECK_EQ(store.size(), 2000u);

    std::size_t removed = 0;
    for (std::size_t i = 0; i < handles.size(); i += 3)
    {
        CHECK(store.remove(handles[i]));
        ++removed;
    }
    CHECK_EQ(store.size(), 2000 - removed);

    // Survivors keep resolving, removed ones do not.
    for (std::size_t i = 0; i < handles.size(); ++i)
    {
        if (i % 3 == 0)
            CHECK_EQ(store.get(handles[i]), nullptr);
        else
            CHECK_EQ(store.get(handles[i]), static_cast<void*>(&anchor_a));
    }
}

TEST_CASE(form_store_carries_the_record_type)
{
    FormStore store;
    const auto handle = store.add(0x00000010, 6, &anchor_a);
    CHECK(store.type(handle).has_value());
    CHECK_EQ(store.type(handle).value(), 6);

    // A later plugin overriding the id replaces the type with its own, as the new form has its own type byte.
    const auto replaced = store.add(0x00000010, 58, &anchor_b);
    CHECK_EQ(replaced, handle);
    CHECK_EQ(store.type(handle).value(), 58);

    CHECK_EQ(store.type(kInvalidHandle).has_value(), false);
    CHECK(store.remove(handle));
    CHECK_EQ(store.type(handle).has_value(), false);
}
TEST_CASE(form_store_rename_rekeys_and_keeps_the_entry)
{
    FormStore store;
    const auto handle = store.add(0x00000010, 6, &anchor_a);

    CHECK(store.rename(handle, 0x00000020));
    CHECK_EQ(store.find(0x00000010).has_value(), false);
    CHECK(store.find(0x00000020).has_value());
    CHECK_EQ(store.find(0x00000020).value(), handle);
    CHECK_EQ(store.get(handle), static_cast<void*>(&anchor_a));
    CHECK_EQ(store.type(handle).value(), 6);
    CHECK_EQ(store.size(), 1u);
}

TEST_CASE(form_store_rename_to_zero_unregisters)
{
    // The deletion path calls SetFormID(0) to take a form out of the registry before destroying it.
    FormStore store;
    const auto handle = store.add(0x00000010, 6, &anchor_a);
    CHECK(store.rename(handle, 0));
    CHECK_EQ(store.find(0x00000010).has_value(), false);
    CHECK_EQ(store.get(handle), nullptr);
    CHECK_EQ(store.size(), 0u);
}

TEST_CASE(form_store_rename_onto_an_occupied_id_displaces_the_other)
{
    FormStore store;
    const auto first = store.add(0x00000010, 6, &anchor_a);
    const auto second = store.add(0x00000020, 3, &anchor_b);

    CHECK(store.rename(first, 0x00000020));
    // The renamed entry owns the id; the displaced one is no longer reachable and its handle is dead.
    CHECK_EQ(store.find(0x00000020).value(), first);
    CHECK_EQ(store.get(first), static_cast<void*>(&anchor_a));
    CHECK_EQ(store.get(second), nullptr);
    CHECK_EQ(store.size(), 1u);
}

TEST_CASE(form_store_rename_rejects_a_stale_handle)
{
    FormStore store;
    const auto handle = store.add(0x00000010, 6, &anchor_a);
    CHECK(store.remove(handle));
    CHECK_EQ(store.rename(handle, 0x00000020), false);
    CHECK_EQ(store.rename(kInvalidHandle, 0x00000020), false);
}
TEST_CASE(form_store_carries_the_form_flags)
{
    FormStore store;
    const auto handle = store.add(0x00000010, 6, 0x00000008u, &anchor_a);   // Initialized
    CHECK_EQ(store.flags_of(handle), 0x8u);

    CHECK(store.set_flags(handle, 0x00000008u | 0x00000002u));               // plus Altered
    CHECK_EQ(store.flags_of(handle), 0xau);

    // A replacement is a different form, so it brings its own flags rather than inheriting.
    const auto replaced = store.add(0x00000010, 6, 0x00000001u, &anchor_b);
    CHECK_EQ(replaced, handle);
    CHECK_EQ(store.flags_of(handle), 0x1u);

    CHECK(store.remove(handle));
    CHECK_EQ(store.flags_of(handle), 0u);
    CHECK_EQ(store.set_flags(handle, 0x8u), false);
}