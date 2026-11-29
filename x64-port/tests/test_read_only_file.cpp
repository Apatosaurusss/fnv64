#include "read_only_file.hpp"
#include "test_support.hpp"

#include <chrono>

TEST_CASE(read_only_file_keeps_its_position_after_rejected_reads)
{
    struct Fixture
    {
        std::filesystem::path path = std::filesystem::temp_directory_path() /
            ("fnv64-cursor-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()));
        ~Fixture() { std::error_code ignored; std::filesystem::remove(path, ignored); }
    } fixture;
    {
        std::ofstream output(fixture.path, std::ios::binary);
        output.write("ab", 2);
        output.close();
        CHECK(static_cast<bool>(output));
    }

    ReadOnlyFile input(fixture.path);
    CHECK(static_cast<bool>(input));
    CHECK(input.seek(1));
    CHECK(input.read_exact(nullptr, 0));
    CHECK(!input.read_exact(nullptr, 1));
    char bytes[2]{};
    CHECK(!input.read_exact(bytes, sizeof bytes));
    CHECK_EQ(input.position(), 1u);
    CHECK(input.read_exact(bytes, 1));
    CHECK_EQ(bytes[0], 'b');
    CHECK_EQ(input.position(), input.size());
}
