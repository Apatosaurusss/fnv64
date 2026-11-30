#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESNPC (NPC_, form type 42). Reference size 0x20c. TESNPC::Load is 0x00602190, the constructor 0x00601170 and
// ResetFormData 0x00601570.
//
// The port keeps what the loader stores for identity and appearance: EDID, FULL, RNAM, CNAM, HNAM, ENAM, LNAM, HCLR,
// FGGS/FGGA/FGTS, PNAM, ACBS and FNAM. The face nodes, textures, template chain and the runtime component vtable are not
// reproduced; those are consumers of these values rather than record data.
//
// FaceGen block sizes are the retail ones: FGGS is 200 bytes (50 floats), FGGA 120 bytes (30 floats) and FGTS 200
// bytes (50 floats). The reference stores each as a variable FaceGenMatrix built from chunkSize / 4, but every NPC_
// record in FalloutNV.esm uses those three lengths, so the port keeps fixed arrays.
//
// ACBS is 24 bytes, not 28: TESActorBaseData::Save appends 0x18 bytes, ActorBaseAttributes is static_assert(24), and
// all 3,816 NPC_ records in FalloutNV.esm carry a 24-byte ACBS. The 28-byte record-format figure does not match the
// retail loader, so no four-byte pad is invented here.

// ACBS payload as read by TESNPC::Load (TESActorBaseData::Save writes the same 0x18 bytes).
inline constexpr std::size_t kAcbsBytes = 24;

// FaceGen coordinate counts, in floats, from the retail chunks.
inline constexpr std::size_t kFaceGenGeometrySymmetricFloats = 50;   // FGGS, 200 bytes
inline constexpr std::size_t kFaceGenGeometryAsymmetricFloats = 30;  // FGGA, 120 bytes
inline constexpr std::size_t kFaceGenTextureSymmetricFloats = 50;    // FGTS, 200 bytes

// FGGS/FGGA/FGTS. The reference maps them to m_kFaceGenCoordinates[0][0], [0][1] and [1][0].
struct NpcFaceGenCoordinates
{
    std::array<float, kFaceGenGeometrySymmetricFloats> geometrySymmetric{};   // FGGS
    std::array<float, kFaceGenGeometryAsymmetricFloats> geometryAsymmetric{}; // FGGA
    std::array<float, kFaceGenTextureSymmetricFloats> textureSymmetric{};     // FGTS
};

// The justified ACBS fields (TESActorBaseData::actorData, ActorBaseAttributes). The word at offset 6 is cleared by the
// reference after loading, so it is not exposed; the raw 24-byte block is kept for callers that need it.
struct NpcActorBaseData
{
    std::uint32_t flags = 0;             // +0x00; actor flags
    std::uint16_t fatigue = 0;           // +0x04
    std::uint16_t level = 0;             // +0x08
    std::uint16_t calcLevelMin = 0;      // +0x0a
    std::uint16_t calcLevelMax = 0;      // +0x0c
    std::uint16_t speedMultiplier = 0;   // +0x0e
    float karma = 0.0f;                  // +0x10
    std::uint16_t disposition = 0;       // +0x14
    std::uint16_t templateFlags = 0;     // +0x16
};

// What an NPC_ record supplies. Kept separate from the object so a record can be decoded and counted without
// constructing a form, which is also how the bulk path reports failures.
struct NpcFields
{
    std::string editorId;   // EDID
    std::string fullName;   // FULL
    FormId race = 0;        // RNAM
    FormId npcClass = 0;    // CNAM
    FormId hair = 0;        // HNAM
    FormId eyes = 0;        // ENAM
    float hairLength = 0.0f; // LNAM, clamped to [0, 1] as TESNPC::Load does
    std::uint32_t hairColor = 0x19324b; // HCLR; ResetFormData default
    NpcFaceGenCoordinates faceGen;       // FGGS/FGGA/FGTS
    std::vector<FormId> headParts;       // PNAM, one FormID per chunk, in record order
    std::array<std::uint8_t, kAcbsBytes> acbs{}; // raw ACBS
    NpcActorBaseData actorBase;          // decoded ACBS
    std::uint16_t lastRace = 255;        // FNAM; ResetFormData default
    std::string error;
};

// TESNPC::Load's record fields: EDID, FULL, RNAM, CNAM, HNAM, ENAM, LNAM, HCLR, FGGS, FGGA, FGTS, PNAM, ACBS and FNAM.
// Unknown tags are skipped because the reference switch has no default case. A fixed-size chunk shorter than its reader
// is an error rather than a default.
NpcFields decode_npc(const std::uint8_t* payload, std::size_t size);

class TESNPC final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 42;
    TESNPC() noexcept { set_form_type(kFormType); }
    explicit TESNPC(NpcFields fields);
    ~TESNPC() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& full_name() const noexcept { return fullName_; }
    FormId race() const noexcept { return race_; }
    FormId npc_class() const noexcept { return npcClass_; }
    FormId hair() const noexcept { return hair_; }
    FormId eyes() const noexcept { return eyes_; }
    float hair_length() const noexcept { return hairLength_; }
    std::uint32_t hair_color() const noexcept { return hairColor_; }
    const NpcFaceGenCoordinates& face_gen() const noexcept { return faceGen_; }
    const std::vector<FormId>& head_parts() const noexcept { return headParts_; }
    const std::array<std::uint8_t, kAcbsBytes>& acbs() const noexcept { return acbs_; }
    const NpcActorBaseData& actor_base() const noexcept { return actorBase_; }
    std::uint16_t last_race() const noexcept { return lastRace_; }

private:
    std::string editorId_;
    std::string fullName_;
    FormId race_ = 0;
    FormId npcClass_ = 0;
    FormId hair_ = 0;
    FormId eyes_ = 0;
    float hairLength_ = 0.0f;
    std::uint32_t hairColor_ = 0x19324b;
    NpcFaceGenCoordinates faceGen_;
    std::vector<FormId> headParts_;
    std::array<std::uint8_t, kAcbsBytes> acbs_{};
    NpcActorBaseData actorBase_;
    std::uint16_t lastRace_ = 255;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_npc_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 42 with the factory. Safe to call more than once.
void register_npc_form();
