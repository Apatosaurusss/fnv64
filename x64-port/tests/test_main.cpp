#include "test_support.hpp"

#include <exception>
#include <iostream>

// Usage: fnv64_x64_tests [substring]  -- runs every case whose name contains the substring.
int main(int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : std::string();
    int ran = 0;
    int failed = 0;
    for (const auto& entry : test::registry())
    {
        if (!only.empty() && entry.name.find(only) == std::string::npos)
            continue;
        ++ran;
        try
        {
            entry.run();
            std::cout << "ok   " << entry.name << "\n";
        }
        catch (const std::exception& error)
        {
            ++failed;
            std::cout << "FAIL " << entry.name << "\n     " << error.what() << "\n";
        }
        catch (...)
        {
            ++failed;
            std::cout << "FAIL " << entry.name << " (unknown exception)\n";
        }
    }

    std::cout << (ran - failed) << "/" << ran << " passed\n";
    return failed == 0 && ran != 0 ? 0 : 1;
}
