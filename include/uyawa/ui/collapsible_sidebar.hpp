// /////////////////////////////////////////////////////////////////////////////
// Name:        include/uyawa/ui/collapsible_sidebar.hpp
// Purpose:     3-state MDL Collapsible Left Sidebar & Live CWD File Explorer
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

#pragma once

// SPDX-License-Identifier: Apache-2.0

#include <wx/panel.h>
#include <wx/timer.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "uyawa/services/gitignore_filter.hpp"
#include "uyawa/theme/theme_registry.hpp"
#include "uyawa/ui/icon_library.hpp"

namespace uyawa::ui {

enum class SidebarState : std::uint8_t {
    EXPANDED,   // 240 DIP live CWD file & folder explorer
    ICON_RAIL,  // 48 DIP compact vertical SVG icon strip
    HIDDEN      // 0 DIP Zen Mode
};

enum class SidebarAction : std::uint8_t {
    NEW_TAB,
    OPEN_FILE,
    OPEN_FOLDER,
    QUICK_OPEN,
    CYCLE_THEME,
    TOGGLE_SIDEBAR,
    RESET_LAYOUT,
    OPEN_SETTINGS,
    ABOUT_UYAWA,
    QUIT_APP
};

using SidebarActionCallback = std::function<void(SidebarAction)>;
using OpenFileCallback = std::function<void(const std::filesystem::path &)>;

struct SidebarExplorerCallbacks {
    OpenFileCallback m_on_open_file;
    std::function<void(const std::filesystem::path &)> m_on_preview_markdown;
    std::function<void(const std::filesystem::path &)> m_on_open_in_terminal;
    std::function<void(const std::filesystem::path &, const std::filesystem::path &)>
        m_on_path_renamed;
    std::function<void(const std::filesystem::path &)> m_on_path_deleted;
};

/// @brief Owner-drawn MDL v2.0 collapsible sidebar with live CWD file & folder explorer.
class CollapsibleSidebar final : public wxPanel {
   public:
    CollapsibleSidebar(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                       SidebarActionCallback on_action, SidebarExplorerCallbacks explorer_cbs);
    ~CollapsibleSidebar() override = default;

    void SetSidebarState(SidebarState state);
    [[nodiscard]] SidebarState CurrentState() const noexcept { return m_state; }
    [[nodiscard]] int PreferredWidthPx() const;

    void SetWorkspaceRoot(const std::filesystem::path &root);
    void SetActiveFile(const std::filesystem::path &path);
    [[nodiscard]] const std::filesystem::path &WorkspaceRoot() const noexcept {
        return m_workspace_root;
    }
    void RefreshTree();
    void ApplyTheme();
    void SetUiScale(float scale);
    void SetUiFontFamily(const std::string &family);
    void SetFontPreferences(const std::string &family, std::uint16_t editor_font_px);

   private:
    struct RailItem {
        UiIconId m_icon;
        std::string m_tooltip;
        SidebarAction m_action;
    };

    struct TreeNode {
        std::filesystem::path m_path;
        std::string m_name;
        std::uint32_t m_depth{0};
        bool m_is_dir{false};
        bool m_is_expanded{false};
        bool m_is_ignored{false};
        UiIconId m_icon{UiIconId::FILE_TEXT};
    };

    struct ScrollbarGeometry {
        bool m_visible{false};
        wxRect m_track{};
        wxRect m_thumb{};
        int m_max_scroll{0};
    };

    void RebuildVisibleNodes();
    void PopulateDirRecursive(const std::filesystem::path &dir, std::uint32_t depth,
                              bool parent_ignored = false);
    [[nodiscard]] std::uint64_t ComputeWorkspaceSignature() const;
    [[nodiscard]] static UiIconId IconForFile(const std::filesystem::path &path);
    [[nodiscard]] int RowHeightPx() const;
    [[nodiscard]] ScrollbarGeometry ComputeScrollbarGeometry(wxSize sz) const;
    void ScrollFromThumbTop(int thumb_top_px, const ScrollbarGeometry &sb);

    void PaintExpanded(wxDC &dc, wxSize sz);
    void PaintIconRail(wxDC &dc, wxSize sz);

    void OnPaint(wxPaintEvent &evt);
    void OnMouseMove(wxMouseEvent &evt);
    void OnMouseLeave(wxMouseEvent &evt);
    void OnMouseWheel(wxMouseEvent &evt);
    void OnLeftDown(wxMouseEvent &evt);
    void OnLeftUp(wxMouseEvent &evt);
    void OnRightDown(wxMouseEvent &evt);
    void OnKeyDown(wxKeyEvent &evt);
    void EnsureRowVisible(int index);

    void ShowFolderContextMenu(const std::filesystem::path &folder_path, bool is_root);
    void ShowFileContextMenu(const std::filesystem::path &file_path);
    void CopyTextToClipboard(const std::string &text) const;

    [[nodiscard]] int HitTestExpandedRow(const wxPoint &pt) const;
    [[nodiscard]] int HitTestRailRow(const wxPoint &pt) const;
    [[nodiscard]] int HitTestHeaderButton(const wxPoint &pt, wxSize sz) const;

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    SidebarActionCallback m_on_action;
    SidebarExplorerCallbacks m_explorer_cbs;
    SidebarState m_state{SidebarState::EXPANDED};
    std::filesystem::path m_workspace_root;
    std::filesystem::path m_active_file;
    uyawa::services::GitignoreFilter m_gitignore;
    std::set<std::filesystem::path> m_expanded_dirs;
    std::vector<TreeNode> m_visible_nodes;
    std::vector<RailItem> m_rail_items;
    int m_scroll_y{0};
    int m_hover_index{-1};
    int m_selected_index{-1};
    int m_hover_header_btn{-1};
    bool m_hover_scrollbar{false};
    bool m_dragging_scrollbar{false};
    int m_scrollbar_grab_offset{0};
    wxStockCursor m_cursor_kind{wxCURSOR_ARROW};
    float m_ui_scale{1.0F};
    int m_base_font_pt{10};
    std::string m_font_family;
    wxTimer m_fs_poll_timer;
    std::uint64_t m_fs_signature{0U};
};

}  // namespace uyawa::ui
