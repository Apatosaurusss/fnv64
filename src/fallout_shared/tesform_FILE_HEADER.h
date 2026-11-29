#ifndef FNV_UNIT_TESFORM_FILE_HEADER_H
#define FNV_UNIT_TESFORM_FILE_HEADER_H

#include "tesform_layout_support.h"
// Layout view of include/TESFileHeader.h for units built without the shared headers. Keep the field names, the
// offsets and the asserts below in step with it.
class TESFileHeader
{
  public:
    float m_fVersion;                 // +0x0
    unsigned int m_uiRecordCount;     // +0x4
    unsigned int m_uiNextObjectID;    // +0x8
};
FNV_STATIC_ASSERT(sizeof(TESFileHeader) == 0xC);
FNV_STATIC_ASSERT(offsetof(TESFileHeader, m_fVersion) == 0x0);
FNV_STATIC_ASSERT(offsetof(TESFileHeader, m_uiRecordCount) == 0x4);
FNV_STATIC_ASSERT(offsetof(TESFileHeader, m_uiNextObjectID) == 0x8);
#endif
