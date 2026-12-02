#include "form_factory.hpp"
#include "form_registry.hpp"
#include "tes_grass.hpp"
#include "tes_menu_icon.hpp"
#include "tes_message.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace
{
void put_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value & 0xff));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}

void put_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xff));
}

void put_tag(std::vector<std::uint8_t>& out, const char* tag, const std::vector<std::uint8_t>& data)
{
    out.insert(out.end(), tag, tag + 4);
    put_u16(out, static_cast<std::uint16_t>(data.size()));
    out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> text(const char* value)
{
    return std::vector<std::uint8_t>(value, value + std::strlen(value) + 1);
}

std::vector<std::uint8_t> u32(std::uint32_t value)
{
    std::vector<std::uint8_t> data;
    put_u32(data, value);
    return data;
}

std::vector<std::uint8_t> obnd(std::int16_t minX, std::int16_t minY, std::int16_t minZ, std::int16_t maxX,
                               std::int16_t maxY, std::int16_t maxZ)
{
    std::vector<std::uint8_t> data;
    for (const auto value : {minX, minY, minZ, maxX, maxY, maxZ})
        put_u16(data, static_cast<std::uint16_t>(value));
    return data;
}

FormBase* make_test_icon(void* memory, void*)
{
    return new (memory) BGSMenuIcon();
}

FormBase* make_test_grass(void* memory, void*)
{
    return new (memory) TESGrass();
}

FormBase* make_test_message(void* memory, void* user)
{
    return new (memory) BGSMessage(std::move(*static_cast<MessageFields*>(user)));
}
} // namespace

TEST_CASE(decode_message_reads_flags_icon_bounds_and_items)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("TutorialMessage"));
    put_tag(payload, "OBND", obnd(-1, -2, -3, 10, 20, 30));
    put_tag(payload, "DESC", text("Press W to move."));
    put_tag(payload, "FULL", text("Tutorial"));
    put_tag(payload, "INAM", u32(0x00012345));
    // Message Box and Auto Display.
    put_tag(payload, "DNAM", u32(3));
    put_tag(payload, "TNAM", u32(5));

    put_tag(payload, "ITXT", text("Continue"));
    put_tag(payload, "ISCR", std::vector<std::uint8_t>{0xde, 0xad});
    // CTAD belongs to the current button and is skipped.
    put_tag(payload, "CTAD", std::vector<std::uint8_t>(28, 0));

    put_tag(payload, "ITXT", text("Leave"));
    put_tag(payload, "SCDA", std::vector<std::uint8_t>{1, 2, 3});

    const auto fields = decode_message(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("TutorialMessage"));
    CHECK_EQ(fields.description, std::string("Press W to move."));
    CHECK_EQ(fields.fullName, std::string("Tutorial"));
    CHECK_EQ(fields.icon, 0x00012345u);
    CHECK_EQ(fields.flags, 3u);
    CHECK_EQ(fields.displayTime, 5u);
    CHECK(fields.bounds.present);
    CHECK_EQ(fields.bounds.min[0], -1);
    CHECK_EQ(fields.bounds.min[2], -3);
    CHECK_EQ(fields.bounds.max[2], 30);

    CHECK_EQ(fields.menuItems.size(), std::size_t{2});
    CHECK_EQ(fields.menuItems[0].text, std::string("Continue"));
    CHECK_EQ(fields.menuItems[0].script.size(), std::size_t{2});
    CHECK_EQ(fields.menuItems[0].script[0], 0xdeu);
    CHECK_EQ(fields.menuItems[0].script[1], 0xadu);
    CHECK_EQ(fields.menuItems[1].text, std::string("Leave"));
    CHECK_EQ(fields.menuItems[1].script.size(), std::size_t{3});
    CHECK_EQ(fields.menuItems[1].script[0], 1u);
    CHECK_EQ(fields.menuItems[1].script[2], 3u);
}

TEST_CASE(decode_message_uses_reset_defaults)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("Bare"));

    const auto fields = decode_message(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("Bare"));
    CHECK(fields.fullName.empty());
    CHECK(fields.description.empty());
    CHECK_EQ(fields.icon, 0u);
    // ResetFormData: iFlags = 1, iDisplayTime = 2.
    CHECK_EQ(fields.flags, 1u);
    CHECK_EQ(fields.displayTime, 2u);
    CHECK_EQ(fields.bounds.present, false);
    CHECK(fields.menuItems.empty());
}

TEST_CASE(decode_message_rejects_short_fixed_size_chunks)
{
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "OBND", std::vector<std::uint8_t>(11, 0));
        const auto fields = decode_message(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "INAM", std::vector<std::uint8_t>{1, 2});
        const auto fields = decode_message(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "DNAM", std::vector<std::uint8_t>{1, 2, 3});
        const auto fields = decode_message(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, "TNAM", std::vector<std::uint8_t>{1, 2, 3});
        const auto fields = decode_message(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(decode_message_rejects_short_item_header)
{
    {
        // An ITXT with no text byte cannot hold even the optional terminator.
        std::vector<std::uint8_t> payload;
        put_tag(payload, "ITXT", std::vector<std::uint8_t>{});
        const auto fields = decode_message(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
    {
        // A truncated subrecord header at the item boundary is malformed too.
        std::vector<std::uint8_t> payload{'I', 'T', 'X'};
        const auto fields = decode_message(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(message_constructs_through_the_factory)
{
    register_message_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("VaultTutorial"));
    put_tag(payload, "DESC", text("Welcome to Vault 101."));
    put_tag(payload, "FULL", text("Vault Tutorial"));
    put_tag(payload, "INAM", u32(0x00012345));
    put_tag(payload, "DNAM", u32(1));
    put_tag(payload, "TNAM", u32(4));
    put_tag(payload, "ITXT", text("Continue"));
    put_tag(payload, "ISCR", std::vector<std::uint8_t>{0x50, 0x4b, 0x03, 0x04});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(98, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 98u);

    auto* message = static_cast<BGSMessage*>(form);
    CHECK_EQ(message->editor_id(), std::string("VaultTutorial"));
    CHECK_EQ(message->description(), std::string("Welcome to Vault 101."));
    CHECK_EQ(message->full_name(), std::string("Vault Tutorial"));
    CHECK_EQ(message->icon(), 0x00012345u);
    CHECK_EQ(message->flags(), 1u);
    CHECK(message->is_message_box());
    CHECK(!message->is_auto_display());
    CHECK_EQ(message->display_time(), 4u);
    CHECK_EQ(message->menu_items().size(), std::size_t{1});
    CHECK_EQ(message->menu_items()[0].text, std::string("Continue"));
    CHECK_EQ(message->menu_items()[0].script.size(), std::size_t{4});
    form->~FormBase();
}

TEST_CASE(message_factory_refuses_a_malformed_record)
{
    register_message_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "DNAM", std::vector<std::uint8_t>{1, 2});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    CHECK(construct_form(98, memory, payload.data(), payload.size(), &error) == nullptr);
    CHECK(error != nullptr);
}

TEST_CASE(message_icon_reference_uses_checked_form_id_lookup)
{
    PooledAllocator allocator;
    FormRegistry registry(allocator);
    constexpr FormId iconId = 0x01000100u;
    constexpr FormId wrongTypeId = 0x01000200u;
    constexpr FormId validMessageId = 0x01000300u;
    constexpr FormId invalidMessageId = 0x01000400u;
    const auto iconHandle = registry.create(iconId, BGSMenuIcon::kFormType, 0, sizeof(BGSMenuIcon), &make_test_icon,
                                              nullptr);
    const auto wrongTypeHandle = registry.create(wrongTypeId, TESGrass::kFormType, 0, sizeof(TESGrass),
                                                  &make_test_grass, nullptr);
    MessageFields validFields;
    validFields.icon = iconId;
    const auto validHandle = registry.create(validMessageId, BGSMessage::kFormType, 0, sizeof(BGSMessage),
                                              &make_test_message, &validFields);
    MessageFields invalidFields;
    invalidFields.icon = wrongTypeId;
    const auto invalidHandle = registry.create(invalidMessageId, BGSMessage::kFormType, 0, sizeof(BGSMessage),
                                                &make_test_message, &invalidFields);
    CHECK(iconHandle != kInvalidHandle);
    CHECK(wrongTypeHandle != kInvalidHandle);
    CHECK(validHandle != kInvalidHandle);
    CHECK(invalidHandle != kInvalidHandle);

    auto* validMessage = registry.find_as<BGSMessage>(validMessageId);
    CHECK(!validMessage->resolve_icon_reference(registry).missing);
    CHECK_EQ(validMessage->icon(), iconId);
    auto* invalidMessage = registry.find_as<BGSMessage>(invalidMessageId);
    CHECK(invalidMessage->resolve_icon_reference(registry).missing);
    CHECK_EQ(invalidMessage->icon(), 0u);
    CHECK(!invalidMessage->resolve_icon_reference(registry).missing);

    CHECK(registry.destroy(invalidHandle));
    CHECK(registry.destroy(validHandle));
    CHECK(registry.destroy(wrongTypeHandle));
    CHECK(registry.destroy(iconHandle));
}
