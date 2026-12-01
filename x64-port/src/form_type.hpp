#pragma once

#include <cstddef>
#include <cstdint>

// The record-type table the engine reads from DAT_01187000: 121 entries of 12 bytes (index byte, padding, a
// pointer to the signature string, packed fourcc). The order is the enum index order that FindFormEnumIndex and
// TESFile::FindForm depend on.
//
// Provenance: dumped from the retail image through tests/probe, cross-checked against include/ENUM_FORM_ID.h.
// Format identifiers only; no game content.
namespace form_type
{
constexpr std::size_t kCount = 121;

constexpr std::uint32_t pack_signature(const char (&text)[5]) noexcept
{
    return static_cast<std::uint8_t>(text[0]) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(text[1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(text[2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(text[3])) << 24);
}

// Index -> fourcc. Index 0 is "NONE", the unused slot.
constexpr std::uint32_t kSignatures[kCount] = {
    0x454e4f4eu,   //   0  NONE
    0x34534554u,   //   1  TES4
    0x50555247u,   //   2  GRUP
    0x54534d47u,   //   3  GMST
    0x54535854u,   //   4  TXST
    0x4e43494du,   //   5  MICN
    0x424f4c47u,   //   6  GLOB
    0x53414c43u,   //   7  CLAS
    0x54434146u,   //   8  FACT
    0x54504448u,   //   9  HDPT
    0x52494148u,   //  10  HAIR
    0x53455945u,   //  11  EYES
    0x45434152u,   //  12  RACE
    0x4e554f53u,   //  13  SOUN
    0x43505341u,   //  14  ASPC
    0x4c494b53u,   //  15  SKIL
    0x4645474du,   //  16  MGEF
    0x54504353u,   //  17  SCPT
    0x5845544cu,   //  18  LTEX
    0x48434e45u,   //  19  ENCH
    0x4c455053u,   //  20  SPEL
    0x49544341u,   //  21  ACTI
    0x54434154u,   //  22  TACT
    0x4d524554u,   //  23  TERM
    0x4f4d5241u,   //  24  ARMO
    0x4b4f4f42u,   //  25  BOOK
    0x544f4c43u,   //  26  CLOT
    0x544e4f43u,   //  27  CONT
    0x524f4f44u,   //  28  DOOR
    0x52474e49u,   //  29  INGR
    0x4847494cu,   //  30  LIGH
    0x4353494du,   //  31  MISC
    0x54415453u,   //  32  STAT
    0x4c4f4353u,   //  33  SCOL
    0x5454534du,   //  34  MSTT
    0x54415750u,   //  35  PWAT
    0x53415247u,   //  36  GRAS
    0x45455254u,   //  37  TREE
    0x524f4c46u,   //  38  FLOR
    0x4e525546u,   //  39  FURN
    0x50414557u,   //  40  WEAP
    0x4f4d4d41u,   //  41  AMMO
    0x5f43504eu,   //  42  NPC_
    0x41455243u,   //  43  CREA
    0x434c564cu,   //  44  LVLC
    0x4e4c564cu,   //  45  LVLN
    0x4d59454bu,   //  46  KEYM
    0x48434c41u,   //  47  ALCH
    0x4d4c4449u,   //  48  IDLM
    0x45544f4eu,   //  49  NOTE
    0x4a424f43u,   //  50  COBJ
    0x4a4f5250u,   //  51  PROJ
    0x494c564cu,   //  52  LVLI
    0x52485457u,   //  53  WTHR
    0x544d4c43u,   //  54  CLMT
    0x4e474552u,   //  55  REGN
    0x4956414eu,   //  56  NAVI
    0x4c4c4543u,   //  57  CELL
    0x52464552u,   //  58  REFR
    0x52484341u,   //  59  ACHR
    0x45524341u,   //  60  ACRE
    0x53494d50u,   //  61  PMIS
    0x45524750u,   //  62  PGRE
    0x41454250u,   //  63  PBEA
    0x414c4650u,   //  64  PFLA
    0x444c5257u,   //  65  WRLD
    0x444e414cu,   //  66  LAND
    0x4d56414eu,   //  67  NAVM
    0x444f4c54u,   //  68  TLOD
    0x4c414944u,   //  69  DIAL
    0x4f464e49u,   //  70  INFO
    0x54535551u,   //  71  QUST
    0x454c4449u,   //  72  IDLE
    0x4b434150u,   //  73  PACK
    0x59545343u,   //  74  CSTY
    0x5243534cu,   //  75  LSCR
    0x5053564cu,   //  76  LVSP
    0x4f494e41u,   //  77  ANIO
    0x52544157u,   //  78  WATR
    0x48534645u,   //  79  EFSH
    0x54464f54u,   //  80  TOFT
    0x4c505845u,   //  81  EXPL
    0x52424544u,   //  82  DEBR
    0x53474d49u,   //  83  IMGS
    0x44414d49u,   //  84  IMAD
    0x54534c46u,   //  85  FLST
    0x4b524550u,   //  86  PERK
    0x44545042u,   //  87  BPTD
    0x4e444441u,   //  88  ADDN
    0x46495641u,   //  89  AVIF
    0x53444152u,   //  90  RADS
    0x534d4143u,   //  91  CAMS
    0x48545043u,   //  92  CPTH
    0x50595456u,   //  93  VTYP
    0x54435049u,   //  94  IPCT
    0x53445049u,   //  95  IPDS
    0x414d5241u,   //  96  ARMA
    0x4e5a4345u,   //  97  ECZN
    0x4753454du,   //  98  MESG
    0x4c444752u,   //  99  RGDL
    0x4a424f44u,   // 100  DOBJ
    0x4d54474cu,   // 101  LGTM
    0x4353554du,   // 102  MUSC
    0x444f4d49u,   // 103  IMOD
    0x55504552u,   // 104  REPU
    0x45424350u,   // 105  PCBE
    0x45504352u,   // 106  RCPE
    0x54434352u,   // 107  RCCT
    0x50494843u,   // 108  CHIP
    0x4f4e5343u,   // 109  CSNO
    0x5443534cu,   // 110  LSCT
    0x5445534du,   // 111  MSET
    0x434f4c41u,   // 112  ALOC
    0x4c414843u,   // 113  CHAL
    0x46454d41u,   // 114  AMEF
    0x44524343u,   // 115  CCRD
    0x594e4d43u,   // 116  CMNY
    0x4b434443u,   // 117  CDCK
    0x59484544u,   // 118  DEHY
    0x474e5548u,   // 119  HUNG
    0x44504c53u,   // 120  SLPD
};

constexpr std::uint32_t signature(std::uint8_t index) noexcept
{
    return index < kCount ? kSignatures[index] : 0u;
}

// Fourcc -> index, as FindFormEnumIndex does it. Returns 0 (NONE) for a signature that is not in the table.
constexpr std::uint8_t from_signature(std::uint32_t fourcc) noexcept
{
    for (std::uint8_t i = 0; i < kCount; ++i)
        if (kSignatures[i] == fourcc)
            return i;
    return 0;
}

// Form classes that transitively derive from TESBoundObject in the reference headers. These are the only valid
// TESObjectREFR NAME targets: its loader resolves the FormID and dynamic_casts the result to TESBoundObject.
constexpr bool is_bound_object(std::uint8_t type) noexcept
{
    switch (type)
    {
    case 4: // TXST / BGSTextureSet
    case 13: // SOUN / TESSound
    case 14: // ASPC / BGSAcousticSpace
    case 21: // ACTI
    case 22: // TACT
    case 23: // TERM
    case 24: // ARMO
    case 25: // BOOK
    case 26: // CLOT
    case 27: // CONT
    case 28: // DOOR
    case 29: // INGR
    case 30: // LIGH
    case 31: // MISC
    case 32: // STAT
    case 33: // SCOL
    case 34: // MSTT
    case 35: // PWAT
    case 36: // GRAS
    case 37: // TREE
    case 38: // FLOR
    case 39: // FURN
    case 40: // WEAP
    case 41: // AMMO
    case 42: // NPC_
    case 43: // CREA
    case 44: // LVLC
    case 45: // LVLN
    case 46: // KEYM
    case 47: // ALCH
    case 48: // IDLM
    case 49: // NOTE
    case 50: // COBJ
    case 51: // PROJ
    case 52: // LVLI
    case 76: // LVSP
    case 81: // EXPL
    case 88: // ADDN
    case 96: // ARMA
    case 103: // IMOD
    case 108: // CHIP
    case 115: // CCRD
    case 116: // CMNY
        return true;
    default:
        return false;
    }
}

constexpr const char* name(std::uint8_t index) noexcept
{
    switch (index)
    {
    case 0:
        return "NONE";
    case 1:
        return "TES4";
    case 2:
        return "GRUP";
    case 3:
        return "GMST";
    case 4:
        return "TXST";
    case 5:
        return "MICN";
    case 6:
        return "GLOB";
    case 7:
        return "CLAS";
    case 8:
        return "FACT";
    case 9:
        return "HDPT";
    case 10:
        return "HAIR";
    case 11:
        return "EYES";
    case 12:
        return "RACE";
    case 13:
        return "SOUN";
    case 14:
        return "ASPC";
    case 15:
        return "SKIL";
    case 16:
        return "MGEF";
    case 17:
        return "SCPT";
    case 18:
        return "LTEX";
    case 19:
        return "ENCH";
    case 20:
        return "SPEL";
    case 21:
        return "ACTI";
    case 22:
        return "TACT";
    case 23:
        return "TERM";
    case 24:
        return "ARMO";
    case 25:
        return "BOOK";
    case 26:
        return "CLOT";
    case 27:
        return "CONT";
    case 28:
        return "DOOR";
    case 29:
        return "INGR";
    case 30:
        return "LIGH";
    case 31:
        return "MISC";
    case 32:
        return "STAT";
    case 33:
        return "SCOL";
    case 34:
        return "MSTT";
    case 35:
        return "PWAT";
    case 36:
        return "GRAS";
    case 37:
        return "TREE";
    case 38:
        return "FLOR";
    case 39:
        return "FURN";
    case 40:
        return "WEAP";
    case 41:
        return "AMMO";
    case 42:
        return "NPC_";
    case 43:
        return "CREA";
    case 44:
        return "LVLC";
    case 45:
        return "LVLN";
    case 46:
        return "KEYM";
    case 47:
        return "ALCH";
    case 48:
        return "IDLM";
    case 49:
        return "NOTE";
    case 50:
        return "COBJ";
    case 51:
        return "PROJ";
    case 52:
        return "LVLI";
    case 53:
        return "WTHR";
    case 54:
        return "CLMT";
    case 55:
        return "REGN";
    case 56:
        return "NAVI";
    case 57:
        return "CELL";
    case 58:
        return "REFR";
    case 59:
        return "ACHR";
    case 60:
        return "ACRE";
    case 61:
        return "PMIS";
    case 62:
        return "PGRE";
    case 63:
        return "PBEA";
    case 64:
        return "PFLA";
    case 65:
        return "WRLD";
    case 66:
        return "LAND";
    case 67:
        return "NAVM";
    case 68:
        return "TLOD";
    case 69:
        return "DIAL";
    case 70:
        return "INFO";
    case 71:
        return "QUST";
    case 72:
        return "IDLE";
    case 73:
        return "PACK";
    case 74:
        return "CSTY";
    case 75:
        return "LSCR";
    case 76:
        return "LVSP";
    case 77:
        return "ANIO";
    case 78:
        return "WATR";
    case 79:
        return "EFSH";
    case 80:
        return "TOFT";
    case 81:
        return "EXPL";
    case 82:
        return "DEBR";
    case 83:
        return "IMGS";
    case 84:
        return "IMAD";
    case 85:
        return "FLST";
    case 86:
        return "PERK";
    case 87:
        return "BPTD";
    case 88:
        return "ADDN";
    case 89:
        return "AVIF";
    case 90:
        return "RADS";
    case 91:
        return "CAMS";
    case 92:
        return "CPTH";
    case 93:
        return "VTYP";
    case 94:
        return "IPCT";
    case 95:
        return "IPDS";
    case 96:
        return "ARMA";
    case 97:
        return "ECZN";
    case 98:
        return "MESG";
    case 99:
        return "RGDL";
    case 100:
        return "DOBJ";
    case 101:
        return "LGTM";
    case 102:
        return "MUSC";
    case 103:
        return "IMOD";
    case 104:
        return "REPU";
    case 105:
        return "PCBE";
    case 106:
        return "RCPE";
    case 107:
        return "RCCT";
    case 108:
        return "CHIP";
    case 109:
        return "CSNO";
    case 110:
        return "LSCT";
    case 111:
        return "MSET";
    case 112:
        return "ALOC";
    case 113:
        return "CHAL";
    case 114:
        return "AMEF";
    case 115:
        return "CCRD";
    case 116:
        return "CMNY";
    case 117:
        return "CDCK";
    case 118:
        return "DEHY";
    case 119:
        return "HUNG";
    case 120:
        return "SLPD";
    default:
        return "?";
    }
}
} // namespace form_type
