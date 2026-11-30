#include "ni_ref_object.hpp"
#include "test_support.hpp"

#include "ni_pointer.hpp"

#include <thread>

TEST_CASE(native_ni_ref_object_accepts_reference_smart_pointer)
{
    using fnv64::NiRefObject;
    static_assert(sizeof(NiPointer<NiRefObject>) == sizeof(void*));
    const auto baseline = NiRefObject::LiveObjectCount();
    NiPointer<NiRefObject> owner(new NiRefObject);
    CHECK_EQ(owner->GetRefCount(), 1u);
    CHECK_EQ(NiRefObject::LiveObjectCount(), baseline + 1);

    std::thread worker([owner] {
        for (int i = 0; i < 10000; ++i)
            NiPointer<NiRefObject> temporary(owner);
    });
    auto* pointer = owner.operator->();
    for (int i = 0; i < 10000; ++i)
    {
        NiPointer<NiRefObject> temporary(pointer);
        temporary = owner;
    }
    worker.join();
    CHECK_EQ(owner->GetRefCount(), 1u);
    owner = nullptr;
    CHECK_EQ(NiRefObject::LiveObjectCount(), baseline);
}
