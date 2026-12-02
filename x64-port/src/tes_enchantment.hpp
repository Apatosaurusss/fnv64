#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// EnchantmentItem (ENCH, form type 19). The reference class is 0x44 bytes: MagicItemForm (0x34) plus the 0x10-byte
// effect-data block at +0x34. MagicItemForm inherits TESForm and MagicItem (TESFullName + EffectItemList), so an ENCH
// record carries only EDID, FULL, ENIT and the EFID/EFIT effect collection; it has no model, bounds or icon subrecords.
//
// EnchantmentItem::EnchantmentItem is 0x00409080, ResetFormData 0x00409310, ~EnchantmentItem 0x00409270 (the scalar
// deleting form is 0x00409160), GetEnchantmentType 0x005f36f0, IsValidObject/IsValidEnchantForObject 0x004094f0,
// GetCost 0x004094a0 and IsMagicItemEqual 0x00409360. ResetFormData sets type = 2, charge = 0xffffffff,
// cost = 0xffffffff and flags = 0, so those are the decoder's defaults too.
//
// ENIT is exactly 16 serialized bytes in Fallout 3/New Vegas (xEdit wbDefinitionsFNV, "Effect Data"):
//   +0x00 type         uint32   0 and 1 are unused labels, 2 is xEdit's "Weapon", 3 its "Apparel"; 0x004094f0 accepts
//                               2 for WEAP/AMMO/NPC/CREA, 3 for ARMO/CLOT and 0 for a scroll BOOK
//   +0x04 chargeAmount uint32   the in-memory `charge`; ResetFormData clears it to 0xffffffff
//   +0x08 cost         uint32   the in-memory `cost`; ResetFormData clears it to 0xffffffff
//                               (xEdit labels these two dwords "Unused"; the reference class names them charge/cost)
//   +0x0c flags        uint8    0x01 no auto-calc, 0x02 auto calculate, 0x04 hide effect
//   +0x0d unused       byte[3]  dropped; retail data leaves non-zero bytes here, so they are not flags
// FNV has no cast type, range, cast time or charge time in this block: those fields exist only in SPEL's SPIT.
//
// EFID/EFIT are the shared MagicItem effect collection: EFID names the MGEF and starts an entry, EFIT fills the most
// recent entry with the 20-byte MagicEffectEntry (magnitude, area, duration, range/type, associated actor value).

// One entry of the Effect collection: EFID names the MGEF, EFIT supplies the 20-byte MagicEffectEntry.
struct EnchEffectEntry
{
    FormId effect = 0;                 // EFID, MGEF FormID
    std::int32_t magnitude = 0;        // EFIT +0, m_iMagnitude
    std::uint32_t area = 0;            // EFIT +4, m_iArea
    std::uint32_t duration = 0;        // EFIT +8, m_iPayloadInteger
    std::uint32_t range = 0;           // EFIT +12, m_eRange (0 self, 1 touch, 2 target)
    std::int32_t actorValue = -1;      // EFIT +16, m_eAssociatedActorValue
};

// What an ENCH record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct EnchFields
{
    std::string editorId;                   // EDID
    std::string fullName;                   // FULL
    std::uint32_t enchantmentType = 2;         // ENIT +0; ResetFormData clears it to 2
    std::uint32_t chargeAmount = 0xffffffffu;  // ENIT +4; ResetFormData clears it to -1
    std::uint32_t cost = 0xffffffffu;          // ENIT +8; ResetFormData clears it to -1
    std::uint8_t flags = 0;                    // ENIT +12; ResetFormData clears it to 0
    std::vector<EnchEffectEntry> effects;      // repeated EFID/EFIT pairs, in record order
    std::string error;
};

// Decodes EDID, FULL, ENIT and the EFID/EFIT effect collection. CTDA conditions belong to the effect list and are not
// stored in this data-only type. Unknown tags are ignored, as the reference switch has no default case. A fixed-size
// chunk shorter than its reader is an error, not a default: ENIT under 16 bytes, EFID under 4, EFIT under 20.
EnchFields decode_enchantment(const std::uint8_t* payload, std::size_t size);

class EnchantmentItem : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 19;
    EnchantmentItem() noexcept { set_form_type(kFormType); }
    explicit EnchantmentItem(EnchFields fields);
    ~EnchantmentItem() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::uint32_t enchantment_type() const noexcept { return enchantmentType_; }
    std::uint32_t charge_amount() const noexcept { return chargeAmount_; }
    std::uint32_t cost() const noexcept { return cost_; }
    std::uint8_t flags() const noexcept { return flags_; }
    const std::vector<EnchEffectEntry>& effects() const noexcept { return effects_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::uint32_t enchantmentType_ = 2;
    std::uint32_t chargeAmount_ = 0xffffffffu;
    std::uint32_t cost_ = 0xffffffffu;
    std::uint8_t flags_ = 0;
    std::vector<EnchEffectEntry> effects_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_enchantment_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 19 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_enchantment_form();
