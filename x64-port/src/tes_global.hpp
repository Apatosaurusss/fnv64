#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"
#include "tes_object_stat.hpp"   // BoundVolume / OBND

// TESGlobal (GLOB, form type 6). Original constructor is in tesobjectstat.cpp; Load is in tesglobal.cpp.
struct GlobalFields
{
    std::string editorId;         // EDID; TESGlobal owns cFormEditorID directly
    BoundVolume bounds;            // OBND
    char type = 's';               // FNAM; constructor default
    float value = 0.0f;            // FLTV; constructor default
    std::string error;
};

GlobalFields decode_global(const std::uint8_t* payload, std::size_t size);

class TESGlobal final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 6;
    TESGlobal() noexcept { set_form_type(kFormType); }
    explicit TESGlobal(const GlobalFields& fields);
    ~TESGlobal() override = default;

    const std::string& editor_id() const noexcept { return editorId_; }
    const BoundVolume& bounds() const noexcept { return bounds_; }
    char type() const noexcept { return type_; }
    float value() const noexcept { return value_; }
    void set_value(float value) noexcept { value_ = value; }

private:
    std::string editorId_;
    BoundVolume bounds_;
    char type_ = 's';
    float value_ = 0.0f;
};

FormBase* construct_global_record(void* memory, const void* record, std::size_t recordBytes);
void register_global_form();
