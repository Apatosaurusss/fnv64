#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// BGSCameraShot (CAMS, form type 91).
//
// Reference shape: TESForm, TESModel and TESImageSpaceModifiableForm plus the CAMERA_SHOT_DATA block; the reference
// asserts 0x78, with Data at +0x38 (0x28 bytes). The port keeps the decoded values other subsystems read and lets the
// compiler choose the size. The runtime camera-node pointers (spLocationNode, spTargetNode, pTargetRef, spCameraNode and
// the rotation/too-close flags) belong to InitCamera/Update and are not record data.
//
// Entry points: ResetFormData 0x0058bf50 (the defaults), Load 0x0058c090 and InitItem 0x0058c550. Load rejects a form
// whose type is not 91 (0x5b), then parses the chunks below.
//
// DATA is the fixed 0x28-byte CAMERA_SHOT_DATA block. Load memsets all 40 bytes before GetChunkData(&Data, 40), so a
// short chunk zero-fills rather than keeping the ResetFormData defaults. Layout:
//   0x00 u32 action             CAM_ACTION  (0 shoot, 1 fly, 2 hit, 3 zoom)
//   0x04 u32 inputObject        CAM_OBJECT  (0 attacker, 1 projectile, 2 target)
//   0x08 u32 attacker           CAM_OBJECT
//   0x0c u32 flags              iFlags (ResetFormData leaves 3)
//   0x10 f32 minTime            m_fMinTime
//   0x14 f32 targetPercent      m_fTargetPercent
//   0x18 f32 timeMultiplier     m_fTimeMultiplier
//   0x1c f32 maxTime            fMaxTime
//   0x20 f32 cameraValue1       m_fCameraValue1
//   0x24 f32 cameraValue2       m_fCameraValue2
//
// The 32-byte OLD_CAMERA_SHOT_DATA branch (chunk size == 32) is a pre-retail layout and is not ported; a 32-byte chunk
// is zero-filled to 0x28 like any other short chunk.
//
// Other links Load reads: MNAM image space modifier (IMAD), a single 32-bit FormID. OBND is read by readOBNDSubRecord in
// the reference, but BGSCameraShot has no TESBoundObject base or bounds member to hold it, so the port drops it.

// What a CAMS record supplies. Kept separate from the object so the record can be decoded and checked without
// constructing a form, which is also how the bulk path counts failures. Defaults are ResetFormData's values.
struct CamShotFields
{
    std::string editorId;                        // EDID
    std::string model;                           // MODL only; MODT shares the case but is model data, not a path
    FormId imageSpaceModifier = 0;               // MNAM; IMAD

    std::uint32_t action = 2;                    // DATA +0x00; CAM_ACTION_CA_HIT
    std::uint32_t inputObject = 2;               // DATA +0x04; CAM_OBJECT_CO_TARGET
    std::uint32_t attacker = 0;                  // DATA +0x08; CAM_OBJECT_CO_ATTACKER
    std::uint32_t flags = 3;                     // DATA +0x0c; iFlags
    float minTime = 0.0f;                        // DATA +0x10
    float targetPercent = 0.0f;                  // DATA +0x14
    float timeMultiplier = 1.0f;                 // DATA +0x18
    float maxTime = 0.0f;                        // DATA +0x1c
    float cameraValue1 = 0.0f;                   // DATA +0x20
    float cameraValue2 = 0.0f;                   // DATA +0x24

    std::string error;
};

// Load's switch: EDID, MODL/MODT (TESModel::LoadModelData; only MODL supplies the path), MNAM and DATA. Unknown tags
// are ignored, as the reference switch has no default case. Missing optional tags keep their ResetFormData defaults. A
// fixed-width chunk shorter than its reader is an error rather than a default; DATA is the exception and zero-fills.
CamShotFields decode_camera_shot(const std::uint8_t* payload, std::size_t size);

class BGSCameraShot : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 91;
    // DATA's serialized size; the reference memsets and reads exactly this many bytes.
    static constexpr std::size_t kDataSize = 0x28;

    BGSCameraShot() noexcept { set_form_type(kFormType); }
    explicit BGSCameraShot(CamShotFields fields);
    ~BGSCameraShot() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const std::string& model() const noexcept { return model_; }
    FormId image_space_modifier() const noexcept { return imageSpaceModifier_; }

    std::uint32_t action() const noexcept { return action_; }
    std::uint32_t input_object() const noexcept { return inputObject_; }
    std::uint32_t attacker() const noexcept { return attacker_; }
    std::uint32_t flags() const noexcept { return flags_; }
    float min_time() const noexcept { return minTime_; }
    float target_percent() const noexcept { return targetPercent_; }
    float time_multiplier() const noexcept { return timeMultiplier_; }
    float max_time() const noexcept { return maxTime_; }
    float camera_value1() const noexcept { return cameraValue1_; }
    float camera_value2() const noexcept { return cameraValue2_; }

private:
    std::string editorId_;
    std::string model_;
    FormId imageSpaceModifier_ = 0;

    std::uint32_t action_ = 2;
    std::uint32_t inputObject_ = 2;
    std::uint32_t attacker_ = 0;
    std::uint32_t flags_ = 3;
    float minTime_ = 0.0f;
    float targetPercent_ = 0.0f;
    float timeMultiplier_ = 1.0f;
    float maxTime_ = 0.0f;
    float cameraValue1_ = 0.0f;
    float cameraValue2_ = 0.0f;
};

// The factory entry: decodes the record and constructs the object in place.
FormBase* construct_camera_shot_record(void* memory, const void* record, std::size_t recordBytes);

// Registers type 91 with the factory. Safe to call more than once.
void register_camera_shot_form();
