#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// TESEyes (EYES, form type 11). The x86 0x34 object has no standalone bound-data member; retain the record values
// this class actually owns rather than copying its component offsets.
struct EyesFields
{
    std::string fullName;       // FULL
    std::string icon;           // ICON
    std::uint8_t flags = 0;     // DATA, default from ResetFormData
    std::string error;
};

EyesFields decode_eyes(const std::uint8_t* payload, std::size_t size);

class TESEyes final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 11;
    TESEyes() noexcept { set_form_type(kFormType); }
    explicit TESEyes(EyesFields fields);
    ~TESEyes() override = default;

    const std::string& full_name() const noexcept { return fullName_; }
    const std::string& icon() const noexcept { return icon_; }
    std::uint8_t flags() const noexcept { return flags_; }
    bool is_flag_set() const noexcept { return (flags_ & 1u) != 0; }
    bool is_male_allowed() const noexcept { return (flags_ & 2u) == 0; }
    bool is_female_allowed() const noexcept { return (flags_ & 4u) == 0; }
    void set_flag(bool value) noexcept { flags_ = value ? static_cast<std::uint8_t>(flags_ | 1u)
                                                         : static_cast<std::uint8_t>(flags_ & ~1u); }
    void set_male(bool value) noexcept { flags_ = value ? static_cast<std::uint8_t>(flags_ & ~2u)
                                                        : static_cast<std::uint8_t>(flags_ | 2u); }
    void set_female(bool value) noexcept { flags_ = value ? static_cast<std::uint8_t>(flags_ & ~4u)
                                                          : static_cast<std::uint8_t>(flags_ | 4u); }

private:
    std::string fullName_;
    std::string icon_;
    std::uint8_t flags_ = 0;
};

FormBase* construct_eyes_record(void* memory, const void* record, std::size_t recordBytes);
void register_eyes_form();
