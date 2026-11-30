#pragma once

#include <cstdint>

// The flag rule of TESDataHandler::LoadForm (0x004601d0).
//
// TESFile::LoadForm (0x00472f60) copies the record's flag word into iFormFlags verbatim, including 0x4000 (temporary),
// 0x40000 (compressed) and 0x20 (deleted). The handler then re-derives the master bit and, when the file is active,
// marks the form altered:
//
//   master = pForm->GetMaster();            // before the load; false for a new form, true for a live master
//   pForm->LoadForm(pFile);
//   if (!master) pForm->SetMasterFile(pFile->IsMasterFile());
//   else pForm->SetMasterFile(true);        // an override never loses its owner master
//   if (pFile->GetActive()) pForm->SetAltered(true);
//
// SetAltered also appends a non-temporary form to ms_pAllForms; that registry is not modelled yet.
constexpr std::uint32_t kFormMasterFlag = 0x1;
constexpr std::uint32_t kFormAlteredFlag = 0x2;
constexpr std::uint32_t kFormDeletedFlag = 0x20;
constexpr std::uint32_t kFormTemporaryFlag = 0x4000;
constexpr std::uint32_t kFormCompressedFlag = 0x40000;

constexpr std::uint32_t loaded_form_flags(std::uint32_t recordFlags, bool wasMaster, bool fileIsMaster,
                                          bool fileActive) noexcept
{
    std::uint32_t flags = recordFlags;
    if (wasMaster)
        flags |= kFormMasterFlag;
    else
        flags = (flags & ~kFormMasterFlag) | (fileIsMaster ? kFormMasterFlag : 0u);
    if (fileActive)
        flags |= kFormAlteredFlag;
    return flags;
}
