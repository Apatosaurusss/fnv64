#include "form_registry.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <new>

namespace
{
struct TestForm : FormBase
{
    static constexpr std::uint8_t kFormType = 6;
    explicit TestForm(int initial) : value(initial) { ++constructed; }
    ~TestForm() override { ++destroyed; }

    int value = 0;
    static int constructed;
    static int destroyed;
    static int cleared;
    static int reloaded;
};

struct OtherTestForm : FormBase
{
    static constexpr std::uint8_t kFormType = 24;
};

int TestForm::constructed = 0;
int TestForm::destroyed = 0;
int TestForm::cleared = 0;
int TestForm::reloaded = 0;

FormBase* make_test_form(void* memory, void* user)
{
    return new (memory) TestForm(*static_cast<int*>(user));
}

FormBase* throwing_test_form(void*, void*)
{
    throw 1;
}
void clear_test_form(FormBase* form) noexcept
{
    ++TestForm::cleared;
    static_cast<TestForm*>(form)->value = 0;
}

void reload_test_form(FormBase* form, void* user) noexcept
{
    ++TestForm::reloaded;
    static_cast<TestForm*>(form)->value = *static_cast<int*>(user);
}

struct BigForm : FormBase
{
    unsigned char payload[2000] = {};
    static int destroyed;
    ~BigForm() override { ++destroyed; }
};

int BigForm::destroyed = 0;

FormBase* make_big_form(void* memory, void*)
{
    return new (memory) BigForm();
}

FormBase* refuse_form(void*, void*)
{
    return nullptr;
}

void reset_counters()
{
    TestForm::constructed = TestForm::destroyed = TestForm::cleared = TestForm::reloaded = 0;
}
} // namespace

TEST_CASE(form_registry_create_and_destroy_follow_the_engine_sequence)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 42;
    const auto handle = registry.create(0x00000010, 6, 0x00000008u, sizeof(TestForm), &make_test_form, &seed);
    CHECK(handle != kInvalidHandle);
    CHECK_EQ(registry.live_forms(), 1u);
    CHECK_EQ(TestForm::constructed, 1);

    auto* form = registry.find(0x00000010);
    CHECK(form != nullptr);
    CHECK_EQ(static_cast<TestForm*>(form)->value, 42);
    CHECK_EQ(form->form_id(), 0x00000010u);
    CHECK_EQ(form->form_type(), 6u);
    CHECK_EQ(form->form_flags(), 0x8u);
    CHECK(registry.matches_index(handle));
    CHECK_EQ(registry.arena().live_forms(), 1u);

    CHECK(registry.destroy(handle));
    CHECK_EQ(TestForm::destroyed, 1);
    CHECK_EQ(registry.live_forms(), 0u);
    CHECK(registry.find(0x00000010) == nullptr);
    CHECK_EQ(registry.ids().size(), 0u);
    CHECK_EQ(registry.arena().live_forms(), 0u);
    CHECK_EQ(registry.arena().live_bytes(), 0u);
    CHECK_EQ(registry.destroy(handle), false);          // a stale handle destroys nothing
}

TEST_CASE(form_registry_resolves_serialized_form_ids_to_checked_native_objects)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    constexpr FormId pluginId = 0x02000123u;
    int seed = 42;
    const auto handle = registry.create(pluginId, 6, 0, sizeof(TestForm), &make_test_form, &seed);
    CHECK(handle != kInvalidHandle);
    CHECK_EQ(registry.find_as<TestForm>(pluginId), registry.find(pluginId));
    CHECK(registry.find_as<OtherTestForm>(pluginId) == nullptr);
    CHECK(registry.find_as<TestForm>(0x02000124u) == nullptr);
    CHECK(registry.destroy(handle));
    CHECK(registry.find_as<TestForm>(pluginId) == nullptr);
}

TEST_CASE(form_registry_refuses_to_create_a_second_form_with_a_live_id)
{
    // ConstructObject looks the id up first; creation is only for ids that are not live. Replacing the object here
    // would destroy something another caller still points at, so the registry says no and leaves it alone.
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int first = 1;
    const auto handle = registry.create(0x00000020, 6, 0x8u, sizeof(TestForm), &make_test_form, &first);
    CHECK(handle != kInvalidHandle);
    auto* original = registry.find(0x00000020);

    int second = 2;
    CHECK_EQ(registry.create(0x00000020, 24, 0x2u, sizeof(TestForm), &make_test_form, &second), kInvalidHandle);
    CHECK_EQ(registry.live_forms(), 1u);
    CHECK_EQ(TestForm::constructed, 1);                 // nothing new was built
    CHECK_EQ(TestForm::destroyed, 0);                   // and nothing was displaced
    CHECK_EQ(registry.find(0x00000020), original);
    CHECK_EQ(original->form_type(), 6u);
    CHECK_EQ(static_cast<TestForm*>(original)->value, 1);
}

TEST_CASE(form_registry_override_mutates_the_same_object)
{
    // The engine's override keeps the address: clear the components, apply the later record, append the source file.
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int first = 1;
    const auto handle = registry.create(0x00000030, 6, 0x8u, sizeof(TestForm), &make_test_form, &first);
    auto* form = registry.find(0x00000030);
    CHECK(form != nullptr);

    int second = 99;
    const FormOverride ops{&clear_test_form, &reload_test_form};
    CHECK(registry.override_form(handle, 6, 0x2u, ops, &second));

    CHECK_EQ(registry.find(0x00000030), form);          // same object, same address
    CHECK_EQ(TestForm::constructed, 1);
    CHECK_EQ(TestForm::destroyed, 0);
    CHECK_EQ(TestForm::cleared, 1);
    CHECK_EQ(TestForm::reloaded, 1);
    CHECK_EQ(static_cast<TestForm*>(form)->value, 99);
    CHECK_EQ(form->form_flags(), 0x2u);
    CHECK(registry.matches_index(handle));
}

TEST_CASE(form_registry_override_refuses_a_different_type_before_touching_anything)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int first = 1;
    const auto handle = registry.create(0x00000040, 6, 0x8u, sizeof(TestForm), &make_test_form, &first);
    int second = 5;
    const FormOverride ops{&clear_test_form, &reload_test_form};

    CHECK_EQ(registry.override_form(handle, 24, 0x2u, ops, &second), false);
    CHECK_EQ(TestForm::cleared, 0);
    CHECK_EQ(TestForm::reloaded, 0);
    CHECK_EQ(registry.find(0x00000040)->form_type(), 6u);
    CHECK_EQ(registry.find(0x00000040)->form_flags(), 0x8u);
}

TEST_CASE(form_registry_defers_deletion_until_the_queue_is_flushed)
{
    // TESSaveLoadGame::DeleteForm unregisters now and frees later; the object stays valid for the rest of the frame.
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 1;
    const auto keep = registry.create(0x00000050, 6, 0, sizeof(TestForm), &make_test_form, &seed);
    const auto first = registry.create(0x00000051, 6, 0, sizeof(TestForm), &make_test_form, &seed);
    const auto second = registry.create(0x00000052, 6, 0, sizeof(TestForm), &make_test_form, &seed);
    auto* dying = registry.find(0x00000051);

    CHECK(registry.queue_delete(first));
    CHECK(registry.queue_delete(second));
    CHECK_EQ(registry.find(0x00000051), nullptr);        // unregistered immediately
    CHECK_EQ(registry.live_forms(), 1u);
    CHECK_EQ(registry.queued_deletions(), 2u);
    CHECK_EQ(TestForm::destroyed, 0);                    // but not destroyed yet
    CHECK_EQ(registry.arena().live_forms(), 3u);
    CHECK_EQ(dying->form_id(), 0u);                      // SetFormID(0) happened; the pointer is still readable

    CHECK_EQ(registry.flush_deletions(), 2u);
    CHECK_EQ(TestForm::destroyed, 2);
    CHECK_EQ(registry.arena().live_forms(), 1u);
    CHECK_EQ(registry.queued_deletions(), 0u);
    CHECK_EQ(registry.flush_deletions(), 0u);
    CHECK(registry.matches_index(keep));
}

TEST_CASE(form_registry_rename_moves_the_object_and_the_key)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 7;
    const auto handle = registry.create(0x00000060, 6, 0, sizeof(TestForm), &make_test_form, &seed);
    auto* form = registry.find(0x00000060);
    CHECK(form != nullptr);

    CHECK(registry.rename(handle, 0x00000061));
    CHECK(registry.find(0x00000060) == nullptr);
    CHECK_EQ(registry.find(0x00000061), form);
    CHECK_EQ(form->form_id(), 0x00000061u);
    CHECK(registry.matches_index(handle));

    // Renaming to zero unregisters, which is the deletion path's first step; the object is still alive.
    CHECK(registry.rename(handle, 0));
    CHECK_EQ(registry.live_forms(), 0u);
    CHECK_EQ(registry.arena().live_forms(), 1u);
    CHECK_EQ(form->form_id(), 0u);
}

TEST_CASE(form_registry_keeps_flags_in_step_with_the_object)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 0;
    const auto handle = registry.create(0x00000070, 6, 0x8u, sizeof(TestForm), &make_test_form, &seed);
    CHECK(registry.set_flags(handle, 0xau));
    CHECK_EQ(registry.index().flags_of(handle), 0xau);
    CHECK_EQ(registry.find(0x00000070)->form_flags(), 0xau);
    CHECK(registry.matches_index(handle));
    CHECK_EQ(registry.set_flags(handle + 1000, 1), false);
}

TEST_CASE(form_registry_uses_the_heap_for_a_form_bigger_than_the_largest_pool)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);

    const auto handle = registry.create(0x00000080, 6, 0, sizeof(BigForm), &make_big_form, nullptr);
    CHECK(handle != kInvalidHandle);
    auto* form = registry.find(0x00000080);
    CHECK(form != nullptr);
    CHECK_EQ(registry.arena().allocator().from_pool(form), false);   // 2000 bytes is past the 596-byte table
    CHECK(registry.arena().bytes_of(form) >= sizeof(BigForm));

    CHECK(registry.destroy(handle));
    CHECK_EQ(BigForm::destroyed, 1);
    CHECK_EQ(registry.arena().live_bytes(), 0u);
}

TEST_CASE(form_registry_refuses_bad_input_without_changing_anything)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 0;
    CHECK_EQ(registry.create(0, 6, 0, sizeof(TestForm), &make_test_form, &seed), kInvalidHandle);
    CHECK_EQ(registry.create(0x00000090, 6, 0, sizeof(TestForm), nullptr, &seed), kInvalidHandle);
    CHECK_EQ(registry.create(0x00000090, 6, 0, sizeof(TestForm), &refuse_form, nullptr), kInvalidHandle);
    CHECK_EQ(registry.live_forms(), 0u);
    CHECK_EQ(registry.arena().live_forms(), 0u);
}
TEST_CASE(form_registry_editor_ids_are_case_insensitive_and_owned_by_the_index)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 0;
    const auto first = registry.create(0x000000a0, 32, 0, sizeof(TestForm), &make_test_form, &seed);
    const auto second = registry.create(0x000000a1, 32, 0, sizeof(TestForm), &make_test_form, &seed);
    CHECK(registry.set_editor_id(first, "MyStatic"));
    CHECK(registry.set_editor_id(second, "OtherStatic"));

    CHECK_EQ(registry.find_by_editor_id("mystatic"), registry.find(0x000000a0));
    CHECK_EQ(registry.find_by_editor_id("MYSTATIC"), registry.find(0x000000a0));
    CHECK_EQ(registry.find_by_editor_id("OtherStatic"), registry.find(0x000000a1));
    CHECK(registry.find_by_editor_id("Missing") == nullptr);

    // Renaming the editor ID drops the old key; an empty ID clears the entry.
    CHECK(registry.set_editor_id(first, "Renamed"));
    CHECK(registry.find_by_editor_id("MyStatic") == nullptr);
    CHECK_EQ(registry.find_by_editor_id("renamed"), registry.find(0x000000a0));
    CHECK(registry.set_editor_id(first, ""));
    CHECK(registry.find_by_editor_id("Renamed") == nullptr);
    CHECK_EQ(registry.find_by_editor_id("OtherStatic"), registry.find(0x000000a1));

    // DeleteForm clears the editor ID, so a later lookup cannot reach a dead form.
    CHECK(registry.queue_delete(second));
    CHECK(registry.find_by_editor_id("OtherStatic") == nullptr);
    CHECK(registry.flush_deletions() == 1u);
}

TEST_CASE(form_registry_mark_deleted_keeps_the_form_live)
{
    // A plugin record's deletion flag is not a removal: the form keeps its FormID, index entry and editor ID.
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 3;
    const auto handle = registry.create(0x000000b0, TestForm::kFormType, 0x8u, sizeof(TestForm),
                                        &make_test_form, &seed);
    CHECK(handle != kInvalidHandle);
    CHECK(registry.set_editor_id(handle, "Tombstone"));
    auto* form = registry.find(0x000000b0);
    CHECK(form != nullptr);

    CHECK(registry.mark_deleted(handle));
    CHECK_EQ(form->form_flags(), 0x28u);                  // 0x8 | 0x20
    CHECK_EQ(registry.index().flags_of(handle), 0x28u);
    CHECK_EQ(registry.find(0x000000b0), form);
    CHECK_EQ(registry.find_by_editor_id("tombstone"), form);
    CHECK_EQ(registry.find_by_editor_id("TOMBSTONE"), form);
    CHECK_EQ(registry.live_forms(), 1u);
    CHECK_EQ(registry.queued_deletions(), 0u);
    CHECK_EQ(TestForm::destroyed, 0);
    CHECK(registry.matches_index(handle));

    // Idempotent, and a stale handle is refused without touching anything.
    CHECK(registry.mark_deleted(handle));
    CHECK_EQ(form->form_flags(), 0x28u);
    CHECK_EQ(registry.mark_deleted(kInvalidHandle), false);

    // The real deletion path still removes and destroys exactly once.
    CHECK(registry.queue_delete(handle));
    CHECK_EQ(registry.find(0x000000b0), nullptr);
    CHECK_EQ(registry.find_by_editor_id("tombstone"), nullptr);
    CHECK_EQ(registry.flush_deletions(), 1u);
    CHECK_EQ(TestForm::destroyed, 1);
}

TEST_CASE(form_registry_reconstruct_rebuilds_in_place)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 1;
    int replacement = 77;
    const auto handle = registry.create(0x000000c0, TestForm::kFormType, 0x8u, sizeof(TestForm),
                                        &make_test_form, &seed);
    CHECK(handle != kInvalidHandle);
    registry.set_editor_id(handle, "Rebuilt");
    auto* form = registry.find(0x000000c0);

    CHECK(registry.reconstruct(handle, TestForm::kFormType, 0x2u, sizeof(TestForm), &make_test_form, &replacement));
    CHECK_EQ(registry.find(0x000000c0), form);                 // same address
    CHECK_EQ(registry.find_by_editor_id("rebuilt"), form);     // editor ID key survived
    CHECK_EQ(static_cast<TestForm*>(form)->value, 77);
    CHECK_EQ(form->form_id(), 0x000000c0u);
    CHECK_EQ(form->form_flags(), 0x2u);
    CHECK_EQ(TestForm::constructed, 2);
    CHECK_EQ(TestForm::destroyed, 1);                          // the old object's destructor ran
    CHECK_EQ(registry.arena().live_forms(), 1u);
    CHECK(registry.matches_index(handle));
}

TEST_CASE(form_registry_reconstruct_failure_retires_the_handle)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 1;
    const auto handle = registry.create(0x000000c1, TestForm::kFormType, 0x8u, sizeof(TestForm),
                                        &make_test_form, &seed);
    registry.set_editor_id(handle, "Doomed");

    CHECK_EQ(registry.reconstruct(handle, TestForm::kFormType, 0x2u, sizeof(TestForm), &throwing_test_form, nullptr),
             false);
    CHECK(registry.get(handle) == nullptr);
    CHECK_EQ(registry.find(0x000000c1), nullptr);
    CHECK_EQ(registry.find_by_editor_id("Doomed"), nullptr);
    CHECK_EQ(registry.live_forms(), 0u);
    CHECK_EQ(registry.arena().live_forms(), 0u);
    CHECK_EQ(registry.arena().live_bytes(), 0u);
}
TEST_CASE(form_registry_reconstruct_checks_before_destroying)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    reset_counters();

    int seed = 5;
    const auto handle = registry.create(0x000000c2, TestForm::kFormType, 0x8u, sizeof(TestForm),
                                        &make_test_form, &seed);
    auto* form = registry.find(0x000000c2);

    // Wrong type, oversize and null factory must all fail before the destructor runs.
    CHECK_EQ(registry.reconstruct(handle, OtherTestForm::kFormType, 0, sizeof(TestForm), &make_test_form, &seed),
             false);
    CHECK_EQ(registry.reconstruct(handle, TestForm::kFormType, 0, sizeof(TestForm) + 4096, &make_test_form, &seed),
             false);
    CHECK_EQ(registry.reconstruct(handle, TestForm::kFormType, 0, sizeof(TestForm), nullptr, nullptr), false);
    CHECK_EQ(TestForm::destroyed, 0);
    CHECK_EQ(registry.find(0x000000c2), form);
    CHECK_EQ(static_cast<TestForm*>(form)->value, 5);
    CHECK_EQ(registry.live_forms(), 1u);
}