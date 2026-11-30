#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// BGSVoiceType (VTYP, form type 93). Preserve the one record-owned DNAM byte; do not copy its x86 pointer member.
struct VoiceTypeFields
{
    std::uint8_t data = 0;
    std::string error;
};

VoiceTypeFields decode_voice_type(const std::uint8_t* payload, std::size_t size);

class BGSVoiceType final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 93;
    BGSVoiceType() noexcept { set_form_type(kFormType); }
    explicit BGSVoiceType(VoiceTypeFields fields);

    std::uint8_t data() const noexcept { return data_; }

private:
    std::uint8_t data_ = 0;
};

FormBase* construct_voice_type_record(void* memory, const void* record, std::size_t recordBytes);
void register_voice_type_form();
