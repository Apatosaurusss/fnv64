#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT

// BGSAddonNode (ADDN, form type 88). The reference asserts 0x60.
//
// Reference shape: TESBoundObject and TESModelTextureSwap, then the runtime members iIndex (+0x50), pSound (+0x54),
// AddonData (+0x58: uint16 addon-node index, uint8 entry-type flags, one pad byte) and iMasterParticleSystemIndex
// (+0x5c). The port keeps the model path, the bound volume and those values, and lets the compiler choose the size.
//
// BGSAddonNode::Load is 0x004f8d50, the constructor 0x004f8b00, ResetFormData 0x004f8c50, InitItem 0x004f8c90 and
// IsMasterParticleSystem 0x00448bf0. OBND reuses BoundVolume (TESBoundObject::LoadBoundData, 0x0050e810).

// What an ADDN record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct AddnFields
{
    std::string editorId;              // EDID; Load caps the copy at 0x200 bytes
    std::string model;                 // MODL
    BoundVolume bounds;                // OBND
    std::int32_t nodeIndex = -1;       // DATA; iIndex. The constructor initialises it to -1 and ResetFormData keeps it
    FormId sound = 0;                  // SNAM; pSound, a TESSound form
    std::uint16_t addonNodeIndex = 0;  // DNAM bytes 0-1; AddonData::m_usAddonNodeIndex
    std::uint8_t entryTypeFlags = 0;   // DNAM byte 2; AddonData::m_ucEntryType, bit 0 IS_MASTER_PARTICLE_SYSTEM
    // +0x5c. The reference's iMasterParticleSystemIndex (old uiParticleSystemIndex). DNAM does not carry it: when the
    // master bit is set, Load stores DAT_011c8054 and bumps that loader-wide counter. The port keeps the 32-bit slot,
    // but does not reproduce the process-wide counter, so it stays at its default unless a caller assigns it.
    FormId masterParticleSystem = 0;
    std::string error;
};

// Load's switch: EDID, OBND, MODL, DATA, SNAM and DNAM. MODD/MOSD/MODT/MODS are routed to TESModel::LoadModelData in
// the reference and are skipped here, so MODL is the only path the port keeps. Unknown tags are ignored, as the
// reference switch has no default case. A fixed-size chunk shorter than its reader is an error rather than a default.
AddnFields decode_addn(const std::uint8_t* payload, std::size_t size);

class BGSAddonNode : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 88;
    static constexpr std::uint8_t kMasterParticleSystemFlag = 1u << 0;   // _AddonNodeFlags

    BGSAddonNode() noexcept { set_form_type(kFormType); }
    explicit BGSAddonNode(AddnFields fields);
    ~BGSAddonNode() override = default;

    const std::string& model() const noexcept { return model_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    std::int32_t node_index() const noexcept { return nodeIndex_; }
    FormId sound() const noexcept { return sound_; }
    std::uint16_t addon_node_index() const noexcept { return addonNodeIndex_; }
    std::uint8_t entry_type_flags() const noexcept { return entryTypeFlags_; }
    bool is_master_particle_system() const noexcept
    {
        return (entryTypeFlags_ & kMasterParticleSystemFlag) != 0;
    }
    FormId master_particle_system() const noexcept { return masterParticleSystem_; }

private:
    std::string model_;
    BoundVolume bounds_;
    std::int32_t nodeIndex_ = -1;
    FormId sound_ = 0;
    std::uint16_t addonNodeIndex_ = 0;
    std::uint8_t entryTypeFlags_ = 0;
    FormId masterParticleSystem_ = 0;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_addn_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 88 with the factory. Safe to call more than once.
void register_addn_form();
