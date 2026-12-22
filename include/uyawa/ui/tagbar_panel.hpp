// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/tagbar_panel.hpp
// Purpose:     Toggleable right-side MDL Tagbar / Symbol Outline panel
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/listbox.h>
#include <wx/panel.h>
#include <wx/stattext.h>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/syntax/syntax_worker.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

struct OutlineTag {
    std::string m_kind;  // "fn", "cls", "str", "enm", "mod", "var"
    std::string m_name;
    std::uint32_t m_one_based_line{1};
};

/// @brief Right-docked Tagbar showing functions, structs, classes & symbols in active file.
class TagbarPanel final : public wxPanel {
   public:
    TagbarPanel(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                std::function<void(std::uint32_t one_based_line)> on_jump_line);
    ~TagbarPanel() override = default;

    void UpdateFromSource(std::string_view source_utf8, uyawa::syntax::LanguageId lang,
                          std::string_view filename);
    void ClearTags();
    void ApplyTheme();

   private:
    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::function<void(std::uint32_t)> m_on_jump_line;
    wxStaticText *m_header{nullptr};
    wxListBox *m_list{nullptr};
    std::vector<OutlineTag> m_tags;
};

}  // namespace uyawa::ui
