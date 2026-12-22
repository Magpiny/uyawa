// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/find_replace_bar.hpp
// Purpose:     Docked MDL Find & Replace bar (Ctrl+F / Ctrl+H) for EditorCanvas
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/button.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/tglbtn.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "uyawa/services/search_engine.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

enum class FindBarMode : std::uint8_t { FIND_ONLY, FIND_AND_REPLACE };

struct FindQuery {
    std::string m_pattern;
    std::string m_replacement;
    uyawa::services::SearchOptions m_options;
};

struct FindBarCallbacks {
    std::function<void(const FindQuery &)> m_on_query_changed;
    std::function<void()> m_on_find_next;
    std::function<void()> m_on_find_prev;
    std::function<void(const std::string &)> m_on_replace_one;
    std::function<void(const std::string &)> m_on_replace_all;
    std::function<void()> m_on_close;
};

/// @brief Compact MDL-styled Find & Replace bar docked above the active editor canvas.
class FindReplaceBar final : public wxPanel {
   public:
    FindReplaceBar(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                   FindBarCallbacks callbacks);
    ~FindReplaceBar() override = default;

    void OpenWithMode(FindBarMode mode, const std::string &initial_query);
    void SetMatchStatus(std::size_t total_matches, std::optional<std::size_t> active_index,
                        bool invalid_regex = false);
    [[nodiscard]] FindQuery CurrentQuery() const;
    void ApplyTheme();

   private:
    void EmitQueryChanged();

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    FindBarCallbacks m_callbacks;
    wxPanel *m_replace_row{nullptr};
    wxTextCtrl *m_find_input{nullptr};
    wxTextCtrl *m_replace_input{nullptr};
    wxStaticText *m_status_label{nullptr};
    wxToggleButton *m_case_btn{nullptr};
    wxToggleButton *m_regex_btn{nullptr};
};

}  // namespace uyawa::ui
