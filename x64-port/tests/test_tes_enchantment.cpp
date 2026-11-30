#include "form_factory.hpp"
#include "tes_enchantment.hpp"
#include "test_support.hpp"

#include <cstdint>
#include <cstring>
#include <string>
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
    for (int shift = 0; shift < 32; shift += 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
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

std::vector<std::uint8_t> form_id(std::uint32_t id)
{
    std::vector<std::uint8_t> data;
    put_u32(data, id);
    return data;
}

// The 16-byte ENIT: type, charge amount, cost, flags plus three unused bytes (retail data leaves them non-zero).
std::vector<std::uint8_t> enit(std::uint32_t type, std::uint32_t chargeAmount, std::uint32_t cost,
                               std::uint8_t flags, std::uint8_t unused = 0)
{
    std::vector<std::uint8_t> data;
    put_u32(data, type);
    put_u32(data, chargeAmount);
    put_u32(data, cost);
    data.push_back(flags);
    data.insert(data.end(), 3, unused);
    return data;
}

// MagicEffectEntry/EFIT: magnitude, area, duration, range/type, actor value.
std::vector<std::uint8_t> effect_data(std::int32_t magnitude, std::uint32_t area, std::uint32_t duration,
                                      std::uint32_t range, std::int32_t actorValue)
{
    std::vector<std::uint8_t> data;
    put_u32(data, static_cast<std::uint32_t>(magnitude));
    put_u32(data, area);
    put_u32(data, duration);
    put_u32(data, range);
    put_u32(data, static_cast<std::uint32_t>(actorValue));
    return data;
}
} // namespace

TEST_CASE(decode_enchantment_reads_enit_and_effects_in_order)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EnchWeapon"));
    put_tag(payload, "FULL", text("Fire Damage"));
    put_tag(payload, "ENIT", enit(2, 100, 25, 0x04, 0xab));
    put_tag(payload, "ZZZZ", {0xaa, 0xbb});
    put_tag(payload, "EFID", form_id(0x00023456));
    put_tag(payload, "EFIT", effect_data(10, 0, 5, 0, 16));
    put_tag(payload, "EFID", form_id(0x00023457));
    put_tag(payload, "EFIT", effect_data(2, 40, 0, 2, -1));
    put_tag(payload, "CTDA", std::vector<std::uint8_t>(28, 0)); // conditions are not part of this data-only type
    put_tag(payload, "EFID", form_id(0x00023458));
    put_tag(payload, "EFIT", effect_data(7, 0, 0, 1, 32));

    const auto fields = decode_enchantment(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EnchWeapon"));
    CHECK_EQ(fields.fullName, std::string("Fire Damage"));
    CHECK_EQ(fields.enchantmentType, 2u);
    CHECK_EQ(fields.chargeAmount, 100u);
    CHECK_EQ(fields.cost, 25u);
    CHECK_EQ(fields.flags, 0x04u);

    CHECK_EQ(fields.effects.size(), static_cast<std::size_t>(3));
    CHECK_EQ(fields.effects[0].effect, 0x00023456u);
    CHECK_EQ(fields.effects[0].magnitude, 10);
    CHECK_EQ(fields.effects[0].area, 0u);
    CHECK_EQ(fields.effects[0].duration, 5u);
    CHECK_EQ(fields.effects[0].range, 0u);
    CHECK_EQ(fields.effects[0].actorValue, 16);
    CHECK_EQ(fields.effects[1].effect, 0x00023457u);
    CHECK_EQ(fields.effects[1].magnitude, 2);
    CHECK_EQ(fields.effects[1].area, 40u);
    CHECK_EQ(fields.effects[1].duration, 0u);
    CHECK_EQ(fields.effects[1].range, 2u);
    CHECK_EQ(fields.effects[1].actorValue, -1);
    CHECK_EQ(fields.effects[2].effect, 0x00023458u);
    CHECK_EQ(fields.effects[2].magnitude, 7);
    CHECK_EQ(fields.effects[2].duration, 0u);
    CHECK_EQ(fields.effects[2].range, 1u);
    CHECK_EQ(fields.effects[2].actorValue, 32);
}

TEST_CASE(decode_enchantment_defaults_when_optional_tags_are_missing)
{
    // Only EDID: the defaults are EnchantmentItem::ResetFormData's, type 2 and -1/-1 for charge and cost.
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("EmptyEnch"));

    const auto fields = decode_enchantment(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("EmptyEnch"));
    CHECK(fields.fullName.empty());
    CHECK_EQ(fields.enchantmentType, 2u);
    CHECK_EQ(fields.chargeAmount, 0xffffffffu);
    CHECK_EQ(fields.cost, 0xffffffffu);
    CHECK_EQ(fields.flags, 0u);
    CHECK(fields.effects.empty());
}

TEST_CASE(decode_enchantment_rejects_short_fixed_size_chunks)
{
    struct ShortChunk
    {
        const char* tag;
        std::vector<std::uint8_t> data;
    };

    const std::vector<ShortChunk> chunks{
        {"ENIT", std::vector<std::uint8_t>(15, 0)},
        {"ENIT", std::vector<std::uint8_t>(12, 0)},
        {"EFID", std::vector<std::uint8_t>{1, 2, 3}},
        {"EFIT", std::vector<std::uint8_t>(19, 0)},
    };

    for (const auto& chunk : chunks)
    {
        std::vector<std::uint8_t> payload;
        put_tag(payload, chunk.tag, chunk.data);
        const auto fields = decode_enchantment(payload.data(), payload.size());
        CHECK(!fields.error.empty());
    }
}

TEST_CASE(enchantment_constructs_through_the_factory)
{
    register_enchantment_form();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("FactoryEnch"));
    put_tag(payload, "FULL", text("Factory Enchantment"));
    put_tag(payload, "ENIT", enit(3, 0, 15, 0x02, 0xcd));
    put_tag(payload, "EFID", form_id(0x00034567));
    put_tag(payload, "EFIT", effect_data(4, 0, 3, 1, 32));

    alignas(FormBase) unsigned char memory[1024] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(EnchantmentItem::kFormType, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 19u);

    auto* enchantment = static_cast<EnchantmentItem*>(form);
    CHECK_EQ(enchantment->editor_id(), std::string("FactoryEnch"));
    CHECK_EQ(enchantment->full_name(), std::string("Factory Enchantment"));
    CHECK_EQ(enchantment->enchantment_type(), 3u);
    CHECK_EQ(enchantment->charge_amount(), 0u);
    CHECK_EQ(enchantment->cost(), 15u);
    CHECK_EQ(enchantment->flags(), 0x02u);
    CHECK_EQ(enchantment->effects().size(), static_cast<std::size_t>(1));
    CHECK_EQ(enchantment->effects()[0].effect, 0x00034567u);
    CHECK_EQ(enchantment->effects()[0].magnitude, 4);
    CHECK_EQ(enchantment->effects()[0].duration, 3u);
    CHECK_EQ(enchantment->effects()[0].range, 1u);
    CHECK_EQ(enchantment->effects()[0].actorValue, 32);
    form->~FormBase();
}
