// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/workspace_search_panel.hpp
// Purpose:     Stage 1.6 Off-thread Global Workspace Search panel (Ctrl+Shift+F)
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/listbox.h>
#include <wx/panel.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/tglbtn.h>

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "uyawa/services/workspace_indexer.hpp"
#include "uyawa/theme/theme_registry.hpp"

namespace uyawa::ui {

struct WorkspaceSearchHitRef {
    std::filesystem::path m_full_path;
    std::uint32_t m_one_based_line{1};
    std::uint32_t m_one_based_col{1};
};

using OpenSearchHitCallback = std::function<void(const WorkspaceSearchHitRef &)>;
using SearchCloseCallback = std::function<void()>;

/// @brief Dockable MDL Global Workspace Search panel powered by cancellable std::jthread.
class WorkspaceSearchPanel final : public wxPanel {
   public:
    WorkspaceSearchPanel(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                         const uyawa::services::WorkspaceIndexer &indexer,
                         OpenSearchHitCallback on_open_hit, SearchCloseCallback on_close);
    ~WorkspaceSearchPanel() override;

    void SetWorkspaceRoot(const std::filesystem::path &root);
    void FocusSearchInput(const std::string &seed_query = {});
    void CancelActiveSearch();
    void ApplyTheme();

   private:
    void TriggerSearch();

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    const uyawa::services::WorkspaceIndexer *m_indexer{nullptr};
    OpenSearchHitCallback m_on_open_hit;
    SearchCloseCallback m_on_close;
    std::filesystem::path m_workspace_root;

    wxPanel *m_header{nullptr};
    wxStaticText *m_title_label{nullptr};
    wxStaticText *m_close_link{nullptr};
    wxTextCtrl *m_query_input{nullptr};
    wxToggleButton *m_case_btn{nullptr};
    wxToggleButton *m_regex_btn{nullptr};
    wxStaticText *m_status_label{nullptr};
    wxListBox *m_results_list{nullptr};

    std::vector<WorkspaceSearchHitRef> m_hits;
    std::atomic<std::uint64_t> m_search_gen{0};
    std::jthread m_search_thread;
};

}  // namespace uyawa::ui
