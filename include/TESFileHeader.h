#pragma once

// The 0xC-byte body of a plugin's HEDR record (chunk id 0x52444548). TESFile::ReadTESInfo (0x00471400) reads it
// into TESFile::fileHeaderInfo (+0x3dc); SaveTESInfo zeroes it, raises the next object ID to 0x800 and writes
// DAT_01019dd4 as the version. After loading, ReadTESInfo and SetCompileIndex (0x00473210) keep the file's
// compile index in the high byte of m_uiNextObjectID: (compileIndex << 24) | (id & 0x00FFFFFF).
// The layout view src/fallout_shared/tesform_FILE_HEADER.h declares the same fields and must change with this file.
// Renamed from m_fRecordValue, m_uiFileRecordTotal and m_uiThirdUnsignedValue.
class TESFileHeader
{
public:
    float m_fVersion;               // +0x0 HEDR version; SaveTESInfo writes DAT_01019dd4 here
    unsigned int m_uiRecordCount;   // +0x4 HEDR record count; incremented as forms and groups are written
    unsigned int m_uiNextObjectID;  // +0x8 HEDR next object ID; raised to 0x800 on load when it is lower
};
