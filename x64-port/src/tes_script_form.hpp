#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// Script (record SCPT, form type 17).
//
// Reference shape: TESForm, then ScriptHeaderData m_header at +0x18, m_text at +0x2c, m_data at +0x30, the three
// script timers, the owner quest and the two lists; the factory table records 0x54 as the class size. The port keeps
// the values a record supplies and lets the compiler choose the size.
//
// Entry points: Script::Script 0x005aa0f0, InitializeComponent 0x005aa220, Load 0x005ab9f0 (889 bytes), Save
// 0x005abd90, SaveResultScript 0x005abe00, SetCompileData 0x005aae70, ClearData 0x005aa2a0.
//
// Load's switch, in file order:
//   EDID 0x44494445  editor id; the chunk is copied with GetChunkData(buffer, 0x200) and kept as a string.
//   SCHR 0x52484353  the 20-byte header below, read with GetChunkData(&m_header, 0).
//   SLSD 0x44534c53  starts a local variable (ScriptVariableInfo::Load reads 24 bytes: index at +0, flags at +0x10).
//   SCVR 0x52564353  names the variable started by the preceding SLSD.
//   SCDA 0x41444353  the compiled bytecode, copied verbatim into m_data with SetCompileData.
//   SCRO 0x4f524353  a global reference; SCRV 0x56524353 a local-variable reference. Both are dropped here.
//   SCTX 0x54584353  the source text; SCHD 0x44484353 and RNAM 0x4d414e52 are ignored by the reference.
//   OBND 0x444e424f  object bounds; not part of the values this port reads.
// Unknown tags are skipped, as the reference switch has no default case.
//
// SCHR is exactly 20 bytes in this version. Layout, confirmed against all 2,576 SCPT records in FalloutNV.esm and
// against the reference's Save/SaveResultScript AppendChunk(&m_header, 0x14):
//   +0x00  uint32  unused          always zero in FalloutNV.esm
//   +0x04  uint32  referenceCount  number of SCRO/SCRV entries (ScriptHeaderData::m_uiReferenceID)
//   +0x08  uint32  compiledSize    equals the SCDA length (ScriptHeaderData::dataSize)
//   +0x0C  uint32  variableCount   number of SLSD/SCVR pairs
//   +0x10  uint16  type            0 = object, 1 = quest, 0x100 = magic effect
//   +0x12  uint16  flags           bit 0 = enabled
// The type/flags pair is part of SCHR; SCPT records carry no DATA subrecord. The reference's ScriptHeaderData names
// the same bytes variableCount (+0), referenceID (+4), dataSize (+8), dataOffset (+0xC), quest (+0x10), effect
// (+0x11) and compiled (+0x12), i.e. it reads the type and flags as separate byte-sized members.

enum ScriptType : std::uint16_t
{
    kScriptTypeObject = 0,
    kScriptTypeQuest = 1,
    kScriptTypeEffect = 0x100,
};

enum ScriptFlag : std::uint16_t
{
    kScriptFlagEnabled = 1,
};

struct ScriptHeader
{
    std::uint32_t unused = 0;          // +0x00
    std::uint32_t referenceCount = 0;  // +0x04
    std::uint32_t compiledSize = 0;    // +0x08
    std::uint32_t variableCount = 0;   // +0x0C
    std::uint16_t type = kScriptTypeObject;    // +0x10
    std::uint16_t flags = 0;                   // +0x12

    bool is_object() const noexcept { return type == kScriptTypeObject; }
    bool is_quest() const noexcept { return type == kScriptTypeQuest; }
    bool is_effect() const noexcept { return type == kScriptTypeEffect; }
    bool enabled() const noexcept { return (flags & kScriptFlagEnabled) != 0; }
};

static_assert(sizeof(ScriptHeader) == 20, "SCHR is 20 bytes");
static_assert(offsetof(ScriptHeader, unused) == 0x00, "SCHR +0x00");
static_assert(offsetof(ScriptHeader, referenceCount) == 0x04, "SCHR +0x04");
static_assert(offsetof(ScriptHeader, compiledSize) == 0x08, "SCHR +0x08");
static_assert(offsetof(ScriptHeader, variableCount) == 0x0C, "SCHR +0x0C");
static_assert(offsetof(ScriptHeader, type) == 0x10, "SCHR +0x10");
static_assert(offsetof(ScriptHeader, flags) == 0x12, "SCHR +0x12");

// What an SCPT record supplies. Kept separate from the form so the record can be decoded and checked without
// constructing one, which is also how the bulk path counts failures.
struct ScriptFields
{
    std::string editorId;                  // EDID
    ScriptHeader header;                   // SCHR, including the type and flags words
    std::vector<std::uint8_t> bytecode;    // SCDA, verbatim; empty for an uncompiled script
    std::vector<std::string> variables;    // SCVR names in file order; SLSD indices/flags are dropped
    std::string error;
};

// Decodes EDID, SCHR, SCDA and SCVR. SCHR shorter than 20 bytes is a malformed record, not a default; a longer SCHR
// keeps the first 20 bytes, as the reference copies exactly sizeof(ScriptHeader). Unknown tags are ignored.
ScriptFields decode_script(const std::uint8_t* payload, std::size_t size);

class Script : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 17;
    Script() noexcept { set_form_type(kFormType); }
    explicit Script(ScriptFields fields);
    ~Script() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const ScriptHeader& header() const noexcept { return header_; }
    std::uint16_t script_type() const noexcept { return header_.type; }
    std::uint16_t script_flags() const noexcept { return header_.flags; }
    bool is_quest() const noexcept { return header_.is_quest(); }
    bool is_effect() const noexcept { return header_.is_effect(); }
    bool enabled() const noexcept { return header_.enabled(); }
    const std::vector<std::uint8_t>& bytecode() const noexcept { return bytecode_; }
    const std::vector<std::string>& variables() const noexcept { return variables_; }

    // Load warns and leaves the script inert when SCDA is absent (m_data stays null).
    bool is_compiled() const noexcept { return !bytecode_.empty(); }

private:
    std::string editorId_;
    ScriptHeader header_;
    std::vector<std::uint8_t> bytecode_;
    std::vector<std::string> variables_;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_script_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 17 with the factory. Safe to call more than once.
void register_script_form();
