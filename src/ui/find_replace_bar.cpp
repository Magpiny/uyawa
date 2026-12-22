// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/find_replace_bar.cpp
// Purpose:     Docked MDL Find & Replace bar implementation (Ctrl+F / Ctrl+H)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/find_replace_bar.hpp"

#include <wx/sizer.h>

#include <format>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

FindReplaceBar::FindReplaceBar(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                               FindBarCallbacks callbacks)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_callbacks(std::move(callbacks)) {
    auto *root = new wxBoxSizer(wxVERTICAL);

    // Row 1: Find input + Prev/Next + Case/Regex toggles + Match Count + Close
    auto *find_row = new wxBoxSizer(wxHORIZONTAL);

    m_find_input = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(260, -1)),
                                  wxTE_PROCESS_ENTER);
    m_find_input->SetHint("Find in file...");
    find_row->Add(m_find_input, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));

    m_case_btn =
        new wxToggleButton(this, wxID_ANY, "Aa", wxDefaultPosition, FromDIP(wxSize(34, 26)));
    m_case_btn->SetToolTip("Match Case");
    find_row->Add(m_case_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));

    m_regex_btn =
        new wxToggleButton(this, wxID_ANY, ".*", wxDefaultPosition, FromDIP(wxSize(34, 26)));
    m_regex_btn->SetToolTip("Use Regular Expression");
    find_row->Add(m_regex_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));

    auto *prev_btn =
        new wxButton(this, wxID_ANY, "Prev", wxDefaultPosition, FromDIP(wxSize(54, 26)));
    auto *next_btn =
        new wxButton(this, wxID_ANY, "Next", wxDefaultPosition, FromDIP(wxSize(54, 26)));
    find_row->Add(prev_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    find_row->Add(next_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));

    m_status_label =
        new wxStaticText(this, wxID_ANY, "No results", wxDefaultPosition, FromDIP(wxSize(96, -1)));
    find_row->Add(m_status_label, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));

    auto *close_btn =
        new wxButton(this, wxID_ANY, "Close", wxDefaultPosition, FromDIP(wxSize(58, 26)));
    find_row->Add(close_btn, 0, wxALIGN_CENTER_VERTICAL);

    root->Add(find_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, FromDIP(6));

    // Row 2: Replace input + Replace + Replace All
    m_replace_row = new wxPanel(this, wxID_ANY);
    auto *rep_sizer = new wxBoxSizer(wxHORIZONTAL);

    m_replace_input = new wxTextCtrl(m_replace_row, wxID_ANY, "", wxDefaultPosition,
                                     FromDIP(wxSize(260, -1)), wxTE_PROCESS_ENTER);
    m_replace_input->SetHint("Replace with...");
    rep_sizer->Add(m_replace_input, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));

    auto *rep_one_btn = new wxButton(m_replace_row, wxID_ANY, "Replace", wxDefaultPosition,
                                     FromDIP(wxSize(76, 26)));
    auto *rep_all_btn = new wxButton(m_replace_row, wxID_ANY, "Replace All", wxDefaultPosition,
                                     FromDIP(wxSize(94, 26)));
    rep_sizer->Add(rep_one_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));
    rep_sizer->Add(rep_all_btn, 0, wxALIGN_CENTER_VERTICAL);

    m_replace_row->SetSizer(rep_sizer);
    root->Add(m_replace_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(6));

    SetSizer(root);

    // Event wiring
    m_find_input->Bind(wxEVT_TEXT, [this](wxCommandEvent &) { EmitQueryChanged(); });
    m_case_btn->Bind(wxEVT_TOGGLEBUTTON, [this](wxCommandEvent &) { EmitQueryChanged(); });
    m_regex_btn->Bind(wxEVT_TOGGLEBUTTON, [this](wxCommandEvent &) { EmitQueryChanged(); });

    m_find_input->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) {
        if (wxGetKeyState(WXK_SHIFT)) {
            if (m_callbacks.m_on_find_prev) {
                m_callbacks.m_on_find_prev();
            }
        } else if (m_callbacks.m_on_find_next) {
            m_callbacks.m_on_find_next();
        }
    });

    m_replace_input->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) {
        if (m_callbacks.m_on_replace_one) {
            m_callbacks.m_on_replace_one(m_replace_input->GetValue().utf8_string());
        }
    });

    auto bind_escape = [this](wxWindow *ctrl) {
        ctrl->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &evt) {
            if (evt.GetKeyCode() == WXK_ESCAPE && m_callbacks.m_on_close) {
                m_callbacks.m_on_close();
                return;
            }
            evt.Skip();
        });
    };
    bind_escape(m_find_input);
    bind_escape(m_replace_input);

    prev_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
        if (m_callbacks.m_on_find_prev) {
            m_callbacks.m_on_find_prev();
        }
    });
    next_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
        if (m_callbacks.m_on_find_next) {
            m_callbacks.m_on_find_next();
        }
    });
    rep_one_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
        if (m_callbacks.m_on_replace_one) {
            m_callbacks.m_on_replace_one(m_replace_input->GetValue().utf8_string());
        }
    });
    rep_all_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
        if (m_callbacks.m_on_replace_all) {
            m_callbacks.m_on_replace_all(m_replace_input->GetValue().utf8_string());
        }
    });
    close_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
        if (m_callbacks.m_on_close) {
            m_callbacks.m_on_close();
        }
    });

    ApplyTheme();
}

void FindReplaceBar::OpenWithMode(FindBarMode mode, const std::string &initial_query) {
    m_replace_row->Show(mode == FindBarMode::FIND_AND_REPLACE);
    if (!initial_query.empty()) {
        m_find_input->ChangeValue(wxString::FromUTF8(initial_query));
    }
    Layout();
    Fit();
    m_find_input->SetFocus();
    m_find_input->SelectAll();
    EmitQueryChanged();
}

void FindReplaceBar::SetMatchStatus(std::size_t total_matches,
                                    std::optional<std::size_t> active_index, bool invalid_regex) {
    if (invalid_regex) {
        m_status_label->SetLabel("Invalid regex");
    } else if (total_matches == 0U) {
        m_status_label->SetLabel("No results");
    } else if (active_index.has_value()) {
        m_status_label->SetLabel(std::format("{} of {}", *active_index + 1U, total_matches));
    } else {
        m_status_label->SetLabel(std::format("{} matches", total_matches));
    }
}

FindQuery FindReplaceBar::CurrentQuery() const {
    FindQuery q;
    q.m_pattern = m_find_input->GetValue().utf8_string();
    q.m_replacement = m_replace_input->GetValue().utf8_string();
    q.m_options.m_case = m_case_btn->GetValue() ? uyawa::services::CaseSensitivity::SENSITIVE
                                                : uyawa::services::CaseSensitivity::INSENSITIVE;
    q.m_options.m_mode = m_regex_btn->GetValue() ? uyawa::services::SearchMode::REGEX
                                                 : uyawa::services::SearchMode::LITERAL;
    return q;
}

void FindReplaceBar::ApplyTheme() {
    const auto &ui = m_registry->Active().m_ui;
    const wxColour surface = to_wx_colour(ui.m_surface);
    const wxColour canvas = to_wx_colour(ui.m_canvas);
    const wxColour fg = to_wx_colour(ui.m_text_primary);
    const wxColour muted = to_wx_colour(ui.m_text_muted);

    SetBackgroundColour(surface);
    m_replace_row->SetBackgroundColour(surface);
    m_find_input->SetBackgroundColour(canvas);
    m_find_input->SetForegroundColour(fg);
    m_replace_input->SetBackgroundColour(canvas);
    m_replace_input->SetForegroundColour(fg);
    m_status_label->SetForegroundColour(muted);
    Refresh(false);
}

void FindReplaceBar::EmitQueryChanged() {
    if (m_callbacks.m_on_query_changed) {
        m_callbacks.m_on_query_changed(CurrentQuery());
    }
}

}  // namespace uyawa::ui
