#include "recursive_spin_lock.hpp"
#include "test_support.hpp"

#include <mutex>
#include <thread>

TEST_CASE(recursive_spin_lock_retains_ownership_until_final_release)
{
    RecursiveSpinLock lock;
    std::unique_lock<RecursiveSpinLock> outer(lock);
    std::unique_lock<RecursiveSpinLock> inner(lock, std::try_to_lock);
    CHECK(inner.owns_lock());
    inner.unlock();

    bool acquired = false;
    std::thread blocked([&] {
        std::unique_lock<RecursiveSpinLock> attempt(lock, std::try_to_lock);
        acquired = attempt.owns_lock();
    });
    blocked.join();
    CHECK(!acquired);
    outer.unlock();
    std::thread allowed([&] {
        std::unique_lock<RecursiveSpinLock> attempt(lock, std::try_to_lock);
        acquired = attempt.owns_lock();
    });
    allowed.join();
    CHECK(acquired);
}

TEST_CASE(recursive_spin_lock_serializes_concurrent_updates)
{
    RecursiveSpinLock lock;
    int total = 0;
    const auto increment = [&] {
        for (int i = 0; i < 10000; ++i)
        {
            const std::lock_guard<RecursiveSpinLock> guard(lock);
            ++total;
        }
    };
    std::thread worker(increment);
    increment();
    worker.join();
    CHECK_EQ(total, 20000);
}
