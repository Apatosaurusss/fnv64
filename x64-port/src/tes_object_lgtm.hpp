#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// BGSLightingTemplate (form type 101, record tag LGTM).
//
// Reference shape (include/BGSLightingTemplate.h, reference size 0x44): TESForm plus one
// InteriorData member at +0x18. The port keeps the editor ID and the 44-byte InteriorData
// block and lets the compiler choose the class size.
//
// BGSLightingTemplate::Load is 0x005268a0: EDID, OBND, DATA. The switch has no default case,
// so unknown tags are skipped. BGSLightingTemplate::ResetFormData (0x00526710) memsets Data
// to zero and the constructor (0x005265c0) calls it, so a fresh form's lighting block is all
// zero - the 1.0 directional fade and fog power that InteriorData's constructor (0x00526640)
// installs are cleared again before the first chunk is read.
//
// DATA is the whole InteriorData struct (0x2c = 44 bytes). Load passes sizeof(Data) = 44 to
// TESForm::ReadTypedData, which is a fixed struct copy, not a variable-length form tail:
//   0x00 uint32 ambient colour
//   0x04 uint32 directional colour
//   0x08 uint32 fog colour
//   0x0c float  fog near
//   0x10 float  fog far
//   0x14 uint32 directional rotation XY
//   0x18 uint32 directional rotation Z
//   0x1c float  directional (light) fade
//   0x20 float  fog clip distance
//   0x24 float  fog power
//   0x28 uint32 trailing/opaque value
// Every field is kept; nothing inside the 44 bytes is dropped. The trailing word has no
// consumer in the reference but is still written by Save, so it stays in the port.
struct LgtmData
{
    std::uint32_t ambientColor = 0;           // +0x00, InteriorData::m_uiAmbientColor
    std::uint32_t directionalColor = 0;       // +0x04, m_uiDirectionalColor
    std::uint32_t fogColor = 0;               // +0x08, m_uiFogColor
    float fogNear = 0.0f;                     // +0x0c, m_fFogNear
    float fogFar = 0.0f;                      // +0x10, m_fFogFar
    std::uint32_t directionalRotationXY = 0;  // +0x14, m_uiDirectionalRotationXY
    std::uint32_t directionalRotationZ = 0;   // +0x18, m_uiDirectionalRotationZ
    float directionalFade = 0.0f;             // +0x1c, m_fDirectionalFade
    float fogClipDistance = 0.0f;             // +0x20, m_fFogClipDistance
    float fogPower = 0.0f;                    // +0x24, m_fFogPower
    std::uint32_t trailingValue = 0;          // +0x28, m_uiTrailingValue
};

static_assert(sizeof(LgtmData) == 44, "LGTM DATA is the 44-byte InteriorData block");

// What an LGTM record supplies. Decoded separately from the object so a record can be checked
// without constructing a form, which is also how the bulk path counts failures.
struct LgtmFields
{
    std::string editorId;   // EDID
    LgtmData data;          // DATA
    std::string error;
};

// EDID and DATA. Unknown tags are ignored, as the reference switch has no default case. OBND
// goes to TESForm::readOBNDSubRecord in the reference and has no member in BGSLightingTemplate
// (it owns no TESBoundObject), so the port skips it like the other unmodelled tags. A DATA
// chunk shorter than 44 bytes cannot fill InteriorData and is an error rather than defaults.
LgtmFields decode_lgtm(const std::uint8_t* payload, std::size_t size);

class BGSLightingTemplate : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 101;
    BGSLightingTemplate() noexcept { set_form_type(kFormType); }
    explicit BGSLightingTemplate(LgtmFields fields);
    ~BGSLightingTemplate() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const LgtmData& data() const noexcept { return data_; }

private:
    std::string editorId_;
    LgtmData data_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_lgtm_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 101 with the factory. Safe to call more than once.
void register_lgtm_form();
