#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI

class FormRegistry;

// TESObjectANIO (form type 77, 0x4d): an animated object, a model paired with an idle animation.
//
// Reference shape: TESForm then TESModelTextureSwap, plus one member; the reference asserts 0x3c, which is
// 0x18 (TESForm) + 0x20 (TESModelTextureSwap) + 4 (pIdleAnim). The loader still dispatches OBND to the TESForm
// virtual readOBNDSubRecord, so the port keeps the box alongside the model the way STAT and ACTI do.
//
// TESObjectANIO::LoadForm is 0x00511b20 (vtable slot 8, the reference's loader), the constructor 0x00511950, InitItem
// 0x00511a90, the destructor 0x00511a10, Save 0x00511d10, Copy 0x00511d70 and Compare 0x00511dc0. OBND reuses
// BoundVolume, whose radius is BoundVolume::radius (TESBoundObject::GetBoundSize, 0x0050ebf0).

// What an ANIO record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct AnioFields
{
    std::string editorId;                        // EDID; SetEditorID_AtRuntime reads at most 0x200 bytes
    std::string model;                           // MODL only; MODT/MODD/MOSD/MODS are model data, not paths
    BoundVolume bounds;                          // OBND; readOBNDSubRecord, 12 bytes
    std::string fullName;                        // FULL; the retail switch has no case (no TESFullName base)
    FormId idleAnim = 0;                         // DATA, a 4-byte FormID; pIdleAnim at +0x38
    std::string error;
};

// LoadForm's switch: EDID (0x44494445), OBND (0x444e424f), MODL/MODT/MODD/MOSD (0x4c444f4d/0x54444f4d/0x44444f4d/
// 0x44534f4d, only MODL is a path), MODS (0x53444f4d, count-prefixed texture swap) and DATA (0x41544144, the idle
// animation FormID; GetChunkData(&formID) reads 4 bytes). Unknown tags are ignored, as the reference has no default
// case. A fixed-size chunk shorter than its reader is an error rather than a default.
AnioFields decode_anio(const std::uint8_t* payload, std::size_t size);

struct AnioReferenceResolution
{
    bool missingIdleAnimation = false;
};

class TESObjectANIO : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 77;
    TESObjectANIO() noexcept { set_form_type(kFormType); }
    explicit TESObjectANIO(AnioFields fields);
    ~TESObjectANIO() override = default;

    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId idle_anim() const noexcept { return idleAnim_; }
    // FormID lookup fragment of InitItem; model texture-swap initialization is still separate.
    AnioReferenceResolution resolve_idle_anim_reference(const FormRegistry& registry);

private:
    std::string model_;
    BoundVolume bounds_;
    std::string fullName_;
    FormId idleAnim_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_anio_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 77 with the factory. Safe to call more than once.
void register_anio_form();
