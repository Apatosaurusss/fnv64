#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESObjectSTAT (form type 32), the first type ported end to end.
//
// Reference shape: TESForm, TESModel, TESObject/TESBoundObject, TESFullName, then the static's own sound fields; the
// reference asserts 0x58. The port keeps the values other subsystems read - the model path and the bound volume - and
// lets the compiler choose the size.

// OBND: two corners of an axis-aligned box, each three int16 (TESBoundObject::LoadBoundData, 0x0050e810, reads exactly
// 12 bytes into two ShortPoint3s). GetBoundSize (0x0050ebf0) is 0.5 * length(max - min), the constant at 0x01011588
// being the double 0.5.
struct BoundVolume
{
    std::int16_t min[3] = {0, 0, 0};
    std::int16_t max[3] = {0, 0, 0};
    bool present = false;

    // Half the box diagonal, in the units the record stores (short).
    float radius() const noexcept;
};

// What a STAT record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct StatFields
{
    std::string editorId;
    std::string model;
    BoundVolume bounds;
    std::uint8_t passThroughSoundIndex = 0xff;   // BRUS; the engine clamps anything above 10 to 0xff
    FormId randomSound = 0;                      // RNAM
    std::string error;
};

// TESObjectSTAT::Load (0x0051b280): EDID, OBND, MODL, BRUS, RNAM. MODT/MODD/MOSD/MODS are model flags, a texture list
// and a swap list, not paths, and are skipped until their consumers exist. Unknown tags are ignored, as the reference
// has no default case.
StatFields decode_stat(const std::uint8_t* payload, std::size_t size);

class TESObjectSTAT : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 32;
    TESObjectSTAT() noexcept { set_form_type(kFormType); }
    explicit TESObjectSTAT(StatFields fields);
    ~TESObjectSTAT() override = default;

    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    std::uint8_t pass_through_sound_index() const noexcept { return passThroughSoundIndex_; }
    FormId random_sound() const noexcept { return randomSound_; }

    // The override pair: ClearData/InitializeComponent then LoadForm. reset keeps the model's capacity; assign copies
    // the later record's values over it.
    void reset() noexcept;
    void assign(const StatFields& fields);

private:
    std::string model_;
    BoundVolume bounds_;
    std::uint8_t passThroughSoundIndex_ = 0xff;
    FormId randomSound_ = 0;
};

// The factory entry: decodes the record and constructs the object in place. Registers type 32.
FormBase* construct_stat_record(void* memory, const void* record, std::size_t recordBytes);

// Registers every ported type with the factory. Idempotent, so main and the tests can both call it.
void register_builtin_forms();
