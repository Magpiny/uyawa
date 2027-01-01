// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/collapsible_sidebar.cpp
// Purpose:     3-state MDL Collapsible Left Sidebar & Live CWD File Explorer
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/collapsible_sidebar.hpp"

#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/dcbuffer.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/textdlg.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>

#include "uyawa/ui/mdl_dialogs.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

namespace fs = std::filesystem;

constexpr int EXPANDED_WIDTH_DIP = 268;
constexpr int RAIL_WIDTH_DIP = 34;
constexpr int HEADER_HEIGHT_DIP = 36;
constexpr int TREE_ROW_HEIGHT_DIP = 26;
constexpr int HEADER_BTN_COUNT = 3;

[[nodiscard]] std::string to_lower_ascii(std::string s) {
    for (char &ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

[[nodiscard]] wxString ellipsize_to_width(wxDC &dc, const wxString &text, int max_width) {
    if (max_width <= 8 || dc.GetTextExtent(text).GetWidth() <= max_width) {
        return text;
    }
    const wxString ellipsis = wxString::FromUTF8("…");
    const int ell_w = dc.GetTextExtent(ellipsis).GetWidth();
    if (ell_w >= max_width) {
        return ellipsis;
    }

    // Preserve file extension (e.g. "chat_panel.cpp" -> "chat_pa….cpp") via middle-truncation.
    const int dot_pos = text.Find('.', true);
    if (dot_pos > 1 && static_cast<std::size_t>(dot_pos) + 1U < text.length()) {
        const wxString ext = text.Mid(static_cast<std::size_t>(dot_pos));
        const int ext_w = dc.GetTextExtent(ext).GetWidth();
        if (ext_w + ell_w + 16 < max_width) {
            const int avail_prefix = max_width - ext_w - ell_w;
            std::size_t lo = 0U;
            std::size_t hi = static_cast<std::size_t>(dot_pos);
            while (lo < hi) {
                const std::size_t mid = lo + ((hi - lo + 1U) / 2U);
                if (dc.GetTextExtent(text.Left(mid)).GetWidth() <= avail_prefix) {
                    lo = mid;
                } else {
                    hi = mid - 1U;
                }
            }
            if (lo > 0U) {
                return text.Left(lo) + ellipsis + ext;
            }
        }
    }

    std::size_t lo = 0U;
    std::size_t hi = text.length();
    while (lo < hi) {
        const std::size_t mid = lo + ((hi - lo + 1U) / 2U);
        if (dc.GetTextExtent(text.Left(mid)).GetWidth() + ell_w <= max_width) {
            lo = mid;
        } else {
            hi = mid - 1U;
        }
    }
    return text.Left(lo) + ellipsis;
}

enum SidebarContextMenuId : int {
    ID_CTX_NEW_FILE = wxID_HIGHEST + 700,
    ID_CTX_NEW_FOLDER,
    ID_CTX_OPEN_FILE,
    ID_CTX_PREVIEW_MD,
    ID_CTX_RENAME,
    ID_CTX_DUPLICATE,
    ID_CTX_DELETE,
    ID_CTX_COPY_PATH,
    ID_CTX_COPY_REL_PATH,
    ID_CTX_OPEN_TERMINAL,
    ID_CTX_REFRESH
};

}  // namespace

CollapsibleSidebar::CollapsibleSidebar(wxWindow *parent,
                                       const uyawa::theme::ThemeRegistry &registry,
                                       SidebarActionCallback on_action,
                                       SidebarExplorerCallbacks explorer_cbs)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxWANTS_CHARS | wxBORDER_NONE),
      m_registry(&registry),
      m_on_action(std::move(on_action)),
      m_explorer_cbs(std::move(explorer_cbs)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    m_base_font_pt = std::max(8, GetFont().GetPointSize());

    m_rail_items = {
        {UiIconId::FILE_NEW, "New tab (Ctrl+N)", SidebarAction::NEW_TAB},
        {UiIconId::FILE_OPEN, "Open file (Ctrl+O)", SidebarAction::OPEN_FILE},
        {UiIconId::FOLDER_OPEN, "Open folder (Ctrl+Shift+O)", SidebarAction::OPEN_FOLDER},
        {UiIconId::SEARCH, "Quick open (Ctrl+P)", SidebarAction::QUICK_OPEN},
        {UiIconId::PALETTE, "Cycle theme (F8)", SidebarAction::CYCLE_THEME},
        {UiIconId::SIDEBAR, "Toggle sidebar (Ctrl+B)", SidebarAction::TOGGLE_SIDEBAR},
        {UiIconId::SETTINGS, "Settings (Ctrl+,)", SidebarAction::OPEN_SETTINGS},
        {UiIconId::INFO, "About Uyawa", SidebarAction::ABOUT_UYAWA},
    };

    Bind(wxEVT_PAINT, &CollapsibleSidebar::OnPaint, this);
    Bind(wxEVT_MOTION, &CollapsibleSidebar::OnMouseMove, this);
    Bind(wxEVT_LEAVE_WINDOW, &CollapsibleSidebar::OnMouseLeave, this);
    Bind(wxEVT_MOUSEWHEEL, &CollapsibleSidebar::OnMouseWheel, this);
    Bind(wxEVT_LEFT_DOWN, &CollapsibleSidebar::OnLeftDown, this);
    Bind(wxEVT_LEFT_UP, &CollapsibleSidebar::OnLeftUp, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent &) {
        m_dragging_scrollbar = false;
        m_hover_scrollbar = false;
        Refresh(false);
    });
    Bind(wxEVT_RIGHT_DOWN, &CollapsibleSidebar::OnRightDown, this);
    Bind(wxEVT_KEY_DOWN, &CollapsibleSidebar::OnKeyDown, this);
    Bind(wxEVT_SET_FOCUS, [this](wxFocusEvent &evt) {
        Refresh(false);
        evt.Skip();
    });
    Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &evt) {
        Refresh(false);
        evt.Skip();
    });
    m_fs_poll_timer.Bind(wxEVT_TIMER, [this](wxTimerEvent &) {
        if (!IsShownOnScreen() || m_workspace_root.empty() || m_state != SidebarState::EXPANDED) {
            return;
        }
        const std::uint64_t sig = ComputeWorkspaceSignature();
        if (sig != m_fs_signature) {
            m_fs_signature = sig;
            m_gitignore = uyawa::services::GitignoreFilter{};
            m_gitignore.LoadFromFileIfExists(m_workspace_root / ".gitignore");
            RebuildVisibleNodes();
            Refresh(false);
        }
    });
    m_fs_poll_timer.Start(1500);

    std::error_code ec;
    const auto cwd = fs::current_path(ec);
    if (!ec && !cwd.empty()) {
        SetWorkspaceRoot(cwd);
    }
    ApplyTheme();
}

void CollapsibleSidebar::SetSidebarState(SidebarState state) {
    m_state = state;
    m_hover_index = -1;
    m_hover_header_btn = -1;
    Refresh(false);
}

int CollapsibleSidebar::PreferredWidthPx() const {
    switch (m_state) {
        case SidebarState::EXPANDED:
            return FromDIP(EXPANDED_WIDTH_DIP);
        case SidebarState::ICON_RAIL:
            return FromDIP(RAIL_WIDTH_DIP);
        case SidebarState::HIDDEN:
            return 0;
    }
    return 0;
}

void CollapsibleSidebar::SetWorkspaceRoot(const fs::path &root) {
    std::error_code ec;
    const auto canonical = fs::weakly_canonical(root, ec);
    m_workspace_root = ec ? root : canonical;
    m_expanded_dirs.clear();
    m_scroll_y = 0;
    m_hover_index = -1;
    m_selected_index = -1;

    m_gitignore = uyawa::services::GitignoreFilter{};
    m_gitignore.LoadFromFileIfExists(m_workspace_root / ".gitignore");
    RebuildVisibleNodes();
    Refresh(false);
}

void CollapsibleSidebar::SetActiveFile(const fs::path &path) {
    if (m_active_file != path) {
        m_active_file = path;
        Refresh(false);
    }
}

void CollapsibleSidebar::RefreshTree() {
    if (!m_workspace_root.empty()) {
        RebuildVisibleNodes();
        Refresh(false);
    }
}

void CollapsibleSidebar::ApplyTheme() {
    SetBackgroundColour(to_wx_colour(m_registry->Active().m_ui.m_surface));
    Refresh(false);
}

void CollapsibleSidebar::SetUiScale(float scale) {
    m_ui_scale = std::clamp(scale, 0.80F, 1.55F);
    const double pt = std::clamp(static_cast<double>(m_base_font_pt) * m_ui_scale, 7.5, 24.0);
    wxFontInfo info(pt);
    if (!m_font_family.empty()) {
        info.FaceName(wxString::FromUTF8(m_font_family));
    }
    wxFont f(info);
    if (f.IsOk()) {
        SetFont(f);
    }
    Refresh(false);
}

void CollapsibleSidebar::SetUiFontFamily(const std::string &family) {
    m_font_family = family;
    SetUiScale(m_ui_scale);
}

void CollapsibleSidebar::SetFontPreferences(const std::string &family,
                                            std::uint16_t editor_font_px) {
    if (!family.empty()) {
        m_font_family = family;
    }
    const int mapped_pt = static_cast<int>(
        std::clamp(std::lround(static_cast<double>(editor_font_px) * 0.68), 8L, 22L));
    m_base_font_pt = mapped_pt;
    SetUiScale(m_ui_scale);
}

UiIconId CollapsibleSidebar::IconForFile(const fs::path &path) {
    const std::string ext = to_lower_ascii(path.extension().string());
    if (ext == ".md" || ext == ".markdown" || ext == ".rst") {
        return UiIconId::FILE_MARKDOWN;
    }
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".svg" || ext == ".webp" ||
        ext == ".bmp" || ext == ".gif" || ext == ".ico") {
        return UiIconId::FILE_IMAGE;
    }
    if (ext == ".cpp" || ext == ".hpp" || ext == ".cc" || ext == ".cxx" || ext == ".c" ||
        ext == ".h" || ext == ".py" || ext == ".rs" || ext == ".js" || ext == ".ts" ||
        ext == ".tsx" || ext == ".jsx" || ext == ".go" || ext == ".java" || ext == ".json" ||
        ext == ".cmake" || ext == ".sh" || ext == ".glsl" || ext == ".hlsl" || ext == ".yml" ||
        ext == ".yaml" || ext == ".toml" || ext == ".xml" || ext == ".html" || ext == ".css") {
        return UiIconId::FILE_CODE;
    }
    return UiIconId::FILE_TEXT;
}

std::uint64_t CollapsibleSidebar::ComputeWorkspaceSignature() const {
    std::uint64_t h = 14695981039346656037ULL;
    const auto mix = [&](std::uint64_t v) {
        h ^= v;
        h *= 1099511628211ULL;
    };
    const auto mix_dir = [&](const fs::path &dir) {
        std::error_code ec;
        std::vector<std::string> names;
        constexpr std::size_t kMaxPollEntries = 400U;
        for (const auto &entry : fs::directory_iterator(dir, ec)) {
            if (ec || names.size() >= kMaxPollEntries) {
                break;
            }
            const auto name = entry.path().filename().string();
            if (name == ".git") {
                continue;
            }
            names.push_back(name);
        }
        std::ranges::sort(names);
        mix(static_cast<std::uint64_t>(names.size()));
        for (const auto &n : names) {
            for (char ch : n) {
                mix(static_cast<unsigned char>(ch));
            }
            mix(0xFFU);
        }
    };
    if (!m_workspace_root.empty()) {
        mix_dir(m_workspace_root);
        for (const auto &expanded : m_expanded_dirs) {
            mix_dir(expanded);
        }
    }
    return h;
}

void CollapsibleSidebar::RebuildVisibleNodes() {
    m_visible_nodes.clear();
    if (m_workspace_root.empty()) {
        return;
    }
    PopulateDirRecursive(m_workspace_root, 0U);
    m_fs_signature = ComputeWorkspaceSignature();
}

void CollapsibleSidebar::PopulateDirRecursive(const fs::path &dir, std::uint32_t depth,
                                              bool parent_ignored) {
    if (depth > 8U) {
        return;
    }
    std::error_code ec;
    struct DirEntryInfo {
        fs::directory_entry m_entry;
        bool m_ignored{false};
    };
    std::vector<DirEntryInfo> dirs;
    std::vector<DirEntryInfo> files;

    for (const auto &entry : fs::directory_iterator(dir, ec)) {
        if (ec) {
            break;
        }
        const auto name = entry.path().filename().string();
        if (name == ".git") {
            continue;
        }

        std::error_code kind_ec;
        const bool is_dir = entry.is_directory(kind_ec);
        if (kind_ec) {
            continue;
        }

        const auto rel = fs::relative(entry.path(), m_workspace_root, kind_ec).generic_string();
        const bool ignored =
            parent_ignored ||
            (!kind_ec &&
             m_gitignore.IsIgnored(rel, is_dir ? uyawa::services::EntryKind::DIRECTORY
                                               : uyawa::services::EntryKind::REGULAR_FILE));

        if (is_dir) {
            dirs.push_back(DirEntryInfo{entry, ignored});
        } else {
            files.push_back(DirEntryInfo{entry, ignored});
        }
    }

    auto alpha_sort = [](const DirEntryInfo &a, const DirEntryInfo &b) {
        return to_lower_ascii(a.m_entry.path().filename().string()) <
               to_lower_ascii(b.m_entry.path().filename().string());
    };
    std::ranges::sort(dirs, alpha_sort);
    std::ranges::sort(files, alpha_sort);

    for (const auto &d : dirs) {
        const bool expanded = m_expanded_dirs.contains(d.m_entry.path());
        m_visible_nodes.push_back(TreeNode{
            .m_path = d.m_entry.path(),
            .m_name = d.m_entry.path().filename().string(),
            .m_depth = depth,
            .m_is_dir = true,
            .m_is_expanded = expanded,
            .m_is_ignored = d.m_ignored,
            .m_icon = expanded ? UiIconId::FOLDER_OPEN : UiIconId::FOLDER,
        });
        if (expanded) {
            PopulateDirRecursive(d.m_entry.path(), depth + 1U, d.m_ignored);
        }
    }

    for (const auto &f : files) {
        m_visible_nodes.push_back(TreeNode{
            .m_path = f.m_entry.path(),
            .m_name = f.m_entry.path().filename().string(),
            .m_depth = depth,
            .m_is_dir = false,
            .m_is_expanded = false,
            .m_is_ignored = f.m_ignored,
            .m_icon = IconForFile(f.m_entry.path()),
        });
    }
}

int CollapsibleSidebar::HitTestHeaderButton(const wxPoint &pt, wxSize sz) const {
    if (m_state != SidebarState::EXPANDED) {
        return -1;
    }
    const int header_h = FromDIP(HEADER_HEIGHT_DIP);
    if (pt.y < 0 || pt.y >= header_h) {
        return -1;
    }
    const int btn_sz = FromDIP(24);
    const int gap = FromDIP(4);
    const int right_pad = FromDIP(8);
    for (int i = 0; i < HEADER_BTN_COUNT; ++i) {
        const int bx = sz.GetWidth() - right_pad - ((HEADER_BTN_COUNT - i) * btn_sz) -
                       ((HEADER_BTN_COUNT - 1 - i) * gap);
        const int by = (header_h - btn_sz) / 2;
        if (wxRect(bx, by, btn_sz, btn_sz).Contains(pt)) {
            return i;
        }
    }
    return -1;
}

int CollapsibleSidebar::RowHeightPx() const {
    const int scaled_font_h = static_cast<int>(
        std::lround(static_cast<double>(m_base_font_pt) * static_cast<double>(m_ui_scale) * 1.65));
    return std::max(FromDIP(TREE_ROW_HEIGHT_DIP), scaled_font_h + FromDIP(8));
}

CollapsibleSidebar::ScrollbarGeometry CollapsibleSidebar::ComputeScrollbarGeometry(
    wxSize sz) const {
    ScrollbarGeometry sb;
    if (m_state != SidebarState::EXPANDED) {
        return sb;
    }
    const int header_h = FromDIP(HEADER_HEIGHT_DIP);
    const int view_h = sz.GetHeight() - header_h;
    if (view_h <= 20 || sz.GetWidth() <= 20) {
        return sb;
    }
    const int content_h = static_cast<int>(m_visible_nodes.size()) * RowHeightPx();
    if (content_h <= view_h) {
        return sb;
    }
    const int track_w = FromDIP(12);
    const int thumb_h = std::max(FromDIP(26), (view_h * view_h) / content_h);
    const int max_scroll = std::max(1, content_h - view_h);
    const int clamped_scroll = std::clamp(m_scroll_y, 0, max_scroll);
    const int thumb_y = header_h + ((clamped_scroll * (view_h - thumb_h)) / max_scroll);

    sb.m_visible = true;
    sb.m_max_scroll = max_scroll;
    sb.m_track = wxRect(sz.GetWidth() - track_w - 1, header_h, track_w, view_h);
    sb.m_thumb = wxRect(sz.GetWidth() - track_w - 1, thumb_y, track_w, thumb_h);
    return sb;
}

void CollapsibleSidebar::ScrollFromThumbTop(int thumb_top_px, const ScrollbarGeometry &sb) {
    if (!sb.m_visible) {
        return;
    }
    const int travel = std::max(1, sb.m_track.GetHeight() - sb.m_thumb.GetHeight());
    const int rel = std::clamp(thumb_top_px - sb.m_track.GetTop(), 0, travel);
    m_scroll_y = (rel * sb.m_max_scroll) / travel;
}

int CollapsibleSidebar::HitTestExpandedRow(const wxPoint &pt) const {
    const int header_h = FromDIP(HEADER_HEIGHT_DIP);
    const int row_h = RowHeightPx();
    if (pt.y < header_h) {
        return -1;
    }
    const int idx = (pt.y - header_h + m_scroll_y) / row_h;
    if (idx < 0 || static_cast<std::size_t>(idx) >= m_visible_nodes.size()) {
        return -1;
    }
    return idx;
}

int CollapsibleSidebar::HitTestRailRow(const wxPoint &pt) const {
    const int top_pad = FromDIP(uyawa::theme::space::SM);
    const int row_h = FromDIP(32);
    const int gap = FromDIP(uyawa::theme::space::XS);
    if (pt.y < top_pad) {
        return -1;
    }
    const int idx = (pt.y - top_pad) / (row_h + gap);
    if (idx < 0 || static_cast<std::size_t>(idx) >= m_rail_items.size()) {
        return -1;
    }
    return idx;
}

void CollapsibleSidebar::OnMouseMove(wxMouseEvent &evt) {
    const wxPoint pt = evt.GetPosition();
    const wxSize sz = GetClientSize();
    const auto sb = ComputeScrollbarGeometry(sz);

    if (m_dragging_scrollbar) {
        if (!evt.Dragging() || !evt.LeftIsDown()) {
            m_dragging_scrollbar = false;
            if (HasCapture()) {
                ReleaseMouse();
            }
            Refresh(false);
            return;
        }
        ScrollFromThumbTop(pt.y - m_scrollbar_grab_offset, sb);
        Refresh(false);
        return;
    }

    const bool over_sb = sb.m_visible && sb.m_track.Contains(pt);
    int new_hover = -1;
    int new_hdr = -1;

    if (!over_sb) {
        if (m_state == SidebarState::EXPANDED) {
            new_hdr = HitTestHeaderButton(pt, sz);
            new_hover = (new_hdr == -1) ? HitTestExpandedRow(pt) : -1;
        } else if (m_state == SidebarState::ICON_RAIL) {
            new_hover = HitTestRailRow(pt);
        }
    }

    const bool interactive = (over_sb || new_hover >= 0 || new_hdr >= 0);
    const wxStockCursor desired_cursor = interactive ? wxCURSOR_HAND : wxCURSOR_ARROW;
    if (desired_cursor != m_cursor_kind) {
        m_cursor_kind = desired_cursor;
        SetCursor(wxCursor(desired_cursor));
    }

    if (new_hover != m_hover_index || new_hdr != m_hover_header_btn ||
        over_sb != m_hover_scrollbar) {
        m_hover_index = new_hover;
        m_hover_header_btn = new_hdr;
        m_hover_scrollbar = over_sb;
        if (m_state == SidebarState::EXPANDED && m_hover_index >= 0 &&
            static_cast<std::size_t>(m_hover_index) < m_visible_nodes.size()) {
            const auto &hovered = m_visible_nodes[static_cast<std::size_t>(m_hover_index)];
            std::error_code ec;
            const auto rel = fs::relative(hovered.m_path, m_workspace_root, ec);
            std::string tip = ec ? hovered.m_name : rel.generic_string();
            if (hovered.m_is_ignored) {
                tip += " (ignored by .gitignore)";
            }
            SetToolTip(wxString::FromUTF8(tip));
        } else if (m_state == SidebarState::ICON_RAIL && m_hover_index >= 0 &&
                   static_cast<std::size_t>(m_hover_index) < m_rail_items.size()) {
            SetToolTip(wxString::FromUTF8(
                m_rail_items[static_cast<std::size_t>(m_hover_index)].m_tooltip));
        } else {
            UnsetToolTip();
        }
        Refresh(false);
    }
}

void CollapsibleSidebar::OnMouseLeave(wxMouseEvent & /*evt*/) {
    if (m_hover_index != -1 || m_hover_header_btn != -1 || m_hover_scrollbar) {
        m_hover_index = -1;
        m_hover_header_btn = -1;
        if (!m_dragging_scrollbar) {
            m_hover_scrollbar = false;
            if (m_cursor_kind != wxCURSOR_ARROW) {
                m_cursor_kind = wxCURSOR_ARROW;
                SetCursor(wxCursor(wxCURSOR_ARROW));
            }
        }
        Refresh(false);
    }
}

void CollapsibleSidebar::OnMouseWheel(wxMouseEvent &evt) {
    if (m_state != SidebarState::EXPANDED) {
        return;
    }
    const int row_h = RowHeightPx();
    const auto sb = ComputeScrollbarGeometry(GetClientSize());
    const int delta = (evt.GetWheelRotation() / std::max(1, evt.GetWheelDelta())) * row_h * 3;
    m_scroll_y = sb.m_visible ? std::clamp(m_scroll_y - delta, 0, sb.m_max_scroll) : 0;
    Refresh(false);
}

void CollapsibleSidebar::OnLeftDown(wxMouseEvent &evt) {
    const wxPoint pt = evt.GetPosition();
    const wxSize sz = GetClientSize();

    if (m_state == SidebarState::EXPANDED) {
        const auto sb = ComputeScrollbarGeometry(sz);
        if (sb.m_visible && sb.m_track.Contains(pt)) {
            m_dragging_scrollbar = true;
            m_hover_scrollbar = true;
            if (sb.m_thumb.Contains(pt)) {
                m_scrollbar_grab_offset = pt.y - sb.m_thumb.GetTop();
            } else {
                m_scrollbar_grab_offset = sb.m_thumb.GetHeight() / 2;
                ScrollFromThumbTop(pt.y - m_scrollbar_grab_offset, sb);
            }
            CaptureMouse();
            Refresh(false);
            return;
        }
    }

    if (m_state == SidebarState::ICON_RAIL) {
        const int idx = HitTestRailRow(pt);
        if (idx >= 0 && static_cast<std::size_t>(idx) < m_rail_items.size() && m_on_action) {
            m_on_action(m_rail_items[static_cast<std::size_t>(idx)].m_action);
        }
        return;
    }

    if (m_state == SidebarState::EXPANDED) {
        const int hdr_btn = HitTestHeaderButton(pt, sz);
        if (hdr_btn >= 0 && m_on_action) {
            constexpr std::array<SidebarAction, HEADER_BTN_COUNT> kHeaderActions{{
                SidebarAction::NEW_TAB,
                SidebarAction::OPEN_FOLDER,
                SidebarAction::QUICK_OPEN,
            }};
            m_on_action(kHeaderActions[static_cast<std::size_t>(hdr_btn)]);
            return;
        }

        const int idx = HitTestExpandedRow(pt);
        if (idx >= 0 && static_cast<std::size_t>(idx) < m_visible_nodes.size()) {
            SetFocus();
            m_selected_index = idx;
            const auto node = m_visible_nodes[static_cast<std::size_t>(idx)];
            if (node.m_is_dir) {
                if (m_expanded_dirs.contains(node.m_path)) {
                    m_expanded_dirs.erase(node.m_path);
                } else {
                    m_expanded_dirs.insert(node.m_path);
                }
                RebuildVisibleNodes();
                Refresh(false);
            } else {
                Refresh(false);
                if (m_explorer_cbs.m_on_open_file) {
                    m_explorer_cbs.m_on_open_file(node.m_path);
                }
            }
        }
    }
}

void CollapsibleSidebar::EnsureRowVisible(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= m_visible_nodes.size()) {
        return;
    }
    const wxSize sz = GetClientSize();
    const int header_h = FromDIP(HEADER_HEIGHT_DIP);
    const int view_h = std::max(1, sz.GetHeight() - header_h);
    const int row_h = RowHeightPx();
    const int row_top = index * row_h;
    const int row_bottom = row_top + row_h;
    if (row_top < m_scroll_y) {
        m_scroll_y = row_top;
    } else if (row_bottom > m_scroll_y + view_h) {
        m_scroll_y = row_bottom - view_h;
    }
    const auto sb = ComputeScrollbarGeometry(sz);
    m_scroll_y = sb.m_visible ? std::clamp(m_scroll_y, 0, sb.m_max_scroll) : 0;
}

void CollapsibleSidebar::OnKeyDown(wxKeyEvent &evt) {
    if (m_state != SidebarState::EXPANDED || m_visible_nodes.empty()) {
        evt.Skip();
        return;
    }
    const int key = evt.GetKeyCode();
    const int count = static_cast<int>(m_visible_nodes.size());
    if (m_selected_index < 0 || m_selected_index >= count) {
        // Seed selection from active file if present, otherwise first item.
        m_selected_index = 0;
        for (int i = 0; i < count; ++i) {
            if (!m_visible_nodes[static_cast<std::size_t>(i)].m_is_dir &&
                m_visible_nodes[static_cast<std::size_t>(i)].m_path == m_active_file) {
                m_selected_index = i;
                break;
            }
        }
    }

    if (key == WXK_DOWN) {
        m_selected_index = std::min(count - 1, m_selected_index + 1);
        EnsureRowVisible(m_selected_index);
        Refresh(false);
        return;
    }
    if (key == WXK_UP) {
        m_selected_index = std::max(0, m_selected_index - 1);
        EnsureRowVisible(m_selected_index);
        Refresh(false);
        return;
    }
    if (key == WXK_HOME) {
        m_selected_index = 0;
        EnsureRowVisible(m_selected_index);
        Refresh(false);
        return;
    }
    if (key == WXK_END) {
        m_selected_index = count - 1;
        EnsureRowVisible(m_selected_index);
        Refresh(false);
        return;
    }
    if (key == WXK_RIGHT) {
        const auto node = m_visible_nodes[static_cast<std::size_t>(m_selected_index)];
        if (node.m_is_dir) {
            if (!m_expanded_dirs.contains(node.m_path)) {
                m_expanded_dirs.insert(node.m_path);
                RebuildVisibleNodes();
            } else if (m_selected_index + 1 < static_cast<int>(m_visible_nodes.size()) &&
                       m_visible_nodes[static_cast<std::size_t>(m_selected_index + 1)].m_depth >
                           node.m_depth) {
                ++m_selected_index;
            }
            EnsureRowVisible(m_selected_index);
            Refresh(false);
        }
        return;
    }
    if (key == WXK_LEFT) {
        const auto node = m_visible_nodes[static_cast<std::size_t>(m_selected_index)];
        if (node.m_is_dir && m_expanded_dirs.contains(node.m_path)) {
            m_expanded_dirs.erase(node.m_path);
            RebuildVisibleNodes();
            EnsureRowVisible(m_selected_index);
            Refresh(false);
        } else if (node.m_depth > 0U) {
            // Jump up to the enclosing parent directory.
            for (int i = m_selected_index - 1; i >= 0; --i) {
                if (m_visible_nodes[static_cast<std::size_t>(i)].m_is_dir &&
                    m_visible_nodes[static_cast<std::size_t>(i)].m_depth < node.m_depth) {
                    m_selected_index = i;
                    EnsureRowVisible(m_selected_index);
                    Refresh(false);
                    break;
                }
            }
        }
        return;
    }
    if (key == WXK_RETURN || key == WXK_NUMPAD_ENTER || key == WXK_SPACE) {
        const auto node = m_visible_nodes[static_cast<std::size_t>(m_selected_index)];
        if (node.m_is_dir) {
            if (m_expanded_dirs.contains(node.m_path)) {
                m_expanded_dirs.erase(node.m_path);
            } else {
                m_expanded_dirs.insert(node.m_path);
            }
            RebuildVisibleNodes();
            EnsureRowVisible(m_selected_index);
            Refresh(false);
        } else if (m_explorer_cbs.m_on_open_file) {
            m_explorer_cbs.m_on_open_file(node.m_path);
        }
        return;
    }
    evt.Skip();
}

void CollapsibleSidebar::OnLeftUp(wxMouseEvent & /*evt*/) {
    if (m_dragging_scrollbar) {
        m_dragging_scrollbar = false;
        if (HasCapture()) {
            ReleaseMouse();
        }
        Refresh(false);
    }
}

void CollapsibleSidebar::CopyTextToClipboard(const std::string &text) const {
    if (wxTheClipboard->Open()) {
        wxTheClipboard->SetData(new wxTextDataObject(wxString::FromUTF8(text)));
        wxTheClipboard->Close();
    }
}

void CollapsibleSidebar::OnRightDown(wxMouseEvent &evt) {
    if (m_state != SidebarState::EXPANDED || m_workspace_root.empty()) {
        return;
    }
    const int idx = HitTestExpandedRow(evt.GetPosition());
    if (idx >= 0 && static_cast<std::size_t>(idx) < m_visible_nodes.size()) {
        const auto node = m_visible_nodes[static_cast<std::size_t>(idx)];
        if (node.m_is_dir) {
            ShowFolderContextMenu(node.m_path, false);
        } else {
            ShowFileContextMenu(node.m_path);
        }
    } else {
        ShowFolderContextMenu(m_workspace_root, true);
    }
}

void CollapsibleSidebar::ShowFolderContextMenu(const fs::path &folder_path, bool is_root) {
    wxMenu menu;
    menu.Append(ID_CTX_NEW_FILE, "New &File...");
    menu.Append(ID_CTX_NEW_FOLDER, "New F&older...");
    menu.AppendSeparator();
    if (!is_root) {
        menu.Append(ID_CTX_RENAME, "&Rename Folder...");
        menu.Append(ID_CTX_DELETE, "&Delete Folder...");
        menu.AppendSeparator();
    }
    menu.Append(ID_CTX_OPEN_TERMINAL, "Open in &Terminal");
    menu.Append(ID_CTX_COPY_PATH, "Copy &Path");
    menu.Append(ID_CTX_COPY_REL_PATH, "Copy Relati&ve Path");
    menu.AppendSeparator();
    menu.Append(ID_CTX_REFRESH, "Re&fresh Explorer");

    const auto is_safe_entry_name = [](const std::string &n) -> bool {
        if (n.empty() || n == "." || n == "..") {
            return false;
        }
        return n.find('/') == std::string::npos && n.find('\\') == std::string::npos &&
               n.find('\0') == std::string::npos;
    };

    const int chosen = GetPopupMenuSelectionFromUser(menu);
    std::error_code ec;
    switch (chosen) {
        case ID_CTX_NEW_FILE: {
            if (const auto name = show_mdl_prompt_dialog(this, *m_registry, "New File",
                                                         "File name:", "", "Create");
                name && is_safe_entry_name(*name)) {
                const fs::path dest = folder_path / fs::path(*name);
                if (!fs::exists(dest, ec)) {
                    std::ofstream ofs(dest);
                    ofs.close();
                    m_expanded_dirs.insert(folder_path);
                    RefreshTree();
                    if (m_explorer_cbs.m_on_open_file) {
                        m_explorer_cbs.m_on_open_file(dest);
                    }
                }
            }
            break;
        }
        case ID_CTX_NEW_FOLDER: {
            if (const auto name = show_mdl_prompt_dialog(this, *m_registry, "New Folder",
                                                         "Folder name:", "", "Create");
                name && is_safe_entry_name(*name)) {
                fs::create_directories(folder_path / fs::path(*name), ec);
                m_expanded_dirs.insert(folder_path);
                RefreshTree();
            }
            break;
        }
        case ID_CTX_RENAME: {
            const std::string cur = folder_path.filename().string();
            if (const auto next = show_mdl_prompt_dialog(this, *m_registry, "Rename Folder",
                                                         "New folder name:", cur, "Rename");
                next && is_safe_entry_name(*next) && *next != cur) {
                const fs::path dest = folder_path.parent_path() / fs::path(*next);
                fs::rename(folder_path, dest, ec);
                if (!ec) {
                    if (m_expanded_dirs.erase(folder_path) > 0U) {
                        m_expanded_dirs.insert(dest);
                    }
                    RefreshTree();
                    if (m_explorer_cbs.m_on_path_renamed) {
                        m_explorer_cbs.m_on_path_renamed(folder_path, dest);
                    }
                }
            }
            break;
        }
        case ID_CTX_DELETE: {
            if (show_mdl_confirm_dialog(this, *m_registry, "Delete Folder",
                                        "Permanently delete this folder and all its contents?",
                                        folder_path.string(), "Delete", "Cancel", true)) {
                fs::remove_all(folder_path, ec);
                if (!ec) {
                    m_expanded_dirs.erase(folder_path);
                    RefreshTree();
                    if (m_explorer_cbs.m_on_path_deleted) {
                        m_explorer_cbs.m_on_path_deleted(folder_path);
                    }
                }
            }
            break;
        }
        case ID_CTX_OPEN_TERMINAL:
            if (m_explorer_cbs.m_on_open_in_terminal) {
                m_explorer_cbs.m_on_open_in_terminal(folder_path);
            }
            break;
        case ID_CTX_COPY_PATH:
            CopyTextToClipboard(folder_path.string());
            break;
        case ID_CTX_COPY_REL_PATH: {
            const auto rel = fs::relative(folder_path, m_workspace_root, ec);
            CopyTextToClipboard(ec ? folder_path.string() : rel.generic_string());
            break;
        }
        case ID_CTX_REFRESH:
            RefreshTree();
            break;
        default:
            break;
    }
}

void CollapsibleSidebar::ShowFileContextMenu(const fs::path &file_path) {
    wxMenu menu;
    menu.Append(ID_CTX_OPEN_FILE, "&Open");
    const std::string ext = to_lower_ascii(file_path.extension().string());
    if (ext == ".md" || ext == ".markdown") {
        menu.Append(ID_CTX_PREVIEW_MD, "Preview &Markdown");
    }
    menu.AppendSeparator();
    menu.Append(ID_CTX_RENAME, "&Rename...");
    menu.Append(ID_CTX_DUPLICATE, "D&uplicate");
    menu.Append(ID_CTX_DELETE, "&Delete File...");
    menu.AppendSeparator();
    menu.Append(ID_CTX_COPY_PATH, "Copy &Path");
    menu.Append(ID_CTX_COPY_REL_PATH, "Copy Relati&ve Path");

    const int chosen = GetPopupMenuSelectionFromUser(menu);
    std::error_code ec;
    switch (chosen) {
        case ID_CTX_OPEN_FILE:
            if (m_explorer_cbs.m_on_open_file) {
                m_explorer_cbs.m_on_open_file(file_path);
            }
            break;
        case ID_CTX_PREVIEW_MD:
            if (m_explorer_cbs.m_on_preview_markdown) {
                m_explorer_cbs.m_on_preview_markdown(file_path);
            }
            break;
        case ID_CTX_RENAME: {
            const std::string cur = file_path.filename().string();
            if (const auto next = show_mdl_prompt_dialog(this, *m_registry, "Rename File",
                                                         "New file name:", cur, "Rename");
                next && !next->empty() && *next != cur) {
                const fs::path dest = file_path.parent_path() / fs::path(*next);
                fs::rename(file_path, dest, ec);
                if (!ec) {
                    RefreshTree();
                    if (m_explorer_cbs.m_on_path_renamed) {
                        m_explorer_cbs.m_on_path_renamed(file_path, dest);
                    }
                }
            }
            break;
        }
        case ID_CTX_DUPLICATE: {
            const std::string stem = file_path.stem().string();
            const std::string orig_ext = file_path.extension().string();
            fs::path dest = file_path.parent_path() / (stem + "_copy" + orig_ext);
            int counter = 2;
            while (fs::exists(dest, ec)) {
                dest = file_path.parent_path() /
                       (stem + "_copy" + std::to_string(counter++) + orig_ext);
            }
            fs::copy_file(file_path, dest, ec);
            if (!ec) {
                RefreshTree();
                if (m_explorer_cbs.m_on_open_file) {
                    m_explorer_cbs.m_on_open_file(dest);
                }
            }
            break;
        }
        case ID_CTX_DELETE: {
            if (show_mdl_confirm_dialog(this, *m_registry, "Delete File",
                                        "Permanently delete this file?", file_path.string(),
                                        "Delete", "Cancel", true)) {
                fs::remove(file_path, ec);
                if (!ec) {
                    RefreshTree();
                    if (m_explorer_cbs.m_on_path_deleted) {
                        m_explorer_cbs.m_on_path_deleted(file_path);
                    }
                }
            }
            break;
        }
        case ID_CTX_COPY_PATH:
            CopyTextToClipboard(file_path.string());
            break;
        case ID_CTX_COPY_REL_PATH: {
            const auto rel = fs::relative(file_path, m_workspace_root, ec);
            CopyTextToClipboard(ec ? file_path.string() : rel.generic_string());
            break;
        }
        default:
            break;
    }
}

void CollapsibleSidebar::PaintExpanded(wxDC &dc, wxSize sz) {
    const auto &ui = m_registry->Active().m_ui;
    const int header_h = FromDIP(HEADER_HEIGHT_DIP);
    const int pad_x = FromDIP(uyawa::theme::space::SM);
    const int icon_px = FromDIP(16);
    const int rad = FromDIP(uyawa::theme::radius::SM);

    // Workspace header bar.
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
    dc.DrawRectangle(0, 0, sz.GetWidth() - 1, header_h);

    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    dc.DrawLine(0, header_h - 1, sz.GetWidth() - 1, header_h - 1);

    wxFont header_font = GetFont();
    header_font.SetWeight(wxFONTWEIGHT_BOLD);
    dc.SetFont(header_font);
    dc.SetTextForeground(to_wx_colour(ui.m_text_primary));

    std::string folder_title = m_workspace_root.filename().string();
    if (folder_title.empty()) {
        folder_title = m_workspace_root.string();
    }
    if (folder_title.empty()) {
        folder_title = "Explorer";
    }

    const int btn_sz = FromDIP(24);
    const int gap = FromDIP(4);
    const int right_pad = FromDIP(8);
    const int buttons_area_w =
        right_pad + (HEADER_BTN_COUNT * btn_sz) + ((HEADER_BTN_COUNT - 1) * gap) + FromDIP(6);

    const wxSize title_ext = dc.GetTextExtent(wxString::FromUTF8(folder_title));
    dc.SetClippingRegion(0, 0, std::max(0, sz.GetWidth() - buttons_area_w), header_h);
    dc.DrawText(wxString::FromUTF8(folder_title), pad_x, (header_h - title_ext.GetHeight()) / 2);
    dc.DestroyClippingRegion();

    // Header quick-action SVG buttons (New File, Open Folder, Quick Open).
    constexpr std::array<UiIconId, HEADER_BTN_COUNT> kHeaderIcons{{
        UiIconId::FILE_NEW,
        UiIconId::FOLDER_OPEN,
        UiIconId::SEARCH,
    }};
    for (int i = 0; i < HEADER_BTN_COUNT; ++i) {
        const int bx = sz.GetWidth() - right_pad - ((HEADER_BTN_COUNT - i) * btn_sz) -
                       ((HEADER_BTN_COUNT - 1 - i) * gap);
        const int by = (header_h - btn_sz) / 2;
        if (i == m_hover_header_btn) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            dc.DrawRoundedRectangle(bx, by, btn_sz, btn_sz, static_cast<double>(rad));
        }
        const auto bmp = render_tinted_svg(kHeaderIcons[static_cast<std::size_t>(i)],
                                           i == m_hover_header_btn ? ui.m_accent : ui.m_text_muted,
                                           wxSize(16, 16))
                             .GetBitmapFor(this);
        if (bmp.IsOk()) {
            dc.DrawBitmap(bmp, bx + ((btn_sz - icon_px) / 2), by + ((btn_sz - icon_px) / 2), true);
        }
    }

    // Live file & folder tree rows.
    dc.SetClippingRegion(0, header_h, sz.GetWidth() - 1, std::max(0, sz.GetHeight() - header_h));
    wxFont row_font = GetFont();
    dc.SetFont(row_font);

    const int scaled_font_h = static_cast<int>(
        std::lround(static_cast<double>(m_base_font_pt) * static_cast<double>(m_ui_scale) * 1.65));
    const int row_h = std::max(FromDIP(TREE_ROW_HEIGHT_DIP), scaled_font_h + FromDIP(8));
    const int indent_step = FromDIP(14);
    const int chevron_px = FromDIP(14);

    for (std::size_t i = 0; i < m_visible_nodes.size(); ++i) {
        const int y = header_h + (static_cast<int>(i) * row_h) - m_scroll_y;
        if (y + row_h < header_h || y > sz.GetHeight()) {
            continue;
        }

        const auto &node = m_visible_nodes[i];
        const bool is_active =
            !node.m_is_dir && !m_active_file.empty() && node.m_path == m_active_file;
        const wxRect row_rect(FromDIP(4), y + FromDIP(1), sz.GetWidth() - FromDIP(10),
                              row_h - FromDIP(2));
        const bool is_selected = (static_cast<int>(i) == m_selected_index && HasFocus());
        if (is_selected) {
            dc.SetPen(wxPen(to_wx_colour(ui.m_accent), 1));
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_selection_bg)));
            dc.DrawRoundedRectangle(row_rect, static_cast<double>(rad));
        } else if (is_active) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_selection_bg)));
            dc.DrawRoundedRectangle(row_rect, static_cast<double>(rad));
        } else if (static_cast<int>(i) == m_hover_index) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            dc.DrawRoundedRectangle(row_rect, static_cast<double>(rad));
        }

        int cur_x = pad_x + (static_cast<int>(node.m_depth) * indent_step);

        const auto blend_rgb = [](std::uint32_t a, std::uint32_t b, float t) -> std::uint32_t {
            const auto ar = static_cast<float>((a >> 16U) & 0xFFU);
            const auto ag = static_cast<float>((a >> 8U) & 0xFFU);
            const auto ab = static_cast<float>(a & 0xFFU);
            const auto br = static_cast<float>((b >> 16U) & 0xFFU);
            const auto bg = static_cast<float>((b >> 8U) & 0xFFU);
            const auto bb = static_cast<float>(b & 0xFFU);
            const auto r = static_cast<std::uint32_t>(std::lround(ar + ((br - ar) * t))) & 0xFFU;
            const auto g = static_cast<std::uint32_t>(std::lround(ag + ((bg - ag) * t))) & 0xFFU;
            const auto bl = static_cast<std::uint32_t>(std::lround(ab + ((bb - ab) * t))) & 0xFFU;
            return (r << 16U) | (g << 8U) | bl;
        };
        const std::uint32_t ignored_rgb = blend_rgb(ui.m_text_muted, ui.m_surface, 0.35F);

        if (node.m_is_dir) {
            const auto chev =
                render_tinted_svg(
                    node.m_is_expanded ? UiIconId::CHEVRON_DOWN : UiIconId::CHEVRON_RIGHT,
                    node.m_is_ignored ? ignored_rgb : ui.m_text_muted, wxSize(14, 14))
                    .GetBitmapFor(this);
            if (chev.IsOk()) {
                dc.DrawBitmap(chev, cur_x, y + ((row_h - chevron_px) / 2), true);
            }
        }
        cur_x += chevron_px + FromDIP(2);

        const wxBitmapBundle icon_bundle =
            node.m_is_dir
                ? render_tinted_svg(node.m_icon, node.m_is_ignored ? ignored_rgb : ui.m_accent,
                                    wxSize(16, 16))
                : (node.m_is_ignored
                       ? render_tinted_svg(node.m_icon, ignored_rgb, wxSize(16, 16))
                       : load_pl_icon_for_path(node.m_path, ui.m_text_muted, wxSize(16, 16)));
        const auto icon_bmp = icon_bundle.GetBitmapFor(this);
        if (icon_bmp.IsOk()) {
            dc.DrawBitmap(icon_bmp, cur_x, y + ((row_h - icon_px) / 2), true);
        }
        cur_x += icon_px + FromDIP(6);

        dc.SetTextForeground(to_wx_colour(node.m_is_ignored ? ignored_rgb : ui.m_text_primary));
        const int avail_w = std::max(FromDIP(24), sz.GetWidth() - cur_x - FromDIP(10));
        const wxString label = ellipsize_to_width(dc, wxString::FromUTF8(node.m_name), avail_w);
        const wxSize ext = dc.GetTextExtent(label);
        dc.DrawText(label, cur_x, y + ((row_h - ext.GetHeight()) / 2));
    }

    // Sleek, low-glare MDL vertical scrollbar (fades when idle, expands on hover/drag).
    const auto sb = ComputeScrollbarGeometry(sz);
    if (sb.m_visible) {
        const bool active = m_hover_scrollbar || m_dragging_scrollbar;
        const bool sidebar_hovered = (m_hover_index != -1) || active;
        if (sidebar_hovered) {
            const int sb_w = FromDIP(active ? 6 : 4);
            const int sb_x = sz.GetWidth() - sb_w - FromDIP(3);
            const auto thumb_col = m_dragging_scrollbar
                                       ? to_wx_colour(ui.m_accent, 210U)
                                       : to_wx_colour(ui.m_text_muted, active ? 150U : 72U);
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(thumb_col));
            dc.DrawRoundedRectangle(sb_x, sb.m_thumb.GetTop(), sb_w, sb.m_thumb.GetHeight(),
                                    static_cast<double>(sb_w) * 0.5);
        }
    }
    dc.DestroyClippingRegion();
}

void CollapsibleSidebar::PaintIconRail(wxDC &dc, wxSize sz) {
    const auto &ui = m_registry->Active().m_ui;
    const int top_pad = FromDIP(uyawa::theme::space::SM);
    const int row_h = FromDIP(32);
    const int gap = FromDIP(uyawa::theme::space::XS);
    const int icon_px = FromDIP(18);
    const int rad = FromDIP(uyawa::theme::radius::SM);

    for (std::size_t i = 0; i < m_rail_items.size(); ++i) {
        const int y = top_pad + (static_cast<int>(i) * (row_h + gap));
        const wxRect btn_rect(FromDIP(2), y, std::max(FromDIP(24), sz.GetWidth() - FromDIP(5)),
                              row_h);
        const bool hovered = (static_cast<int>(i) == m_hover_index);

        if (hovered) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            dc.DrawRoundedRectangle(btn_rect, static_cast<double>(rad));
        }

        const auto bmp = render_tinted_svg(m_rail_items[i].m_icon,
                                           hovered ? ui.m_accent : ui.m_text_muted, wxSize(18, 18))
                             .GetBitmapFor(this);
        if (bmp.IsOk()) {
            dc.DrawBitmap(bmp, btn_rect.GetLeft() + ((btn_rect.GetWidth() - icon_px) / 2),
                          btn_rect.GetTop() + ((btn_rect.GetHeight() - icon_px) / 2), true);
        }
    }
}

void CollapsibleSidebar::OnPaint(wxPaintEvent & /*evt*/) {
    wxAutoBufferedPaintDC dc(this);
    const wxSize sz = GetClientSize();
    const auto &ui = m_registry->Active().m_ui;

    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
    dc.DrawRectangle(wxRect(sz));

    // Right 1px structural hairline.
    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
    dc.DrawLine(sz.GetWidth() - 1, 0, sz.GetWidth() - 1, sz.GetHeight());

    if (m_state == SidebarState::EXPANDED) {
        PaintExpanded(dc, sz);
    } else if (m_state == SidebarState::ICON_RAIL) {
        PaintIconRail(dc, sz);
    }
}

}  // namespace uyawa::ui
