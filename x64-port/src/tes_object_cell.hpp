#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume, shared by every TESBoundObject

// TESObjectCELL (form type 57).
//
// The reference's Load is 0x005422d0 and has no default case. DATA is one byte and decides interior versus exterior;
// XCLC is twelve bytes of grid; XCLW is a float; everything else that looks like a cell field (climate, imagespace,
// owner, encounter zone, water type) is delegated to ExtraDataList and is not part of the cell struct. XCLL is the
// 44-byte interior lighting block and is skipped until a renderer exists.
struct CellFields
{
    std::string editorId;      // EDID
    std::string fullName;      // FULL
    BoundVolume bounds;        // OBND
    std::uint8_t flags = 0;    // DATA
    bool interior = false;
    std::int32_t gridX = 0;    // XCLC
    std::int32_t gridY = 0;
    std::uint8_t gridFlag = 0;
    // The constructor writes FLT_MAX, meaning "inherit the worldspace's water level".
    float waterHeight = std::numeric_limits<float>::max();
    FormId lightingTemplate = 0;   // LTMP, stored as a raw id until InitItem
    std::uint32_t lightingMask = 0x9f;   // LNAM; the constructor's default
    std::string mapModel;      // XNAM, the local-map texture path
    std::string error;
};

CellFields decode_cell(const std::uint8_t* payload, std::size_t size);

class TESObjectCELL : public FormBase
{
public:
    TESObjectCELL() noexcept { set_form_type(57); }
    explicit TESObjectCELL(CellFields fields);
    ~TESObjectCELL() override = default;

    bool interior() const noexcept { return interior_; }
    std::uint8_t flags() const noexcept { return flags_; }
    std::int32_t grid_x() const noexcept { return gridX_; }
    std::int32_t grid_y() const noexcept { return gridY_; }
    std::uint8_t grid_flag() const noexcept { return gridFlag_; }
    float water_height() const noexcept { return waterHeight_; }
    FormId lighting_template() const noexcept { return lightingTemplate_; }
    std::uint32_t lighting_mask() const noexcept { return lightingMask_; }
    const std::string& map_model() const noexcept { return mapModel_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    const std::string& full_name() const noexcept { return fullName_; }

    // The override pair.
    void reset() noexcept;
    void assign(const CellFields& fields);

private:
    std::string fullName_;
    std::string mapModel_;
    BoundVolume bounds_;
    std::uint8_t flags_ = 0;
    bool interior_ = false;
    std::int32_t gridX_ = 0;
    std::int32_t gridY_ = 0;
    std::uint8_t gridFlag_ = 0;
    float waterHeight_ = std::numeric_limits<float>::max();
    FormId lightingTemplate_ = 0;
    std::uint32_t lightingMask_ = 0x9f;
};

FormBase* construct_cell_record(void* memory, const void* record, std::size_t recordBytes);

// Cells are allocated by ConstructObject, not the 104-case factory, so this registers through the object entry.
void register_cell_form();
