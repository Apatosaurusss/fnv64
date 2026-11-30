#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "form_base.hpp"

// TESClass (CLAS, form type 7). These values are decoded from fixed-width wire fields; no x86 class offsets survive.
struct ClassData
{
    std::array<std::int32_t, 4> taggedSkills{{-1, -1, -1, -1}};
    std::uint8_t flags = 0;
    std::int32_t services = 0;
    std::uint8_t trainingSkill = 0;
    std::uint8_t trainingLevel = 0;
};

struct ClassFields
{
    std::string editorId; // EDID is indexed by FormRegistry, not stored as an x86 component pointer.
    std::string fullName;
    std::string icon;
    bool hasDescription = false; // DESC stores a plugin-file cursor in the reference; text is not in this payload.
    ClassData data;
    std::array<std::uint8_t, 7> attributes{{5, 5, 5, 5, 5, 5, 5}};
    std::string error;
};

ClassFields decode_class(const std::uint8_t* payload, std::size_t size);

// TESClass::SaveGame/LoadGame append four 32-bit skill IDs when change-mask bit 1 (value 2) is set.
constexpr std::uint32_t kClassSkillsChangeMask = 2u;
std::vector<std::uint8_t> encode_class_save_data(const ClassData& data, std::uint32_t changeFlags);
bool apply_class_save_data(ClassData& data, const std::uint8_t* bytes, std::size_t size, std::size_t& cursor,
                           std::uint32_t changeFlags) noexcept;

class TESClass final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 7;
    TESClass() noexcept { set_form_type(kFormType); }
    explicit TESClass(ClassFields fields);

    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& icon() const noexcept { return icon_; }
    bool has_description() const noexcept { return hasDescription_; }
    const ClassData& data() const noexcept { return data_; }
    const std::array<std::uint8_t, 7>& attributes() const noexcept { return attributes_; }

private:
    std::string fullName_;
    std::string icon_;
    bool hasDescription_ = false;
    ClassData data_;
    std::array<std::uint8_t, 7> attributes_{{5, 5, 5, 5, 5, 5, 5}};
};

FormBase* construct_class_record(void* memory, const void* record, std::size_t recordBytes);
void register_class_form();
