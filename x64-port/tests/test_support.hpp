#pragma once

#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

// A deliberately small harness: each source file registers its own cases, and a case reports failure by throwing.
namespace test
{
struct Case
{
    std::string name;
    void (*run)();
};

inline std::vector<Case>& registry()
{
    static std::vector<Case> cases;
    return cases;
}

struct Register
{
    Register(const char* name, void (*run)()) { registry().push_back({name, run}); }
};

inline void require(bool condition, const char* text, const char* file, int line)
{
    if (!condition)
        throw std::runtime_error(std::string(file) + ":" + std::to_string(line) + ": " + text);
}

// Compared through a common type so pointers, byte counts and flags all work without a cast at the call site, and a
// signed/unsigned pairing does not warn.
template <typename Actual, typename Expected>
void require_equal(const Actual& actual, const Expected& expected, const char* text, const char* file, int line)
{
    using Common = std::common_type_t<Actual, Expected>;
    if (!(static_cast<Common>(actual) == static_cast<Common>(expected)))
        throw std::runtime_error(std::string(file) + ":" + std::to_string(line) + ": " + text);
}
} // namespace test

#define TEST_CASE(name)                                                      \
    static void name();                                                      \
    static ::test::Register name##_registration(#name, name);                 \
    static void name()

#define CHECK(condition) ::test::require((condition), #condition, __FILE__, __LINE__)
#define CHECK_EQ(actual, expected) \
    ::test::require_equal((actual), (expected), #actual " == " #expected, __FILE__, __LINE__)
