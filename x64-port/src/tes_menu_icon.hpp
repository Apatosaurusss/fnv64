#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "form_base.hpp"

// BGSMenuIcon (MICN, form type 5). The x86 class is TESForm + TESIcon; retain the icon path without its offsets.
struct MenuIconFields
{
    std::string icon;
    std::string error;
};

MenuIconFields decode_menu_icon(const std::uint8_t* payload, std::size_t size);

class BGSMenuIcon final : public FormBase
{
public:
    static constexpr std::uint8_t kFormType = 5;
    BGSMenuIcon() noexcept { set_form_type(kFormType); }
    explicit BGSMenuIcon(MenuIconFields fields);

    const std::string& icon() const noexcept { return icon_; }

private:
    std::string icon_;
};

FormBase* construct_menu_icon_record(void* memory, const void* record, std::size_t recordBytes);
void register_menu_icon_form();
