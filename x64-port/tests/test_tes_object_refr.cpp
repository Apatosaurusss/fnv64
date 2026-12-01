#include "form_factory.hpp"
#include "form_registry.hpp"
#include "tes_object_refr.hpp"
#include "test_support.hpp"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace
{
FormBase* make_owner_form(void* memory, void*)
{
    return new (memory) FormBase();
}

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

void put_f32(std::vector<std::uint8_t>& out, float value)
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    put_u32(out, bits);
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

std::vector<std::uint8_t> transform(std::initializer_list<float> values)
{
    std::vector<std::uint8_t> data;
    for (const float value : values)
        put_f32(data, value);
    return data;
}
} // namespace

TEST_CASE(decode_refr_reads_the_reference_transform)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "EDID", text("CrateRef"));
    put_tag(payload, "NAME", std::vector<std::uint8_t>{0x45, 0x23, 0x01, 0x00});
    put_tag(payload, "DATA", transform({1.0f, 2.0f, 3.0f, 0.1f, 0.2f, 7.0f}));
    put_tag(payload, "XSCL", transform({2.0f}));
    put_tag(payload, "XESP", std::vector<std::uint8_t>{0x46, 0x23, 0x01, 0x00, 1, 0, 0, 0});
    put_tag(payload, "XOWN", std::vector<std::uint8_t>{0x78, 0x56, 0x34, 0x12});
    put_tag(payload, "XRNK", std::vector<std::uint8_t>{0xff, 0xff, 0xff, 0xff});

    const auto fields = decode_refr(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.editorId, std::string("CrateRef"));
    CHECK_EQ(fields.base, 0x00012345u);
    CHECK(fields.hasTransform);
    CHECK_EQ(fields.position[0], 1.0f);
    CHECK_EQ(fields.position[2], 3.0f);
    CHECK_EQ(fields.rotation[0], 0.1f);
    CHECK(std::fabs(fields.rotation[2] - 7.0f) < 1e-6f);   // wrapped by the object, not the decoder
    CHECK_EQ(fields.scale, 2.0f);
    CHECK_EQ(fields.enableParent, 0x00012346u);
    CHECK_EQ(fields.enableParentFlags, 1u);
    CHECK(fields.hasOwner);
    CHECK_EQ(fields.owner, 0x12345678u);  // retained as a 32-bit FormID, never narrowed to a pointer
    CHECK(fields.hasFactionRank);
    CHECK_EQ(fields.factionRank, -1);
}

TEST_CASE(decode_refr_extra_owner_and_rank_match_readchunkint_width)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "XOWN", std::vector<std::uint8_t>{0x34, 0x12});
    put_tag(payload, "XRNK", std::vector<std::uint8_t>{1, 2, 3, 4, 5});

    const auto fields = decode_refr(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK(fields.hasOwner);
    CHECK_EQ(fields.owner, 0x00001234u);  // short ReadChunkInt input keeps zero-initialized high bytes
    CHECK(fields.hasFactionRank);
    CHECK_EQ(fields.factionRank, 0x00030201);  // GetChunkData caps oversized fixed-width chunks at three bytes
}

TEST_CASE(decode_refr_defaults_without_data_or_scale)
{
    std::vector<std::uint8_t> payload;
    put_tag(payload, "NAME", std::vector<std::uint8_t>{0x45, 0x23, 0x01, 0x00});

    const auto fields = decode_refr(payload.data(), payload.size());
    CHECK(fields.error.empty());
    CHECK_EQ(fields.hasTransform, false);
    CHECK_EQ(fields.position[1], 0.0f);
    CHECK_EQ(fields.scale, 1.0f);   // the reference default
}

TEST_CASE(decode_refr_rejects_short_fixed_chunks)
{
    std::vector<std::uint8_t> shortData;
    put_tag(shortData, "DATA", std::vector<std::uint8_t>(12, 0));
    CHECK(!decode_refr(shortData.data(), shortData.size()).error.empty());

    std::vector<std::uint8_t> shortScale;
    put_tag(shortScale, "XSCL", std::vector<std::uint8_t>(2, 0));
    CHECK(!decode_refr(shortScale.data(), shortScale.size()).error.empty());

    std::vector<std::uint8_t> shortName;
    put_tag(shortName, "NAME", std::vector<std::uint8_t>(2, 0));
    CHECK(!decode_refr(shortName.data(), shortName.size()).error.empty());
}

TEST_CASE(refr_requires_a_base_and_normalises_the_transform)
{
    register_builtin_forms();

    std::vector<std::uint8_t> payload;
    put_tag(payload, "NAME", std::vector<std::uint8_t>{0x45, 0x23, 0x01, 0x00});
    put_tag(payload, "DATA", transform({0.0f, 0.0f, 64.0f, 0.0f, 0.0f, 7.0f}));
    put_tag(payload, "XOWN", std::vector<std::uint8_t>{0x89, 0x67, 0x45, 0x23});
    put_tag(payload, "XRNK", std::vector<std::uint8_t>{2, 0, 0, 0});

    alignas(FormBase) unsigned char memory[512] = {};
    const char* error = nullptr;
    FormBase* form = construct_form(58, memory, payload.data(), payload.size(), &error);
    CHECK(form != nullptr);
    CHECK(error == nullptr);
    CHECK_EQ(form->form_type(), 58u);

    auto* refr = static_cast<TESObjectREFR*>(form);
    CHECK(refr->has_base());
    CHECK_EQ(refr->base(), 0x00012345u);
    CHECK_EQ(refr->position()[2], 64.0f);
    CHECK(refr->has_owner());
    CHECK_EQ(refr->owner(), 0x23456789u);
    CHECK(refr->has_faction_rank());
    CHECK_EQ(refr->faction_rank(), 2);
    // InitItem wraps Z into one turn.
    CHECK(std::fabs(refr->rotation()[2] - std::fmod(7.0f, 6.2831853f)) < 1e-5f);
    refr->reset();
    CHECK_EQ(refr->has_owner(), false);
    CHECK_EQ(refr->has_faction_rank(), false);
    form->~FormBase();

    // No NAME means the engine's Load returns false, so the record is dropped.
    std::vector<std::uint8_t> noBase;
    put_tag(noBase, "DATA", transform({0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}));
    alignas(FormBase) unsigned char other[512] = {};
    CHECK(construct_form(58, other, noBase.data(), noBase.size(), &error) == nullptr);
}

TEST_CASE(refr_resolves_owner_id_through_registry_without_retaining_pointer)
{
    constexpr FormId ownerId = 0x01001234u;
    RefrFields fields;
    fields.owner = ownerId;
    fields.hasOwner = true;
    TESObjectREFR reference(fields);

    FormRegistry registry;
    CHECK(reference.resolve_owner(registry) == nullptr);
    const auto handle = registry.create(ownerId, 6, 0, sizeof(FormBase), &make_owner_form, nullptr);
    CHECK(handle != kInvalidHandle);
    FormBase* owner = registry.find(ownerId);
    CHECK(owner != nullptr);
    CHECK(reference.resolve_owner(registry) == owner);

    CHECK(registry.destroy(handle));
    CHECK(reference.resolve_owner(registry) == nullptr);
    CHECK_EQ(reference.owner(), ownerId);  // only the stable serialized ID lives in the REFR
}

TEST_CASE(refr_resolves_only_live_bound_object_base_forms)
{
    constexpr FormId baseId = 0x01005678u;
    RefrFields fields;
    fields.base = baseId;
    TESObjectREFR reference(fields);

    FormRegistry registry;
    CHECK(reference.resolve_base(registry) == nullptr);
    const auto bound = registry.create(baseId, 32, 0, sizeof(FormBase), &make_owner_form, nullptr);
    CHECK(bound != kInvalidHandle);
    CHECK(reference.resolve_base(registry) == registry.find(baseId));

    CHECK(registry.destroy(bound));
    CHECK(reference.resolve_base(registry) == nullptr);

    const auto ordinary = registry.create(baseId, 6, 0, sizeof(FormBase), &make_owner_form, nullptr);
    CHECK(ordinary != kInvalidHandle);
    CHECK(registry.find(baseId) != nullptr);
    CHECK(reference.resolve_base(registry) == nullptr);
}
