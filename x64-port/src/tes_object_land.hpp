#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESObjectLAND (form type 66), a data-only landscape record.
//
// TESObjectLAND::Load (0x00534ad0, 3,981 bytes) reads four data blocks and leaves the 4x17x17 quadrant
// matrices to the renderer. This port keeps the same 33x33 grid flat instead: a quadrant matrix would
// only repeat the same 1,089 samples with a row/column offset of 16, and nothing here attaches geometry.
//
// DATA is four bytes of flags: bit 0 heights (and normals), bit 1 colours, bit 2 textures. The
// reference reads the blocks in file order and tests the flags as it goes; the port scans DATA first so
// the flags apply even if a plugin puts DATA after the block it governs.
//
// VHGT is 1,096 bytes: a float base, 1,089 signed deltas, then three bytes of padding. The running sum
// restarts at each row's first sample (the reference's `afHeights[i - 32]`), then each height becomes
// trunc(h) << 3 and the extents midpoint is subtracted. heights[] keeps that reference form; add
// height_offset() to recover the absolute game-unit height.
//
// VNML is 3,267 bytes: 1,089 x 3 signed bytes, each divided by 127 and unitised. VCLR is 3,267 bytes:
// 1,089 x 3 unsigned bytes divided by 255.
//
// BTXT and ATXT are eight bytes: uint32 form id, uint8 quadrant, uint8 pad, uint16 layer. VTXT is eight
// bytes per entry: uint16 position, uint16 pad, float opacity; an opacity above 1 is a percentage and is
// divided by 100. Short fixed-size chunks are errors; unknown tags (including MPCD, which needs the
// model loader) are skipped.

// One BTXT entry. The layer is present in the wire format but a base texture is selected by quadrant.
struct LandBaseTexture
{
    FormId texture = 0;
    std::uint8_t quadrant = 0;
    std::uint16_t layer = 0;
};

// One ATXT entry: an additional texture at a quadrant/layer slot.
struct LandAdditionalTexture
{
    FormId texture = 0;
    std::uint8_t quadrant = 0;
    std::uint16_t layer = 0;
};

// One VTXT entry. quadrant/layer come from the preceding ATXT, as in the reference.
struct LandVertexTexture
{
    std::uint8_t quadrant = 0;
    std::uint16_t layer = 0;
    std::uint16_t position = 0;
    float opacity = 1.0f;
};

struct LandFields
{
    static constexpr std::size_t kGridSize = 33;
    static constexpr std::size_t kVertexCount = kGridSize * kGridSize;   // 1089
    static constexpr std::size_t kVhgtSize = 4 + kVertexCount + 3;       // 1096
    static constexpr std::size_t kNormalBytes = kVertexCount * 3;        // 3267
    static constexpr std::size_t kColourBytes = kVertexCount * 3;        // 3267
    static constexpr std::size_t kTextureBytes = 8;
    static constexpr std::size_t kQuadrantSide = 17;

    std::uint32_t flags = 0;                    // DATA
    float heightOffset = 0.0f;                  // (min + max) / 2 subtracted from every height
    // The reference decodes VHGT/VNML/VCLR into 4x17x17 quadrants and frees the record buffer. The port keeps the
    // original blocks instead: same information, 7.6 KiB per form rather than 30.6 KiB, decoded on demand.
    std::uint8_t vhgt[kVhgtSize]{};             // float base, 1089 signed deltas, 3 pad
    std::uint8_t vnml[kNormalBytes]{};          // 1089 signed xyz triples
    std::uint8_t vclr[kColourBytes]{};          // 1089 rgb triples
    std::vector<LandBaseTexture> baseTextures;          // BTXT
    std::vector<LandAdditionalTexture> additionalTextures;   // ATXT
    std::vector<LandVertexTexture> vertexTextures;           // VTXT
    std::string error;

    float height_at(std::size_t index) const noexcept;
    float height_at(std::size_t row, std::size_t column) const noexcept
    {
        return height_at(row * kGridSize + column);
    }
    float normal_at(std::size_t index, std::size_t component) const noexcept;
    float colour_at(std::size_t index, std::size_t component) const noexcept;
    void materialise_heights(float* out) const noexcept;
    void materialise_normals(float (*out)[3]) const noexcept;
    void materialise_colours(float (*out)[3]) const noexcept;
    void quadrant_heights(std::uint8_t quadrant, float (&out)[kQuadrantSide][kQuadrantSide]) const noexcept;
};

static_assert(sizeof(LandFields) <= 8192, "LandFields must stay under 8 KiB");

LandFields decode_land(const std::uint8_t* payload, std::size_t size);

class TESObjectLAND : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 66;
    TESObjectLAND() noexcept { set_form_type(kFormType); }
    explicit TESObjectLAND(LandFields fields);
    ~TESObjectLAND() override = default;

    std::uint32_t flags() const noexcept { return fields_.flags; }
    bool has_heights() const noexcept { return (fields_.flags & 0x01u) != 0; }
    bool has_colours() const noexcept { return (fields_.flags & 0x02u) != 0; }
    bool has_textures() const noexcept { return (fields_.flags & 0x04u) != 0; }

    // Heights are decoded on demand; materialise_* rebuilds the full 33x33 grids for callers that need them.
    float height_at(std::size_t index) const noexcept { return fields_.height_at(index); }
    float height_at(std::size_t row, std::size_t column) const noexcept
    {
        return fields_.height_at(row, column);
    }
    float height_offset() const noexcept { return fields_.heightOffset; }
    float absolute_height(std::size_t index) const noexcept
    {
        return fields_.height_at(index) + fields_.heightOffset;
    }
    float normal_at(std::size_t index, std::size_t component) const noexcept
    {
        return fields_.normal_at(index, component);
    }
    float colour_at(std::size_t index, std::size_t component) const noexcept
    {
        return fields_.colour_at(index, component);
    }
    void materialise_heights(float* out) const noexcept { fields_.materialise_heights(out); }
    void materialise_normals(float (*out)[3]) const noexcept { fields_.materialise_normals(out); }
    void materialise_colours(float (*out)[3]) const noexcept { fields_.materialise_colours(out); }
    void quadrant_heights(std::uint8_t quadrant, float (&out)[LandFields::kQuadrantSide][LandFields::kQuadrantSide])
        const noexcept
    {
        fields_.quadrant_heights(quadrant, out);
    }

    const std::vector<LandBaseTexture>& base_textures() const noexcept { return fields_.baseTextures; }
    const std::vector<LandAdditionalTexture>& additional_textures() const noexcept
    {
        return fields_.additionalTextures;
    }
    const std::vector<LandVertexTexture>& vertex_textures() const noexcept { return fields_.vertexTextures; }

    const LandFields& fields() const noexcept { return fields_; }

    // The override pair.
    void reset() noexcept;
    void assign(const LandFields& fields);

private:
    LandFields fields_;
};

// Returns null when a fixed-size chunk is short or malformed.
FormBase* construct_land_record(void* memory, const void* record, std::size_t recordBytes);

// Landscapes are allocated by ConstructObject, not the 104-case factory.
void register_land_form();
