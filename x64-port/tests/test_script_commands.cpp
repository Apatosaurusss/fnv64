#include "script_commands.hpp"
#include "test_support.hpp"

#include <cstring>

// Expected values come from reading g_scriptCommands out of the retail image (tests/probe). The spot checks name the
// commands the script survey used as its worked example.
TEST_CASE(script_command_table_has_the_engine_order)
{
    CHECK_EQ(script_commands::kCount, 640u);
    CHECK_EQ(script_commands::at(0).opcode, 0x1000u);
    CHECK_EQ(std::string(script_commands::at(0).name), std::string("UnusedFunction0"));
    CHECK_EQ(std::string(script_commands::at(1).name), std::string("GetDistance"));
    CHECK_EQ(std::string(script_commands::at(2).name), std::string("AddItem"));

    // The survey's example: GetStage is table index 58, opcode 0x103a.
    CHECK_EQ(script_commands::find(0x103au), 58u);
    CHECK_EQ(std::string(script_commands::name_at(58)), std::string("GetStage"));
}

TEST_CASE(script_command_opcodes_are_0x1000_plus_index)
{
    for (std::size_t i = 0; i < script_commands::kCount; ++i)
        CHECK_EQ(script_commands::at(i).opcode, static_cast<std::uint16_t>(0x1000u + i));
}

TEST_CASE(script_command_names_are_present)
{
    for (std::size_t i = 0; i < script_commands::kCount; ++i)
        CHECK(std::strlen(script_commands::at(i).name) > 0);
}

TEST_CASE(script_command_lookup_round_trips)
{
    for (std::size_t i = 0; i < script_commands::kCount; ++i)
    {
        const auto opcode = script_commands::at(i).opcode;
        const std::size_t found = script_commands::find(opcode);
        CHECK(found < script_commands::kCount);
        CHECK_EQ(script_commands::at(found).opcode, opcode);
    }

    // Anything outside the table's opcode range is not a command.
    CHECK_EQ(script_commands::find(0x0000u), script_commands::kCount);
    CHECK_EQ(script_commands::find(0x2000u), script_commands::kCount);
    CHECK_EQ(std::string(script_commands::name_at(script_commands::kCount)), std::string(""));
}
