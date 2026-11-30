#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// SpellItem (SPEL, form type 20). The reference class is 0x44 bytes: MagicItemForm (0x34) plus the 0x10-byte
// spellData block holding spellType, cost, level, flags and three unused bytes.
//
// SpellItem::SpellItem is 0x0040e160, ResetFormData 0x0040e330, the destructor (which calls ClearData) 0x0040e2c0,
// MagicItem::GetChunkID 0x0040e280, SetValue 0x0040e500, GetCost 0x0040e520, CompareMagicItemData 0x0040e3c0
// and CopyMagicItemData 0x0040e470. MagicItemForm inherits TESForm and MagicItem (TESFullName + EffectItemList),
// so a SPEL record carries only EDID, FULL, SPIT and the EFID/EFIT effect collection.
//
// SPIT is exactly 16 serialized bytes in Fallout 3/New Vegas (xEdit's wbDefinitionsFNV ActorEffectData):
//   +0x00 spellType  uint32     0 actor effect, 1 disease, 2 power, 3 lesser power, 4 ability, 5 poison, 10 addiction
//   +0x04 cost       int32      unused by the game, ResetFormData clears it to -1
//   +0x08 level      uint32     unused by the game
//   +0x0c flags      uint8      0x01 no auto-calc, 0x02 immune to silence 1, 0x04 PC start effect,
//                               0x08 immune to silence 2, 0x10 area effect ignores LOS, 0x20 script effect always
//                               applies, 0x40 disable absorb/reflect, 0x80 force touch explode
//   +0x0d unused     byte[3]    dropped
// Some plugins/cross-game records carry the 28-byte extended form: cast time (float, +0x10), range (uint32, +0x14)
// and charge time (float, +0x18). The decoder accepts that form, but a chunk that starts the extension without
// completing it is malformed rather than silently truncated.
//
// EFID/EFIT are the shared MagicItem effect collection: EFID names the MGEF and starts an entry, EFIT fills the most
// recent entry with the 20-byte MagicEffectEntry (magnitude, area, duration, range/type, associated actor value).

// One entry of the Effect collection: EFID names the MGEF, EFIT supplies the 20-byte MagicEffectEntry.
struct SpellEffectEntry
{
    FormId effect = 0;                 // EFID, MGEF FormID
    std::int32_t magnitude = 0;        // EFIT +0, m_iMagnitude
    std::int32_t area = 0;             // EFIT +4, m_iArea
    std::int32_t duration = 0;         // EFIT +8, m_iPayloadInteger
    std::int32_t range = 0;            // EFIT +12, m_eRange (0 self, 1 touch, 2 target)
    std::int32_t actorValue = -1;      // EFIT +16, m_eAssociatedActorValue
};

// What a SPEL record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form.
struct SpellFields
{
    std::string editorId;                 // EDID
    std::string fullName;                 // FULL
    std::uint32_t spellType = 0;          // SPIT +0; ResetFormData clears it to 0
    std::int32_t cost = -1;               // SPIT +4; ResetFormData clears it to -1
    std::uint32_t level = 0;              // SPIT +8; ResetFormData clears it to 0
    std::uint8_t flags = 0;               // SPIT +12; ResetFormData clears it to 0
    float castTime = 0.0f;                // SPIT +16, extended form only
    std::uint32_t range = 0;              // SPIT +20, extended form only (MagicSystem::Range)
    float chargeTime = 0.0f;              // SPIT +24, extended form only
    std::string icon;                     // ICON, when present
    std::string messageIcon;              // MICO, when present
    bool hasDescription = false;          // DESC marker; the reference stores a file offset, not text
    std::vector<SpellEffectEntry> effects; // repeated EFID/EFIT pairs, in record order
    std::string error;
};

// Decodes EDID, FULL, SPIT, ICON, MICO, DESC and the EFID/EFIT effect collection. Unknown tags are ignored, as the
// reference switch has no default case. A fixed-size chunk shorter than its reader is an error, not a default: SPIT
// under 16 bytes, an incomplete extended SPIT (17..27), EFID under 4, EFIT under 20.
SpellFields decode_spell(const std::uint8_t* payload, std::size_t size);

class SpellItem : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 20;
    SpellItem() noexcept { set_form_type(kFormType); }
    explicit SpellItem(SpellFields fields);
    ~SpellItem() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    std::uint32_t spell_type() const noexcept { return spellType_; }
    std::int32_t cost() const noexcept { return cost_; }
    std::uint32_t level() const noexcept { return level_; }
    std::uint8_t flags() const noexcept { return flags_; }
    float cast_time() const noexcept { return castTime_; }
    std::uint32_t range() const noexcept { return range_; }
    float charge_time() const noexcept { return chargeTime_; }
    const std::string& icon() const noexcept { return icon_; }
    const std::string& message_icon() const noexcept { return messageIcon_; }
    bool has_description() const noexcept { return hasDescription_; }
    const std::vector<SpellEffectEntry>& effects() const noexcept { return effects_; }

private:
    std::string editorId_;
    std::string fullName_;
    std::uint32_t spellType_ = 0;
    std::int32_t cost_ = -1;
    std::uint32_t level_ = 0;
    std::uint8_t flags_ = 0;
    float castTime_ = 0.0f;
    std::uint32_t range_ = 0;
    float chargeTime_ = 0.0f;
    std::string icon_;
    std::string messageIcon_;
    bool hasDescription_ = false;
    std::vector<SpellEffectEntry> effects_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_spell_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 20 with the factory. Safe to call more than once (a duplicate registration is refused).
void register_spell_form();
