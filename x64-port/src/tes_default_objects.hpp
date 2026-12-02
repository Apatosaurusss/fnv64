#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// BGSDefaultObjectManager (DOBJ, form type 100; form_type.hpp index 100, signature 0x4a424f44).
//
// Reference shape: TESForm plus TESForm* m_apDefaultObjects[34], size 0xa0. The constructor (0x0058d760) sets type 100,
// RefID 0x31 and the script name "DefaultObjectManager", then ResetFormData() (0x0058d840) zeroes the array. Load
// (0x0058d920) has a single DATA case: GetChunkData(m_apDefaultObjects, sizeof(m_apDefaultObjects)) copies 4-byte
// FormIDs and the endian pass swaps DEFAULT_OBJECT_DO_COUNT words. Save (0x0058d870) writes the same 34 IDs as one
// DATA chunk. The switch has no case for EDID: TESForm::LoadRecordHeader already consumed it, and the port keeps it
// because the class carries the editor ID.
//
// Retail FalloutNV.esm form 0x00000031 is this record: EDID "DefaultObjectManager" followed by one 136-byte DATA
// chunk, so all 34 slots are filled. A short chunk fills only the leading slots and leaves the rest zero, the way the
// engine's zeroed array does. The port keeps the ordered list; the reference's name/type table (DAT_0118c360) and
// InitItem's runtime remap are not record data, so no per-index name table is invented here.

inline constexpr std::size_t kDefaultObjectCount = 34;   // DEFAULT_OBJECT_DO_COUNT

// What a DOBJ record supplies. Kept separate from the object so a record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures.
struct DefaultObjectFields
{
    std::string editorId;                               // EDID
    std::array<FormId, kDefaultObjectCount> objects{};  // DATA words in DEFAULT_OBJECT order; zero where absent
    std::string error;
};

// Load's switch: DATA only. Each 4-byte word is one DEFAULT_OBJECT slot; a second DATA chunk continues after the first,
// and words past the 34th have no slot in the reference array and are not stored. A DATA chunk shorter than one word,
// or one that ends mid-word, is malformed rather than a default. Unknown tags are ignored because the reference switch
// has no default case.
DefaultObjectFields decode_default_objects(const std::uint8_t* payload, std::size_t size);

class BGSDefaultObjectManager final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 100;
    BGSDefaultObjectManager() noexcept { set_form_type(kFormType); }
    explicit BGSDefaultObjectManager(DefaultObjectFields fields);
    ~BGSDefaultObjectManager() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::array<FormId, kDefaultObjectCount>& objects() const noexcept { return objects_; }

    // GetDefaultObjectByIndex without the singleton: the reference reads m_apDefaultObjects[index] directly, so the port
    // returns 0 rather than reading past the array when the index is not a DEFAULT_OBJECT slot.
    FormId default_object(std::size_t index) const noexcept
    {
        return index < objects_.size() ? objects_[index] : FormId{0};
    }

private:
    std::string editorId_;
    std::array<FormId, kDefaultObjectCount> objects_{};
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_default_objects_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 100 with the factory. Safe to call more than once; the factory refuses a second registration.
void register_default_objects_form();
