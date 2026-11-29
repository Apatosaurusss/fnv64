#pragma once

// The 0x18-byte header that starts every TES4 record, read and written as a whole by TESFile: the form being
// read is m_currentform (+0x240) and the one being written is m_saveform (+0x270). The layout view
// src/fallout_shared/tesform_FORM.h declares the same fields with the same offsets as static asserts.
class FormRecordHeader
{
public:
    unsigned int form;                   // +0x0 record signature: the four-character record type
    unsigned int length;                 // +0x4 record data length, not counting this header
    unsigned int flags;                  // +0x8 record flags
    unsigned int iFormID;                // +0xC form ID of the record
    unsigned int m_uiVersionControlInfo; // +0x10 version control information
    unsigned short m_usFormVersion;      // +0x14 form version
    unsigned short m_usHeaderUnknown;    // +0x16 not read; zeroed when a record is written
};
