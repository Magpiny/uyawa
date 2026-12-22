// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/workspace_search_panel.cpp
// Purpose:     Stage 1.6 Off-thread Global Workspace Search panel (Ctrl+Shift+F)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/workspace_search_panel.hpp"

#include <wx/button.h>
#include <wx/sizer.h>

#include <format>

#include "uyawa/services/search_engine.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

WorkspaceSearchPanel::WorkspaceSearchPanel(wxWindow *parent,
                                           const uyawa::theme::ThemeRegistry &registry,
                                           const uyawa::services::WorkspaceIndexer &indexer,
                                           OpenSearchHitCallback on_open_hit,
                                           SearchCloseCallback on_close)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
      m_registry(&registry),
      m_indexer(&indexer),
      m_on_open_hit(std::move(on_open_hit)),
      m_on_close(std::move(on_close)) {
    auto *root = new wxBoxSizer(wxVERTICAL);

    // Compact header bar
    m_header = new wxPanel(this, wxID_ANY);
    auto *hdr_sizer = new wxBoxSizer(wxHORIZONTAL);
    m_title_label = new wxStaticText(m_header, wxID_ANY, "Search in Workspace (Ctrl+Shift+F)");
    wxFont tf = m_title_label->GetFont();
    tf.SetWeight(wxFONTWEIGHT_BOLD);
    tf.SetFractionalPointSize(8.5);
    m_title_label->SetFont(tf);
    hdr_sizer->Add(m_title_label, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(10));

    m_close_link = new wxStaticText(m_header, wxID_ANY, "Close");
    wxFont cf = tf;
    cf.SetWeight(wxFONTWEIGHT_NORMAL);
    m_close_link->SetFont(cf);
    m_close_link->SetCursor(wxCursor(wxCURSOR_HAND));
    m_close_link->Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent &) {
        if (m_on_close) {
            m_on_close();
        }
    });
    hdr_sizer->Add(m_close_link, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));
    m_header->SetSizer(hdr_sizer);
    m_header->SetMinSize(wxSize(-1, FromDIP(28)));
    root->Add(m_header, 0, wxEXPAND);

    // Search controls row
    auto *bar = new wxBoxSizer(wxHORIZONTAL);
    m_query_input = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, FromDIP(wxSize(280, -1)),
                                   wxTE_PROCESS_ENTER);
    m_query_input->SetHint("Search across workspace files (Enter to run)...");
    bar->Add(m_query_input, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));

    m_case_btn =
        new wxToggleButton(this, wxID_ANY, "Aa", wxDefaultPosition, FromDIP(wxSize(34, 26)));
    m_case_btn->SetToolTip("Match Case");
    bar->Add(m_case_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(4));

    m_regex_btn =
        new wxToggleButton(this, wxID_ANY, ".*", wxDefaultPosition, FromDIP(wxSize(34, 26)));
    m_regex_btn->SetToolTip("Use Regular Expression");
    bar->Add(m_regex_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));

    auto *go_btn =
        new wxButton(this, wxID_ANY, "Search", wxDefaultPosition, FromDIP(wxSize(68, 26)));
    bar->Add(go_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));

    m_status_label =
        new wxStaticText(this, wxID_ANY, "Ready", wxDefaultPosition, FromDIP(wxSize(160, -1)));
    bar->Add(m_status_label, 0, wxALIGN_CENTER_VERTICAL);
    root->Add(bar, 0, wxEXPAND | wxALL, FromDIP(6));

    // Results list
    m_results_list = new wxListBox(this, wxID_ANY);
    root->Add(m_results_list, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(6));
    SetSizer(root);

    // Event wiring
    m_query_input->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent &) { TriggerSearch(); });
    go_btn->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { TriggerSearch(); });
    m_case_btn->Bind(wxEVT_TOGGLEBUTTON, [this](wxCommandEvent &) {
        if (!m_query_input->GetValue().empty()) {
            TriggerSearch();
        }
    });
    m_regex_btn->Bind(wxEVT_TOGGLEBUTTON, [this](wxCommandEvent &) {
        if (!m_query_input->GetValue().empty()) {
            TriggerSearch();
        }
    });
    m_query_input->Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &evt) {
        if (evt.GetKeyCode() == WXK_ESCAPE && m_on_close) {
            m_on_close();
            return;
        }
        evt.Skip();
    });

    auto open_selected = [this]() {
        const int sel = m_results_list->GetSelection();
        if (sel != wxNOT_FOUND && static_cast<std::size_t>(sel) < m_hits.size() && m_on_open_hit) {
            m_on_open_hit(m_hits[static_cast<std::size_t>(sel)]);
        }
    };
    m_results_list->Bind(wxEVT_LISTBOX_DCLICK,
                         [open_selected](wxCommandEvent &) { open_selected(); });
    m_results_list->Bind(wxEVT_LISTBOX, [open_selected](wxCommandEvent &) { open_selected(); });

    ApplyTheme();
}

WorkspaceSearchPanel::~WorkspaceSearchPanel() {
    CancelActiveSearch();
}

void WorkspaceSearchPanel::SetWorkspaceRoot(const std::filesystem::path &root) {
    m_workspace_root = root;
}

void WorkspaceSearchPanel::FocusSearchInput(const std::string &seed_query) {
    if (!seed_query.empty()) {
        m_query_input->ChangeValue(wxString::FromUTF8(seed_query));
    }
    m_query_input->SetFocus();
    m_query_input->SelectAll();
    if (!seed_query.empty()) {
        TriggerSearch();
    }
}

void WorkspaceSearchPanel::CancelActiveSearch() {
    m_search_gen.fetch_add(1U);
    if (m_search_thread.joinable()) {
        m_search_thread.request_stop();
        m_search_thread.join();
    }
}

void WorkspaceSearchPanel::TriggerSearch() {
    CancelActiveSearch();
    const std::string pattern = m_query_input->GetValue().utf8_string();
    m_hits.clear();
    m_results_list->Clear();

    if (pattern.empty() || m_workspace_root.empty() || m_indexer == nullptr) {
        m_status_label->SetLabel("Ready");
        return;
    }

    uyawa::services::SearchOptions opts;
    opts.m_case = m_case_btn->GetValue() ? uyawa::services::CaseSensitivity::SENSITIVE
                                         : uyawa::services::CaseSensitivity::INSENSITIVE;
    opts.m_mode = m_regex_btn->GetValue() ? uyawa::services::SearchMode::REGEX
                                          : uyawa::services::SearchMode::LITERAL;
    opts.m_max_matches = 200U;

    const std::uint64_t gen = m_search_gen.fetch_add(1U) + 1U;
    const auto root = m_workspace_root;
    auto rel_paths = m_indexer->SnapshotPaths();
    m_status_label->SetLabel("Searching...");

    m_search_thread = std::jthread([this, gen, root, paths = std::move(rel_paths), pattern,
                                    opts](std::stop_token stop) {
        auto result = uyawa::services::search_workspace(root, paths, pattern, opts, stop);
        if (stop.stop_requested() || m_search_gen.load() != gen) {
            return;
        }
        CallAfter([this, gen, root, res = std::move(result)]() mutable {
            if (m_search_gen.load() != gen) {
                return;
            }
            m_hits.clear();
            m_results_list->Clear();
            if (!res) {
                m_status_label->SetLabel(res.error() == uyawa::services::SearchError::INVALID_REGEX
                                             ? "Invalid regex"
                                             : "No results");
                return;
            }

            std::size_t total_matches = 0U;
            std::size_t file_count = res->size();
            constexpr std::size_t kMaxUiRows = 500U;
            for (const auto &file_hit : *res) {
                for (const auto &m : file_hit.m_matches) {
                    ++total_matches;
                    if (m_hits.size() >= kMaxUiRows) {
                        continue;
                    }
                    m_hits.push_back(WorkspaceSearchHitRef{
                        .m_full_path = root / std::filesystem::path(file_hit.m_relative_path),
                        .m_one_based_line = m.m_point.m_row + 1U,
                        .m_one_based_col = m.m_point.m_column + 1U,
                    });
                    std::string preview = m.m_line_preview;
                    if (preview.size() > 110U) {
                        preview.resize(110U);
                        preview += "...";
                    }
                    m_results_list->Append(wxString::FromUTF8(std::format(
                        "{}:{}  {}", file_hit.m_relative_path, m.m_point.m_row + 1U, preview)));
                }
            }
            m_status_label->SetLabel(total_matches == 0U ? "No matches"
                                                         : std::format("{} matches in {} files",
                                                                       total_matches, file_count));
        });
    });
}

void WorkspaceSearchPanel::ApplyTheme() {
    const auto &ui = m_registry->Active().m_ui;
    SetBackgroundColour(to_wx_colour(ui.m_surface));
    m_header->SetBackgroundColour(to_wx_colour(ui.m_surface_elev));
    m_title_label->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    m_close_link->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    m_query_input->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    m_query_input->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    m_status_label->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    m_results_list->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    m_results_list->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    Refresh(false);
}

}  // namespace uyawa::ui
