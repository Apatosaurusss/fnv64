#include "form_registry.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <new>
#include <vector>

namespace
{
struct TestForm : FormBase
{
    explicit TestForm(int initial) : value(initial) { ++constructed; }
    ~TestForm() override { ++destroyed; }

    int value = 0;
    static int constructed;
    static int destroyed;
};

int TestForm::constructed = 0;
int TestForm::destroyed = 0;

FormBase* make_test_form(void* memory, void* user)
{
    return new (memory) TestForm(*static_cast<int*>(user));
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
} // namespace

TEST_CASE(form_registry_create_and_destroy_follow_the_engine_sequence)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    TestForm::constructed = TestForm::destroyed = 0;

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

TEST_CASE(form_registry_override_replaces_type_and_pointer_under_one_handle)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    TestForm::constructed = TestForm::destroyed = 0;

    int first = 1;
    const auto handle = registry.create(0x00000020, 6, 0x8u, sizeof(TestForm), &make_test_form, &first);
    const auto* original = registry.find(0x00000020);
    CHECK(original != nullptr);

    int second = 2;
    const auto replaced = registry.create(0x00000020, 24, 0x2u, sizeof(TestForm), &make_test_form, &second);

    CHECK_EQ(replaced, handle);                        // one handle for one FormID
    CHECK_EQ(registry.live_forms(), 1u);
    CHECK_EQ(TestForm::constructed, 2);
    CHECK_EQ(TestForm::destroyed, 1);                  // the displaced object is gone, not leaked
    auto* now = registry.find(0x00000020);
    CHECK(now != nullptr);
    CHECK(now != original);
    CHECK_EQ(static_cast<TestForm*>(now)->value, 2);
    CHECK_EQ(now->form_type(), 24u);
    CHECK_EQ(now->form_flags(), 0x2u);
    CHECK(registry.matches_index(handle));
    CHECK_EQ(registry.arena().live_forms(), 1u);
}

TEST_CASE(form_registry_rename_moves_the_object_and_the_key)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    TestForm::constructed = TestForm::destroyed = 0;

    int seed = 7;
    const auto handle = registry.create(0x00000030, 6, 0, sizeof(TestForm), &make_test_form, &seed);
    auto* form = registry.find(0x00000030);
    CHECK(form != nullptr);

    CHECK(registry.rename(handle, 0x00000031));
    CHECK(registry.find(0x00000030) == nullptr);
    CHECK_EQ(registry.find(0x00000031), form);
    CHECK_EQ(form->form_id(), 0x00000031u);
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
    TestForm::constructed = TestForm::destroyed = 0;

    int seed = 0;
    const auto handle = registry.create(0x00000040, 6, 0x8u, sizeof(TestForm), &make_test_form, &seed);
    CHECK(registry.set_flags(handle, 0xau));
    CHECK_EQ(registry.index().flags_of(handle), 0xau);
    CHECK_EQ(registry.find(0x00000040)->form_flags(), 0xau);
    CHECK(registry.matches_index(handle));
    CHECK_EQ(registry.set_flags(handle + 1000, 1), false);
}

TEST_CASE(form_registry_destroys_by_form_id)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    TestForm::constructed = TestForm::destroyed = 0;

    int seed = 3;
    registry.create(0x00000050, 6, 0, sizeof(TestForm), &make_test_form, &seed);
    CHECK(registry.destroy_by_id(0x00000050u));
    CHECK_EQ(TestForm::destroyed, 1);
    CHECK_EQ(registry.destroy_by_id(0x00000050u), false);
}

TEST_CASE(form_registry_uses_the_heap_for_a_form_bigger_than_the_largest_pool)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);

    const auto handle = registry.create(0x00000060, 6, 0, sizeof(BigForm), &make_big_form, nullptr);
    CHECK(handle != kInvalidHandle);
    auto* form = registry.find(0x00000060);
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

    int seed = 0;
    CHECK_EQ(registry.create(0, 6, 0, sizeof(TestForm), &make_test_form, &seed), kInvalidHandle);
    CHECK_EQ(registry.create(0x00000070, 6, 0, sizeof(TestForm), nullptr, &seed), kInvalidHandle);
    CHECK_EQ(registry.create(0x00000070, 6, 0, sizeof(TestForm), &refuse_form, nullptr), kInvalidHandle);
    CHECK_EQ(registry.live_forms(), 0u);
    CHECK_EQ(registry.arena().live_forms(), 0u);
}
