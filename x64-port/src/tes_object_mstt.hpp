#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT

// BGSMovableStatic (form type 34, record MSTT).
//
// Reference shape: TESObjectSTAT (TESBoundObject + TESModelTextureSwap), TESFullName and BGSDestructibleObjectForm, plus
// TESSound* pSoundLoop at +0x6c and the byte `data` at +0x70; the reference asserts 0x74. The port keeps the values the
// record supplies - model path, bound volume, full name, script slot, looping sound and the data byte - and lets the
// compiler choose the size.
//
// BGSMovableStatic::BGSMovableStatic is 0x004fba00, InitializeComponent 0x004fbb50 (clears pSoundLoop), Load 0x004fbc70,
// Save 0x004fbf20, Copy 0x004fbfe0 and Compare 0x004fc080. OBND reuses BoundVolume (TESBoundObject::LoadBoundData,
// 0x0050e810, reads 12 bytes; GetBoundSize is 0x0050ebf0).
//
// Load's switch (0x004fbc70) is EDID, OBND, FULL, MODL/MODT/MODD/MOSD (model data), MODS (the texture-swap list),
// DEST/DSTD (BGSDestructibleObjectForm::LoadDestructibleData), DATA (one byte into `data` at +0x70) and SNAM (a TESSound*
// into pSoundLoop at +0x6c; MobileObject_SetTalkingActivatorRef, 0x004fbf00, is the shell's name for that store).
//
// The reference switch has no SCRI case, so retail MSTT data leaves the script slot zero. The field and its decode are
// kept because an MSTT is consumed through the same ACTI-shaped path as a movable activator; it is a superset of what
// the reference reads and never changes the interpretation of another tag.

// What an MSTT record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct MsttFields
{
    std::string editorId;            // EDID
    std::string model;               // MODL only
    BoundVolume bounds;              // OBND
    std::string fullName;            // FULL; TESFullName::LoadFullNameChunk
    FormId script = 0;               // SCRI; accepted for ACTI parity, absent from the reference's MSTT switch
    FormId loopingSound = 0;         // SNAM; TESSound* pSoundLoop (+0x6c)
    std::uint8_t data = 0;           // DATA; the one-byte field at +0x70 copied by TESForm_LoadData
    std::string error;
};

// Load's switch: EDID, OBND, FULL, MODL (MODT/MODD/MOSD/MODS are model data, not paths), SCRI, SNAM and DATA. Unknown
// tags are ignored, as the reference has no default case. A fixed-size chunk shorter than its reader is an error rather
// than a default: OBND needs 12 bytes, SNAM/SCRI 4 and DATA at least 1.
MsttFields decode_mstt(const std::uint8_t* payload, std::size_t size);

class BGSMovableStatic : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 34;
    BGSMovableStatic() noexcept { set_form_type(kFormType); }
    explicit BGSMovableStatic(MsttFields fields);
    ~BGSMovableStatic() override = default;

    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId script() const noexcept { return script_; }
    FormId looping_sound() const noexcept { return loopingSound_; }
    // The reference calls this byte `data`; Compare (0x004fc080) is the only reader outside Load.
    std::uint8_t data() const noexcept { return data_; }

private:
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    FormId script_ = 0;
    FormId loopingSound_ = 0;
    std::uint8_t data_ = 0;
};

// The factory entry: decodes the record and constructs the object in place. Registers type 34.
FormBase* construct_mstt_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 34 with the factory. Idempotent in effect: a second call is refused by register_form_constructor.
void register_mstt_form();
