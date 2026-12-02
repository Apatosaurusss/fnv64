#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared with STAT/ACTI/PWAT

// BGSIdleMarker (IDLM, form type 48 / 0x30).
//
// Reference shape: TESBoundObject + BGSIdleCollection; the reference asserts 0x40. BGSIdleCollection is a 0x10-byte
// component at +0x30 holding cIdleFlags (+0x04), cIdleCount (+0x05), pIdleArray (+0x08) and fTimerCheckForIdle
// (+0x0c). The port keeps the values a record supplies - the editor ID, the bound volume, the idle flag byte, the idle
// count, the idle form links and the idle timer - and lets the compiler choose the size.
//
// BGSIdleMarker::Load is 0x005e7bf0 (src/fallout_shared/bgsidlemarker.cpp), the constructor 0x005e7a90 and InitItem
// 0x005e7bb0. The idle collection's own copy is BGSIdleCollection::Load 0x00479c40; its InitializeComponent
// (0x004797e0) is the source of the defaults below and BGSIdleCollection_Save is 0x004799f0.
//
// Load's switch is EDID, OBND, IDLF, IDLC, IDLA, IDLT and PTDT:
//
//   EDID  editor ID (C string).
//   OBND  BoundVolume, 12 bytes (TESBoundObject::LoadBoundData).
//   IDLF  cIdleFlags, exactly 1 byte.
//   IDLC  cIdleCount; 1 byte when the chunk is one byte, otherwise a 4-byte dword truncated to a byte. The reference
//         then allocates cIdleCount zeroed TESIdleForm* slots, which is why a missing IDLA still reads as zero links.
//   IDLA  the links: cIdleCount 32-bit FormIDs. The reference reads it only when the collection exists and the chunk
//         size is exactly cIdleCount * 4, and otherwise leaves the zeroed slots alone.
//   IDLT  fTimerCheckForIdle, a 4-byte float.
//   PTDT  a 16-byte package-target payload that the reference copies into a temporary wrapper and does not keep on the
//         form; the port validates its width and discards it.
//
// The TESIdleForm tags (EDID/OBND/MODL/DATA/CTDA/ANAM) are the IDLE record's switch, not this one: IDLM has no idle
// link pair, no animation group and no idle-form DATA block. Unknown tags are ignored, as the reference has no default
// case. A fixed-size chunk shorter than its unconditional reader is malformed rather than a default.

// What an IDLM record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct IdleMarkerFields
{
    std::string editorId;                // EDID
    BoundVolume bounds;                  // OBND
    std::uint8_t idleFlags = 0;          // IDLF; BGSIdleCollection::cIdleFlags
    std::uint8_t idleCount = 0;          // IDLC; BGSIdleCollection::cIdleCount
    std::vector<FormId> idleLinks;       // IDLA; BGSIdleCollection::pIdleArray entries
    float timer = 0.0f;                  // IDLT; BGSIdleCollection::fTimerCheckForIdle
    std::string error;
};

// Load's switch: EDID, OBND, IDLF, IDLC, IDLA, IDLT and PTDT. Unknown tags are ignored. OBND reads 12 bytes, IDLF 1,
// IDLT 4 and PTDT 16 unconditionally, so a shorter chunk is an error; IDLC needs either 1 or at least 4 bytes. IDLA is
// filled only when IDLC has already established the collection and the chunk is exactly cIdleCount * 4 bytes, matching
// the reference's guard.
IdleMarkerFields decode_idle_marker(const std::uint8_t* payload, std::size_t size);

class BGSIdleMarker : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 48;
    BGSIdleMarker() noexcept { set_form_type(kFormType); }
    explicit BGSIdleMarker(IdleMarkerFields fields);
    ~BGSIdleMarker() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    std::uint8_t idle_flags() const noexcept { return idleFlags_; }
    std::uint8_t idle_count() const noexcept { return idleCount_; }
    const std::vector<FormId>& idle_links() const noexcept { return idleLinks_; }
    float timer() const noexcept { return timer_; }

private:
    std::string editorId_;
    BoundVolume bounds_;
    std::uint8_t idleFlags_ = 0;
    std::uint8_t idleCount_ = 0;
    std::vector<FormId> idleLinks_;
    float timer_ = 0.0f;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_idle_marker_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 48 with the factory. Safe to call more than once; a duplicate registration is refused.
void register_idle_marker_form();
