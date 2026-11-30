#include "script_tables.hpp"
#include "test_support.hpp"

#include <cstring>

TEST_CASE(script_block_table_matches_the_image)
{
    using namespace script_tables;
    CHECK_EQ(kBlockCount, 38u);
    CHECK_EQ(block(0).id, 0);
    CHECK_EQ(std::string(block(0).name), std::string("GameMode"));
    CHECK_EQ(std::string(block(2).name), std::string("OnActivate"));
    CHECK_EQ(block(37).id, 37);
    CHECK_EQ(std::string(block(37).name), std::string("OnNPCActivate"));

    CHECK_EQ(std::string(block_name(0)), std::string("GameMode"));
    CHECK_EQ(std::string(block_name(37)), std::string("OnNPCActivate"));
    CHECK_EQ(std::string(block_name(38)), std::string(""));
}

TEST_CASE(script_console_table_matches_the_image)
{
    using namespace script_tables;
    CHECK_EQ(kConsoleCount, 206u);
    CHECK_EQ(console(0).opcode, 0x100u);
    CHECK_EQ(std::string(console(0).name), std::string("Show"));
    CHECK_EQ(std::string(console(0).shortName), std::string("TST"));
    CHECK_EQ(console(205).opcode, 0x1cdu);

    CHECK_EQ(std::string(console_name(0x103)), std::string("ShowQuests"));
    // Opcodes are contiguous from 0x100, which is what GetFunctionByOpcode assumes for this table.
    for (std::size_t i = 0; i < kConsoleCount; ++i)
        CHECK_EQ(console(i).opcode, static_cast<std::uint16_t>(0x100u + i));

    CHECK_EQ(std::string(console_name(0x1ceu)), std::string(""));
}
