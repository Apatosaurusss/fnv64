#pragma once

#include <windows.h>
#include "FormRecordHeader.h"
#include "TESFileHeader.h"
#ifndef FNV_LAYOUT_SUPPORT_H
#include "NiFile.h"
#include "MagicTarget.h"
#include "TESFullName.h"
#endif

class BSFile;
class TESBitArrayFile;
class TESObjectCELL;
class TESFileGroup;
class TESForm;
class TESRecordHeader;
class Flt;
template <class T_Key, class T_Data> class NiTPointerMap;
enum TES_RETURN_CODE;
enum CHUNK_ID;

#pragma pack(push, 4)
// pdb: class TESFile, size 0x42c, 46 members
class TESFile
{
public:
    struct FormRecord
    {
        unsigned int form;
        unsigned int length;
        unsigned int flags;
        unsigned int id;
        unsigned int version;
        unsigned int control;
    };

    TES_RETURN_CODE m_lastError; // src: XBOX_RETAIL_PDB +0x0 (old: m_eReturnCode)
    TESFile* pThreadSafeParent; // src: XBOX_RETAIL_PDB +0x4 (old: m_pThreadSafeParent)
    NiTPointerMap<unsigned int, TESFile*>* pThreadSafeFileMap; // src: XBOX_RETAIL_PDB +0x8 (old: m_pThreadSafeFileMap)
    BSFile* m_pLockedFile; // src: XBOX_RETAIL_PDB +0xc (old: m_pSecondaryFile)
    BSFile* m_pFile;
    TESBitArrayFile* pFormUserDataBitArray; // src: XBOX_RETAIL_PDB +0x14 (old: m_pBitArrayFile1)
    TESBitArrayFile* pFormVersionBitArray; // src: XBOX_RETAIL_PDB +0x18 (old: m_pBitArrayFile2)
    TESBitArrayFile* pFormIDBitArray; // src: XBOX_RETAIL_PDB +0x1c (old: m_pBitArrayFile3)
    char m_Filename[260]; // src: XBOX_RETAIL_PDB +0x20 (old: m_acFilename)
    char m_Path[260]; // src: XBOX_RETAIL_PDB +0x124 (old: m_acPath)
    char* m_pBuffer;
    unsigned int m_uiBufferAllocSize;
    unsigned int m_firstCellOffset; // src: XBOX_RETAIL_PDB +0x230 (old: m_uiReadPosition)
    unsigned int m_currCellOffset; // src: XBOX_RETAIL_PDB +0x234 (old: m_uiBufferSize)
    TESObjectCELL* m_pCurrCell; // src: XBOX_RETAIL_PDB +0x238 (old: m_pCurrentCell)
    unsigned int m_currRefOffset; // src: XBOX_RETAIL_PDB +0x23c (old: m_uiFormCount)
    FormRecordHeader m_currentform; // src: XBOX_RETAIL_PDB +0x240 (old: m_kRecordInfo)
    CHUNK_ID m_currentchunkID; // src: XBOX_RETAIL_PDB +0x258 (old: m_eChunkID)
    unsigned int m_actualChunkSize; // src: XBOX_RETAIL_PDB +0x25c (old: m_uiChunkSize)
    unsigned int m_filesize; // src: XBOX_RETAIL_PDB +0x260 (old: m_uiChunkOffset)
    unsigned int m_fileoffset; // src: XBOX_RETAIL_PDB +0x264 (old: m_uiRecordSize)
    unsigned int m_formoffset; // src: XBOX_RETAIL_PDB +0x268 (old: m_uiRecordOffset)
    unsigned int m_chunkoffset; // src: XBOX_RETAIL_PDB +0x26c (old: m_uiCurrentOffset)
    FormRecordHeader m_saveform; // src: XBOX_RETAIL_PDB +0x270 (old: m_kChunkInfo)
    unsigned int m_saveformoffset; // src: XBOX_RETAIL_PDB +0x288 (old: m_uiChunkValue1)
    unsigned int m_savechunkoffset; // src: XBOX_RETAIL_PDB +0x28c (old: m_uiChunkValue2)
    BSSimpleList<TESFileGroup*> m_grouplist; // src: XBOX_RETAIL_PDB +0x290 (old: m_kRecordList)
    bool bHasGroups; // src: XBOX_RETAIL_PDB +0x298 (old: m_bIsLoading)
    bool bMustEndianConvert; // src: XBOX_RETAIL_PDB +0x299 (old: m_bIsSaving)
    bool bCloseFileOverride; // src: XBOX_RETAIL_PDB +0x29a (old: m_bHasCurrentGroup)
    unsigned char layoutPadding29B;
    _WIN32_FIND_DATAA m_FileInfo; // src: XBOX_RETAIL_PDB +0x29c (old: m_kFindData)
    TESFileHeader fileHeaderInfo; // src: XBOX_RETAIL_PDB +0x3dc (old: m_kFileMetadata)
    unsigned int m_Flags; // src: XBOX_RETAIL_PDB +0x3e8 (old: m_uiFileCount)
    BSSimpleList<char*> listMasters; // src: XBOX_RETAIL_PDB +0x3ec (old: m_kFilenameList)
    BSSimpleList<_ULARGE_INTEGER*> listMastersData; // src: XBOX_RETAIL_PDB +0x3f4 (old: m_kFileSizeList)
    unsigned int iMasterCount; // src: XBOX_RETAIL_PDB +0x3fc (old: m_uiTESFileCount)
    TESFile** m_pMasterPtrs; // src: XBOX_RETAIL_PDB +0x400 (old: m_ppTESFiles)
    _FILETIME DeletedFormTime; // src: XBOX_RETAIL_PDB +0x404 (old: m_kLastWriteTime)
    unsigned char cCompileIndex; // src: XBOX_RETAIL_PDB +0x40c (old: m_ucCompileIndex)
    unsigned char layoutPadding40D;
    unsigned short layoutPadding40E;
    BSStringT<char> cCreatedBy; // src: XBOX_RETAIL_PDB +0x410 (old: m_kCreator)
    BSStringT<char> cSummary; // src: XBOX_RETAIL_PDB +0x418 (old: m_kSummary)
    char* pDecompressedFormBuffer; // src: XBOX_RETAIL_PDB +0x420 (old: m_pDecompressedFormBuffer)
    unsigned int iDecompressedFormBufferSize; // src: XBOX_RETAIL_PDB +0x424 (old: m_uiAuxBufferSize)
    bool bCached; // src: XBOX_RETAIL_PDB +0x428 (old: m_bIsMaster)
    bool bCaching; // src: XBOX_RETAIL_PDB +0x429 (old: m_bOptimizedFile)
    bool bDLC; // src: XBOX_RETAIL_PDB +0x42a (old: m_bIsDLC)
    unsigned char layoutPadding42B;

    bool CreateTES(char*, char*, int);
    bool CreateTES(int);
    bool OpenTES(char*, char*, int, bool);
    bool OpenTESFile(int, bool);
    bool CloseTESFile();
    bool DeleteTES();
    bool IsOpen();
    bool QDLC();
    void SetDLC(bool);
    int ReadTESInfo();
    int SaveTESInfo();
    int RewriteFormHeader();
    TESForm* BuildTESInfoForm();
    int GetFormCount();
    void ModFormCount(int);
    void SetFormCount(int);
    int GetFileLanguage();
    void SetFileLanguage(int);
    float GetFileVersion();
    void SetFileVersion(float);
    bool IsFileVersionTooHigh();
    unsigned int GetFORMSize();
    const char* GetPath();
    const char* GetFilename();
    unsigned int GetFileSize();
    _WIN32_FIND_DATAA* GetFileData();
    void GetCreateTime(_SYSTEMTIME*);
    void GetLastWriteTime(_FILETIME*);
    void GetLastWriteTime(_SYSTEMTIME*);
    void* GetCreator();
    void* GetSummary();
    bool MastersChecked(void*);
    bool GenIndexTable(void*, bool);
    TESFile* GetMasterFile(unsigned int);
    char* GetMasterFileName(unsigned int);
    unsigned int GetMasterFileCount();
    unsigned int GetFileIndex(TESFile*);
    void ClearMasters();
    void AddMaster(char*);
    bool AddMasters(void*);
    void RemoveMaster(unsigned int);
    bool DependsOnMaster(char*);
    bool MastersChanged();
    bool CheckLODPlugins();
    void* GetMasterList();
    unsigned char GetFileCompileIndex();
    void SetCompileIndex(unsigned char);
    void AddToDataHandler();
    bool CurrentGroupMayContainForm(TESForm*);
    void GetAnimationSequence(FormRecordHeader*);
    void ClearGroupStack();
    void OpenGroup(FormRecordHeader*);
    void CloseGroup();
    bool IsFormInCurrentGroup(TESForm*);
    bool IsGroupOpen();
    void StartAndEndGroupsForForm(TESForm*);
    void ResetCurrentForm();
    void TESRewind(bool getform);
    TESFileGroup* GetCurrentGroup();
    void* GetGroupList();
    void SetGroupMode(bool);
    void TESRewindChunk();
    bool NextForm(bool);
    bool HasNextForm();
    void RewindForm();
    unsigned char GetTESForm();
    unsigned int GetOffset();
    unsigned int GetOffsetChunk();
    bool SetOffset(unsigned int);
    bool SetOffsetChunk(unsigned int);
    int GetFormAtOffset(unsigned int);
    unsigned int CopyCurrentFormToBuffer(void*, unsigned int);
    int ReadCurrentForm();
    bool NextChunk();
    unsigned int GetChunkSize();
    bool GetChunkData(unsigned short*);
    bool GetChunkData(short*);
    bool GetChunkData(float*);
    bool GetChunkData(unsigned int*);
    bool GetChunkData(int*);
    bool GetChunkData(void*, unsigned int);
    void ClearCurrentChunk();
    bool HasMaster(char*);
    int WriteForm(TESForm*);
    int WriteFormContents(TESForm*);
    void LoadForm(TESForm*);
    int WriteChunkData(int, void*, unsigned int);
    unsigned int GetCurrentReadPosition();
    bool ForceSaveFormHeader(FormRecordHeader*, unsigned int);
    void SetMasterFile(bool);
    bool IsMasterFile();
    void SetOptimizedFile(bool);
    bool GetOptimizedFile();
    void SetChecked(bool);
    bool GetIsChecked();
    void SetAltered(bool);
    bool GetAltered();
    void SetActive(bool);
    bool GetActive();
    void SetLittleEndian(bool);
    bool GetLittleEndian();
    bool QEndian();
    void SetUnicode(bool);
    bool GetUnicode();
    bool GetHasGroups();
    void SetHasGroups(bool);
    float GetPercentage();
    void CopyToBackup();
    static void DeleteFileList(void*);
    TESFile* GetParentTESFile();
    TESFile* GetThreadSafeRootFile();
    void CopyThreadSafeParentAuxBuffer();
    void ClearAuxBuffer();
    void SetFile(BSFile*);
    BSFile* GetFile();
    int GetLastFileError();
    FormRecordHeader* GetFormData();
    unsigned int GetID();
    unsigned short GetFormVersion();
    bool TakeOwnership();
    static bool TakeFileOwnership(char*);
    static unsigned short GetFileFormVersion();
    void SetCached(bool);
    void SetCaching(bool);
    void ResetWithCachedFile();
    bool GetCached();
    bool GetCaching();
    unsigned int GetMasterCount();
    unsigned int GetFlags();
    unsigned int GetFNVVersionInfo();
    void InitEndian();
    bool IsCurrentFormCompressed();
    void DecompressCurrentForm();
    unsigned int GetDecompressedBufferSize();
    char* GetDecompressedBuffer();
    void ReleaseDecompressedBuffer();
    void ClearDecompressedBuffer();
    void ClearDecompressedFormBuffer();
    bool ReadFormHeader();
    bool ReadChunkHeader();
    BSSimpleList<_ULARGE_INTEGER*>* GetMasterDataList();
    void ClearMasterLists();
    void ClearThreadSafeFiles();
    void SetThreadSafeParent(TESFile*);
    TESFile* GetFileForThread(unsigned int);
    int EasyWrite(void*, unsigned int);
    void MoveToFilePosition(int);
    bool IsTempIDLoadable(unsigned int, unsigned int);
    void SetTempIDOwner(bool);
    bool GetTempIDOwner();
    static void SetTempIDOwnerForForm(unsigned int, TESFile*);
    static bool GetTempIDCanLoadFromFile(unsigned int, TESFile*);
    static TESFile* GetTempIDOwnerFile(unsigned int);
    void ClearTempIDOwner();

    bool FindForm(TESForm*);
    unsigned int GetIndexCount();
    const char* GetIndexName(unsigned int);
    BSSimpleList<TESFile*>* GetMasterList_00464df0();
    TESForm* TESMain_GetThread();
    // Each of these is the same member as one already declared above under its real name: build/units.json ties both
    // declarations to one address, so renaming either would collide with the other. The comment gives the address and
    // the decorated symbol the recipe builds, which is the spelling the game's binary carries.
    void FUN_004720d0();                     // 0x004720d0 ?ClearCurrentChunk@TESFile@@QAEXXZ
    bool FUN_00470c70(int, int);             // 0x00470c70 ?OpenTESFile@TESFile@@QAE_NW4OpenMode@NiFile@@_N@Z
    bool NextForm_00472150(bool);            // 0x00472150 ?NextForm_00472150@TESFile@@QAE_N_N@Z (suffix is in the symbol)
    bool FUN_00473660();                     // 0x00473660 ?IsGroupOpen@TESFile@@QAE_NXZ
    unsigned char FUN_00473250();            // 0x00473250 ?GetFileCompileIndex@TESFile@@QAEEXZ
    int TESFile_GetTESChunk();               // 0x004726b0 ?TESFile_GetTESChunk@FUN_004726b0_class@@QAEHXZ
    bool FUN_00472890(void*, unsigned int);  // 0x00472890 ?GetChunkData@TESFile@@QAE_NPAXI@Z
    bool FUN_004726f0();                     // 0x004726f0 ?NextChunk@TESFile@@QAE_NXZ
    void FUN_00471130();                     // 0x00471130 ?CloseTESFile@TESFile@@QAE_NXZ

    TESFile(const char* path, const char* filename, NiFile::OpenMode openMode);
    ~TESFile();
    bool IsEndianConversionRequired();
    bool GenIndexTable(BSSimpleList<TESFile*>* files, bool unknown);
    bool OpenTESFile(NiFile::OpenMode accessmode, bool lock);
    bool OpenTES(const char* path, const char* filename, NiFile::OpenMode openMode, bool closeOverride);
    void InitializeComponent();
    unsigned int GetChunkID();
    bool GetChunkData();
    bool GetNextChunk();
    bool GetByteAt428();            // reads the member at +0x428: bCached
    Flt& GetField418();             // returns the member at +0x418: cSummary, typed Flt& and used as a menu label
    static char* IsTempIDLoadable();
    const char* GetName();
    void GetZeroByte();
    void LoadFormAndUpdateFlag();
    void SetField3DC(float);
    unsigned int GetFormID();
    TESRecordHeader* GetRecordHeader();
    void SetBufferSize(int);
    bool HasMasterFileChanged();
    unsigned int GetFieldAt3E0();   // reads +0x3e0: the HEDR record count (fileHeaderInfo.m_uiRecordCount)
    void ReadTESInfo(TESForm*, CHUNK_ID);
    TESFile* GetFileByIndex(unsigned int);
    unsigned int GetField25C();     // reads the member at +0x25c: m_actualChunkSize
};
#pragma pack(pop)
