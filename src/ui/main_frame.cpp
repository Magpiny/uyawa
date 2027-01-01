// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/main_frame.cpp
// Purpose:     Uyawa MainFrame menu bar, settings, find/replace & wxAUI shell
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/main_frame.hpp"

#include <wx/clipbrd.h>
#include <wx/dataobj.h>
#include <wx/dcbuffer.h>
#include <wx/dialog.h>
#include <wx/dirdlg.h>
#include <wx/filedlg.h>
#include <wx/graphics.h>
#include <wx/icon.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/stdpaths.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <format>
#include <fstream>
#include <sstream>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dwmapi.h>
#include <windows.h>
#elif defined(__WXGTK3__) && defined(UYAWA_HAS_GTK3_HEADERS)
#include <gtk/gtk.h>
#endif

#include "uyawa/core/fuzzy_matcher.hpp"
#include "uyawa/platform/paths.hpp"
#include "uyawa/services/git_gutter_service.hpp"
#include "uyawa/services/i18n_service.hpp"
#include "uyawa/services/search_engine.hpp"
#include "uyawa/services/task_runner.hpp"
#include "uyawa/ui/about_dialog.hpp"
#include "uyawa/ui/extensions_dialog.hpp"
#include "uyawa/ui/font_catalog.hpp"
#include "uyawa/ui/icon_library.hpp"
#include "uyawa/ui/image_canvas.hpp"
#include "uyawa/ui/language_servers_dialog.hpp"
#include "uyawa/ui/markdown_preview_canvas.hpp"
#include "uyawa/ui/mdl_aui_tab_art.hpp"
#include "uyawa/ui/mdl_dialogs.hpp"
#include "uyawa/ui/split_diff_canvas.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

class TabPageHost final : public wxPanel {
   public:
    TabPageHost(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(&registry) {
        SetBackgroundColour(to_wx_colour(registry.Active().m_ui.m_canvas));
        Bind(wxEVT_SHOW, [this](wxShowEvent &evt) {
            if (evt.IsShown()) {
                Layout();
                if (auto *canvas = dynamic_cast<EditorCanvas *>(m_content); canvas != nullptr) {
                    canvas->OnHostShown();
                }
            }
            evt.Skip();
        });
    }

    void Attach(BreadcrumbsBar *breadcrumbs, wxWindow *content) {
        m_breadcrumbs = breadcrumbs;
        m_content = content;
        auto *sz = new wxBoxSizer(wxVERTICAL);
        if (m_breadcrumbs != nullptr) {
            sz->Add(m_breadcrumbs, 0, wxEXPAND);
        }
        sz->Add(m_content, 1, wxEXPAND);
        SetSizer(sz);
    }

    void ApplyTheme() {
        SetBackgroundColour(to_wx_colour(m_registry->Active().m_ui.m_canvas));
        if (m_breadcrumbs != nullptr) {
            m_breadcrumbs->ApplyTheme();
        }
        Refresh(false);
    }

    [[nodiscard]] BreadcrumbsBar *Breadcrumbs() const noexcept { return m_breadcrumbs; }
    [[nodiscard]] wxWindow *Content() const noexcept { return m_content; }

   private:
    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    BreadcrumbsBar *m_breadcrumbs{nullptr};
    wxWindow *m_content{nullptr};
};

enum MenuCommandId : int {
    ID_FILE_NEW_TAB = wxID_HIGHEST + 100,
    ID_FILE_OPEN,
    ID_FILE_OPEN_FOLDER,
    ID_FILE_QUICK_OPEN,
    ID_FILE_SAVE,
    ID_FILE_SAVE_AS,
    ID_FILE_CLOSE_TAB,
    ID_FILE_QUIT,

    ID_EDIT_UNDO,
    ID_EDIT_REDO,
    ID_EDIT_CUT,
    ID_EDIT_COPY,
    ID_EDIT_PASTE,
    ID_EDIT_SELECT_ALL,
    ID_EDIT_SELECT_NEXT,
    ID_EDIT_DUPLICATE_LINE,
    ID_EDIT_TOGGLE_COMMENT,
    ID_EDIT_MOVE_LINE_UP,
    ID_EDIT_MOVE_LINE_DOWN,
    ID_EDIT_GOTO_LINE,
    ID_EDIT_FIND,
    ID_EDIT_FIND_IN_FILES,
    ID_EDIT_REPLACE,
    ID_EDIT_FIND_NEXT,
    ID_EDIT_FIND_PREV,
    ID_EDIT_GOTO_DEFINITION,
    ID_EDIT_HOVER_INFO,
    ID_EDIT_TRIGGER_COMPLETION,

    ID_VIEW_COMMAND_PALETTE,
    ID_VIEW_TOGGLE_SIDEBAR,
    ID_VIEW_TOGGLE_TAGBAR,
    ID_VIEW_TOGGLE_TERMINAL,
    ID_VIEW_TOGGLE_VIM_MODE,
    ID_VIEW_TOGGLE_MINIMAP,
    ID_VIEW_TOGGLE_GIT_BLAME,
    ID_VIEW_TOGGLE_INLINE_DIAG,
    ID_VIEW_PREVIEW_MARKDOWN,
    ID_VIEW_SPLIT_DIFF,
    ID_VIEW_TOGGLE_FOLD,
    ID_VIEW_FOLD_ALL,
    ID_VIEW_UNFOLD_ALL,
    ID_VIEW_CYCLE_THEME,
    ID_VIEW_SELECT_FONT,
    ID_VIEW_TOGGLE_LIGATURES,
    ID_VIEW_REFRESH_EXPLORER,
    ID_VIEW_RESET_LAYOUT,
    ID_VIEW_TOGGLE_FULLSCREEN,
    ID_VIEW_TOGGLE_MAXIMIZE,
    ID_VIEW_TOGGLE_TITLEBAR,

    ID_SETTINGS_PREFERENCES,
    ID_SETTINGS_EXTENSIONS,
    ID_SETTINGS_LSP_SERVERS,
    ID_SETTINGS_LSP_RELOAD,
    ID_SETTINGS_LINE_NUMBERS,
    ID_SETTINGS_ACTIVE_LINE,
    ID_SETTINGS_FONT_INC,
    ID_SETTINGS_FONT_DEC,
    ID_SETTINGS_FONT_RESET,
    ID_SETTINGS_FONT_BOLD,
    ID_SETTINGS_FONT_ITALIC,
    ID_SETTINGS_TAB_2,
    ID_SETTINGS_TAB_4,
    ID_SETTINGS_TAB_8,

    ID_TERM_TOGGLE,
    ID_TERM_SPLIT,
    ID_TERM_NEW,
    ID_TERM_CLEAR,

    ID_RUN_TASK_PICKER,
    ID_RUN_DEBUG_PANEL,

    ID_HELP_SHORTCUTS,
    ID_HELP_ABOUT,
    ID_HELP_LICENSE,

    ID_THEME_BASE = wxID_HIGHEST + 300,
    ID_LANG_BASE = wxID_HIGHEST + 340
};

struct BuiltinThemeChoice {
    const char *m_label;
    uyawa::theme::ThemeId m_id;
    uyawa::theme::Polarity m_polarity;
};

constexpr std::array<BuiltinThemeChoice, 10> kThemeChoices{{
    {"Mawe Dark", uyawa::theme::ThemeId::MAWE, uyawa::theme::Polarity::DARK},
    {"Mawe Light", uyawa::theme::ThemeId::MAWE, uyawa::theme::Polarity::LIGHT},
    {"Ziwa Dark", uyawa::theme::ThemeId::ZIWA, uyawa::theme::Polarity::DARK},
    {"Ziwa Light", uyawa::theme::ThemeId::ZIWA, uyawa::theme::Polarity::LIGHT},
    {"Udongo Dark", uyawa::theme::ThemeId::UDONGO, uyawa::theme::Polarity::DARK},
    {"Udongo Light", uyawa::theme::ThemeId::UDONGO, uyawa::theme::Polarity::LIGHT},
    {"Msitu Dark", uyawa::theme::ThemeId::MSITU, uyawa::theme::Polarity::DARK},
    {"Msitu Light", uyawa::theme::ThemeId::MSITU, uyawa::theme::Polarity::LIGHT},
    {"Jioni Dark", uyawa::theme::ThemeId::JIONI, uyawa::theme::Polarity::DARK},
    {"Jioni Light", uyawa::theme::ThemeId::JIONI, uyawa::theme::Polarity::LIGHT},
}};

/// @brief Owner-drawn MDL v2.0 floating Theme Switcher popup anchored above StatusBar.
class MdlThemePickerPopup final : public wxPanel {
   public:
    using SelectCallback =
        std::function<void(uyawa::theme::ThemeId id, uyawa::theme::Polarity polarity)>;

    MdlThemePickerPopup(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                        SelectCallback on_select, std::function<void()> on_dismiss)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                  wxBORDER_NONE | wxWANTS_CHARS),
          m_registry(registry),
          m_on_select(std::move(on_select)),
          m_on_dismiss(std::move(on_dismiss)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);

        m_rows.push_back(
            Row{true, "DARK", uyawa::theme::ThemeId::MAWE, uyawa::theme::Polarity::DARK});
        for (const auto &c : kThemeChoices) {
            if (c.m_polarity == uyawa::theme::Polarity::DARK) {
                m_rows.push_back(Row{false, c.m_label, c.m_id, c.m_polarity});
            }
        }
        m_rows.push_back(
            Row{true, "LIGHT", uyawa::theme::ThemeId::MAWE, uyawa::theme::Polarity::LIGHT});
        for (const auto &c : kThemeChoices) {
            if (c.m_polarity == uyawa::theme::Polarity::LIGHT) {
                m_rows.push_back(Row{false, c.m_label, c.m_id, c.m_polarity});
            }
        }

        const int w = FromDIP(236);
        const int h = ComputeTotalHeight();
        SetSize(wxSize(w, h));
        SetMinSize(wxSize(w, h));

        Bind(wxEVT_PAINT, &MdlThemePickerPopup::OnPaint, this);
        Bind(wxEVT_MOTION, &MdlThemePickerPopup::OnMouseMove, this);
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            if (m_hover_row != -1) {
                m_hover_row = -1;
                SetCursor(wxNullCursor);
                Refresh(false);
            }
        });
        Bind(wxEVT_LEFT_UP, &MdlThemePickerPopup::OnLeftUp, this);
        Bind(wxEVT_KEY_DOWN, &MdlThemePickerPopup::OnKeyDown, this);
        Bind(wxEVT_KILL_FOCUS, [this](wxFocusEvent &evt) {
            if (IsShown() && m_on_dismiss) {
                m_last_dismiss_at = std::chrono::steady_clock::now();
                m_on_dismiss();
            }
            evt.Skip();
        });
    }

    [[nodiscard]] bool RecentlyDismissed() const noexcept {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now() - m_last_dismiss_at)
                   .count() < 220;
    }

    void SyncHighlightToActive() {
        m_hover_row = -1;
        for (std::size_t i = 0U; i < m_rows.size(); ++i) {
            if (!m_rows[i].m_is_header && m_rows[i].m_id == m_registry.ActiveFamilyId() &&
                m_rows[i].m_polarity == m_registry.ActivePolarity()) {
                m_hover_row = static_cast<int>(i);
                break;
            }
        }
        Refresh(false);
    }

   private:
    struct Row {
        bool m_is_header{false};
        std::string m_label;
        uyawa::theme::ThemeId m_id{uyawa::theme::ThemeId::MAWE};
        uyawa::theme::Polarity m_polarity{uyawa::theme::Polarity::DARK};
    };

    [[nodiscard]] int HeaderHeight() const { return FromDIP(32); }
    [[nodiscard]] int SectionHeight() const { return FromDIP(22); }
    [[nodiscard]] int ItemHeight() const { return FromDIP(28); }

    [[nodiscard]] int ComputeTotalHeight() const {
        int y = HeaderHeight() + FromDIP(6);
        for (const auto &r : m_rows) {
            y += r.m_is_header ? SectionHeight() : ItemHeight();
        }
        return y + FromDIP(8);
    }

    [[nodiscard]] int HitTestRow(int py) const {
        int y = HeaderHeight() + FromDIP(6);
        for (std::size_t i = 0U; i < m_rows.size(); ++i) {
            const int rh = m_rows[i].m_is_header ? SectionHeight() : ItemHeight();
            if (py >= y && py < y + rh) {
                return m_rows[i].m_is_header ? -1 : static_cast<int>(i);
            }
            y += rh;
        }
        return -1;
    }

    void OnMouseMove(wxMouseEvent &evt) {
        const int hit = HitTestRow(evt.GetPosition().y);
        if (hit != m_hover_row) {
            m_hover_row = hit;
            SetCursor(hit >= 0 ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
            Refresh(false);
        }
    }

    void OnLeftUp(wxMouseEvent &evt) {
        const int hit = HitTestRow(evt.GetPosition().y);
        if (hit >= 0 && static_cast<std::size_t>(hit) < m_rows.size() &&
            !m_rows[static_cast<std::size_t>(hit)].m_is_header) {
            const auto &row = m_rows[static_cast<std::size_t>(hit)];
            if (m_on_select) {
                m_on_select(row.m_id, row.m_polarity);
            }
            if (m_on_dismiss) {
                m_on_dismiss();
            }
        }
    }

    void OnKeyDown(wxKeyEvent &evt) {
        const int key = evt.GetKeyCode();
        if (key == WXK_ESCAPE) {
            if (m_on_dismiss) {
                m_on_dismiss();
            }
            return;
        }
        if (key == WXK_DOWN || key == WXK_UP) {
            const int dir = (key == WXK_DOWN) ? 1 : -1;
            int idx = m_hover_row;
            const int n = static_cast<int>(m_rows.size());
            for (int step = 0; step < n; ++step) {
                idx = (idx + dir + n) % n;
                if (!m_rows[static_cast<std::size_t>(idx)].m_is_header) {
                    m_hover_row = idx;
                    Refresh(false);
                    break;
                }
            }
            return;
        }
        if (key == WXK_RETURN || key == WXK_NUMPAD_ENTER || key == WXK_SPACE) {
            if (m_hover_row >= 0 && static_cast<std::size_t>(m_hover_row) < m_rows.size() &&
                !m_rows[static_cast<std::size_t>(m_hover_row)].m_is_header) {
                const auto &row = m_rows[static_cast<std::size_t>(m_hover_row)];
                if (m_on_select) {
                    m_on_select(row.m_id, row.m_polarity);
                }
                if (m_on_dismiss) {
                    m_on_dismiss();
                }
            }
            return;
        }
        evt.Skip();
    }

    void OnPaint(wxPaintEvent &) {
        wxAutoBufferedPaintDC dc(this);
        const auto &theme = m_registry.Active();
        const auto &ui = theme.m_ui;
        const bool is_dark = (theme.m_polarity == uyawa::theme::Polarity::DARK);
        const wxSize sz = GetClientSize();
        const double card_r = static_cast<double>(FromDIP(10));

        // Base fill matching canvas edge behind rounded corners.
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
        dc.DrawRectangle(wxRect(sz));

        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) {
            gc->SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            gc->SetPen(wxPen(to_wx_colour(ui.m_border_strong), 1));
            gc->DrawRoundedRectangle(0.5, 0.5, static_cast<double>(sz.GetWidth() - 1),
                                     static_cast<double>(sz.GetHeight() - 1), card_r);
            if (is_dark) {
                gc->SetPen(
                    wxPen(wxColour(255, 255, 255, uyawa::theme::alpha::SPECULAR_TOP_RIM), 1));
                gc->StrokeLine(card_r, 1.5, static_cast<double>(sz.GetWidth()) - card_r, 1.5);
            }
        }

        // Header bar ("Color Theme" + "F8")
        const int hdr_h = HeaderHeight();
        dc.SetFont(wxFont(wxFontInfo(9.2).Family(wxFONTFAMILY_SWISS).Bold()));
        dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
        const wxString hdr_title = "Color Theme";
        const wxSize hte = dc.GetTextExtent(hdr_title);
        dc.DrawText(hdr_title, FromDIP(12), (hdr_h - hte.GetHeight()) / 2);

        dc.SetFont(wxFont(wxFontInfo(8.0).Family(wxFONTFAMILY_SWISS)));
        dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
        const wxString hint = "F8";
        const wxSize he = dc.GetTextExtent(hint);
        dc.DrawText(hint, sz.GetWidth() - FromDIP(12) - he.GetWidth(),
                    (hdr_h - he.GetHeight()) / 2);

        dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
        dc.DrawLine(1, hdr_h, sz.GetWidth() - 2, hdr_h);

        // Grouped Dark / Light theme rows with 3-color live Tulivu palette swatches
        const wxFont sec_font(wxFontInfo(7.5).Family(wxFONTFAMILY_SWISS).Bold());
        const wxFont item_font(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS));
        const wxFont item_bold(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS).Bold());

        int y = hdr_h + FromDIP(6);
        for (std::size_t i = 0U; i < m_rows.size(); ++i) {
            const auto &row = m_rows[i];
            if (row.m_is_header) {
                const int sh = SectionHeight();
                dc.SetFont(sec_font);
                dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
                const wxString sl = wxString::FromUTF8(row.m_label);
                const wxSize ste = dc.GetTextExtent(sl);
                dc.DrawText(sl, FromDIP(12), y + (sh - ste.GetHeight()) / 2 + FromDIP(1));
                y += sh;
                continue;
            }

            const int ih = ItemHeight();
            const bool is_active = (row.m_id == m_registry.ActiveFamilyId() &&
                                    row.m_polarity == m_registry.ActivePolarity());
            const bool is_hovered = (static_cast<int>(i) == m_hover_row);

            if (gc && (is_active || is_hovered)) {
                const wxColour pill_bg =
                    is_active ? to_wx_colour(ui.m_selection_bg)
                              : to_wx_colour(ui.m_surface_elev).ChangeLightness(is_dark ? 116 : 94);
                gc->SetBrush(wxBrush(pill_bg));
                gc->SetPen(*wxTRANSPARENT_PEN);
                gc->DrawRoundedRectangle(
                    static_cast<double>(FromDIP(6)), static_cast<double>(y + FromDIP(1)),
                    static_cast<double>(sz.GetWidth() - FromDIP(12)),
                    static_cast<double>(ih - FromDIP(2)), static_cast<double>(FromDIP(5)));
                if (is_active) {
                    gc->SetBrush(wxBrush(to_wx_colour(ui.m_accent)));
                    gc->DrawRoundedRectangle(static_cast<double>(FromDIP(6)),
                                             static_cast<double>(y + FromDIP(6)),
                                             static_cast<double>(FromDIP(3)),
                                             static_cast<double>(ih - FromDIP(12)), 1.5);
                }
            }

            // Miniature Tulivu palette swatch (canvas + accent dot + keyword dot)
            const auto &preview = uyawa::theme::resolve_builtin_theme(row.m_id, row.m_polarity);
            const int sw_x = FromDIP(16);
            const int sw_w = FromDIP(24);
            const int sw_h = FromDIP(14);
            const int sw_y = y + (ih - sw_h) / 2;
            if (gc) {
                gc->SetBrush(wxBrush(to_wx_colour(preview.m_ui.m_canvas)));
                gc->SetPen(wxPen(to_wx_colour(preview.m_ui.m_border_strong), 1));
                gc->DrawRoundedRectangle(static_cast<double>(sw_x), static_cast<double>(sw_y),
                                         static_cast<double>(sw_w), static_cast<double>(sw_h),
                                         static_cast<double>(FromDIP(3)));
                const double dot_d = static_cast<double>(FromDIP(5));
                const double dot_y =
                    static_cast<double>(sw_y) + (static_cast<double>(sw_h) - dot_d) * 0.5;
                gc->SetPen(*wxTRANSPARENT_PEN);
                gc->SetBrush(wxBrush(to_wx_colour(preview.m_ui.m_accent)));
                gc->DrawEllipse(static_cast<double>(sw_x + FromDIP(4)), dot_y, dot_d, dot_d);
                gc->SetBrush(wxBrush(to_wx_colour(preview.m_syntax.m_keyword)));
                gc->DrawEllipse(static_cast<double>(sw_x + FromDIP(13)), dot_y, dot_d, dot_d);
            }

            dc.SetFont(is_active ? item_bold : item_font);
            dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
            const wxString lbl = wxString::FromUTF8(row.m_label);
            const wxSize te = dc.GetTextExtent(lbl);
            dc.DrawText(lbl, sw_x + sw_w + FromDIP(10), y + (ih - te.GetHeight()) / 2);

            if (is_active) {
                dc.SetFont(item_bold);
                dc.SetTextForeground(to_wx_colour(ui.m_accent));
                const wxString chk = wxString::FromUTF8("✓");
                const wxSize ce = dc.GetTextExtent(chk);
                dc.DrawText(chk, sz.GetWidth() - FromDIP(14) - ce.GetWidth(),
                            y + (ih - ce.GetHeight()) / 2);
            }

            y += ih;
        }
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    SelectCallback m_on_select;
    std::function<void()> m_on_dismiss;
    std::vector<Row> m_rows;
    int m_hover_row{-1};
    std::chrono::steady_clock::time_point m_last_dismiss_at{};
};

}  // namespace

bool MainFrame::IsWaylandSession() noexcept {
#ifdef _WIN32
    return false;
#else
    const char *wl = std::getenv("WAYLAND_DISPLAY");
    if (wl != nullptr && wl[0] != '\0') {
        return true;
    }
    const char *session = std::getenv("XDG_SESSION_TYPE");
    return session != nullptr && std::string_view(session) == "wayland";
#endif
}

MainFrame::MainFrame(const wxString &title, bool force_software, bool safe_mode)
    : wxFrame(nullptr, wxID_ANY, title, wxDefaultPosition, wxSize(1280, 800)),
      m_force_software(force_software),
      m_safe_mode(safe_mode),
      m_lsp_manager([this](const std::string &uri) {
          CallAfter([this, uri]() { HandleLspDiagnosticsPublished(uri); });
      }) {
    m_gpu_adapter = uyawa::render::probe_host_gpu_adapter();
    const auto pref = m_force_software ? uyawa::render::RendererPreference::FORCE_SOFTWARE
                                       : uyawa::render::RendererPreference::AUTO;
#ifdef _WIN32
    constexpr auto kPlatformGpu = uyawa::render::SelectedBackendKind::D3D11;
#else
    constexpr auto kPlatformGpu = uyawa::render::SelectedBackendKind::OPENGL33;
#endif
    m_gpu_decision = uyawa::render::select_render_backend(pref, m_gpu_adapter, kPlatformGpu);
    LoadInitialSettings();
    ApplyWindowIcon();
    BuildMenuBar();

    unsigned int aui_flags =
        wxAUI_MGR_ALLOW_ACTIVE_PANE | wxAUI_MGR_LIVE_RESIZE | wxAUI_MGR_HINT_FADE;
    if (!IsWaylandSession()) {
        // GIMP/Inkscape-style floating tear-off panes enabled on Win32 & Linux X11.
        aui_flags |= wxAUI_MGR_ALLOW_FLOATING;
    }

    m_aui_manager.SetManagedWindow(this);
    m_aui_manager.SetFlags(aui_flags);
    // Cap left/right dock width (sidebar sash) to 1/5 (20%) of viewport width.
    m_aui_manager.SetDockSizeConstraint(0.20, 0.30);

    m_dock_art = new MdlAuiDockArt(m_theme_registry);
    m_aui_manager.SetArtProvider(m_dock_art);

    SidebarExplorerCallbacks explorer_cbs;
    explorer_cbs.m_on_open_file = [this](const std::filesystem::path &path) {
        const bool keep_sidebar_focus = (m_sidebar != nullptr && m_sidebar->HasFocus());
        OpenFileFromDisk(path);
        if (keep_sidebar_focus && m_sidebar != nullptr) {
            m_sidebar->SetFocus();
        }
    };
    explorer_cbs.m_on_preview_markdown = [this](const std::filesystem::path &path) {
        OpenFileFromDisk(path);
        DoPreviewMarkdown();
    };
    explorer_cbs.m_on_open_in_terminal = [this](const std::filesystem::path &dir) {
        auto &pane = m_aui_manager.GetPane("terminal");
        if (pane.IsOk() && m_terminal != nullptr) {
            pane.Show(true);
            m_aui_manager.Update();
            m_terminal->RestartShell(dir);
        }
    };
    explorer_cbs.m_on_path_renamed = [this](const std::filesystem::path &old_p,
                                            const std::filesystem::path &new_p) {
        HandleExplorerPathRenamed(old_p, new_p);
    };
    explorer_cbs.m_on_path_deleted = [this](const std::filesystem::path &deleted_p) {
        HandleExplorerPathDeleted(deleted_p);
    };

    m_sidebar = new CollapsibleSidebar(
        this, m_theme_registry, [this](SidebarAction act) { HandleSidebarAction(act); },
        std::move(explorer_cbs));
    m_sidebar->SetFontPreferences(m_font_family, m_settings_service.Current().m_font_size);

    FindBarCallbacks find_cbs;
    find_cbs.m_on_query_changed = [this](const FindQuery &q) { DoRunFindQuery(q); };
    find_cbs.m_on_find_next = [this]() { DoFindNext(); };
    find_cbs.m_on_find_prev = [this]() { DoFindPrevious(); };
    find_cbs.m_on_replace_one = [this](const std::string &rep) { DoReplaceOne(rep); };
    find_cbs.m_on_replace_all = [this](const std::string &rep) { DoReplaceAll(rep); };
    find_cbs.m_on_close = [this]() { DoCloseFindBar(); };
    m_find_bar = new FindReplaceBar(this, m_theme_registry, std::move(find_cbs));

    m_notebook =
        new wxAuiNotebook(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                          wxAUI_NB_TOP | wxAUI_NB_TAB_SPLIT | wxAUI_NB_TAB_MOVE |
                              wxAUI_NB_CLOSE_ON_ALL_TABS | wxAUI_NB_SCROLL_BUTTONS | wxBORDER_NONE);
    m_notebook->SetArtProvider(new MdlAuiTabArt(m_theme_registry));
    if (auto *tab_ctrl = m_notebook->GetActiveTabCtrl(); tab_ctrl != nullptr) {
        tab_ctrl->SetCursor(wxCursor(wxCURSOR_HAND));
        tab_ctrl->Bind(wxEVT_MOTION, [tab_ctrl](wxMouseEvent &evt) {
            tab_ctrl->Refresh(false);
            evt.Skip();
        });
        tab_ctrl->Bind(wxEVT_LEAVE_WINDOW, [tab_ctrl](wxMouseEvent &evt) {
            tab_ctrl->Refresh(false);
            evt.Skip();
        });
    }
    m_notebook->Bind(wxEVT_AUINOTEBOOK_PAGE_CHANGED, [this](wxAuiNotebookEvent &evt) {
        auto *canvas = ActiveCanvas();
        UpdateStatusForCanvas(canvas);
        if (m_sidebar != nullptr) {
            if (canvas != nullptr && canvas->FilePath().has_value()) {
                m_sidebar->SetActiveFile(*canvas->FilePath());
            } else {
                m_sidebar->SetActiveFile({});
            }
        }
        if (m_aui_manager.GetPane("find_bar").IsShown()) {
            DoRunFindQuery(m_find_bar->CurrentQuery());
        }
        if (canvas != nullptr) {
            if (auto *host = dynamic_cast<TabPageHost *>(m_notebook->GetCurrentPage());
                host != nullptr) {
                host->Layout();
            }
            canvas->OnHostShown();
        }
        evt.Skip();
    });
    m_notebook->Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSE, [this](wxAuiNotebookEvent &evt) {
        const int idx = evt.GetSelection();
        if (idx != wxNOT_FOUND) {
            if (!ConfirmCloseTab(static_cast<std::size_t>(idx))) {
                evt.Veto();
                return;
            }
            if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(static_cast<std::size_t>(idx)));
                c != nullptr && c->FilePath().has_value()) {
                m_lsp_manager.NotifyClose(*c->FilePath());
            }
        }
        evt.Skip();
    });
    m_notebook->Bind(wxEVT_AUINOTEBOOK_TAB_MIDDLE_UP, [this](wxAuiNotebookEvent &evt) {
        const int idx = evt.GetSelection();
        if (idx != wxNOT_FOUND && ConfirmCloseTab(static_cast<std::size_t>(idx))) {
            if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(static_cast<std::size_t>(idx)));
                c != nullptr && c->FilePath().has_value()) {
                m_lsp_manager.NotifyClose(*c->FilePath());
            }
            m_notebook->DeletePage(static_cast<std::size_t>(idx));
            SyncEmptyState();
        }
    });
    m_notebook->Bind(wxEVT_AUINOTEBOOK_PAGE_CLOSED, [this](wxAuiNotebookEvent &evt) {
        SyncEmptyState();
        CallAfter([this]() {
            auto *c = ActiveCanvas();
            UpdateStatusForCanvas(c);
            if (c != nullptr) {
                c->Refresh(false);
                c->SetFocus();
            }
        });
        evt.Skip();
    });
    m_notebook->Bind(wxEVT_AUINOTEBOOK_TAB_RIGHT_UP, [this](wxAuiNotebookEvent &evt) {
        const int idx = evt.GetSelection();
        if (idx != wxNOT_FOUND) {
            ShowTabContextMenu(static_cast<std::size_t>(idx));
        }
    });
    Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent &evt) {
        if (evt.CanVeto()) {
            for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
                if (!ConfirmCloseTab(i)) {
                    evt.Veto();
                    return;
                }
            }
        }
        SaveCurrentSession();
        evt.Skip();
    });

    m_breadcrumbs = new BreadcrumbsBar(this, m_theme_registry, [this](const std::string &path_str) {
        if (wxTheClipboard->Open()) {
            wxTheClipboard->SetData(new wxTextDataObject(wxString::FromUTF8(path_str)));
            wxTheClipboard->Close();
            ShowToast("Copied path");
        }
    });

    m_welcome_empty = new WelcomeCanvas(
        this, m_theme_registry,
        {
            {"Open Folder...", "Ctrl+Shift+O", [this]() { DoOpenFolderDialog(); }},
            {"New Project...", "", [this]() { DoNewProjectDialog(); }},
            {"New File", "Ctrl+N", [this]() { HandleSidebarAction(SidebarAction::NEW_TAB); }},
            {"Open File...", "Ctrl+O", [this]() { DoOpenFileDialog(); }},
            {"Command Palette...", "Ctrl+Shift+P", [this]() { DoCommandPaletteDialog(); }},
        },
        [this](const RecentEntry &entry) {
            if (entry.m_is_folder) {
                OpenWorkspaceFolder(entry.m_path);
            } else {
                OpenFileFromDisk(entry.m_path);
            }
        });

    StatusBarCallbacks sb_cbs;
    sb_cbs.m_on_debug_clicked = [this]() { DoToggleDebugPanel(); };
    sb_cbs.m_on_git_clicked = [this]() {
        if (ActiveCanvas() != nullptr) {
            DoOpenSplitDiff();
        } else {
            RefreshGitBranch();
        }
    };
    sb_cbs.m_on_diagnostics_clicked = [this]() {
        if (auto *c = ActiveCanvas(); c != nullptr) {
            if (c->GoToNextDiagnostic()) {
                c->SetFocus();
            } else {
                ShowToast("No diagnostics in this file");
            }
        }
    };
    sb_cbs.m_on_position_clicked = [this]() { DoGoToLineDialog(); };
    sb_cbs.m_on_indent_clicked = [this]() {
        auto next = m_settings_service.Current();
        next.m_tab_width = (next.m_tab_width == 2U) ? 4U : ((next.m_tab_width == 4U) ? 8U : 2U);
        ApplySettingsToWorkspace(next, m_ui_prefs, true);
        ShowToast(std::format("Indentation: {} ({})", next.m_insert_spaces ? "Spaces" : "Tabs",
                              next.m_tab_width));
    };
    sb_cbs.m_on_language_clicked = [this](const std::string &display_lang) {
        if (const auto key = m_lsp_manager.ServerKeyForDisplayLanguage(display_lang);
            key.has_value()) {
            DoLanguageServersDialog(*key);
        } else {
            DoLanguageServersDialog();
        }
    };
    sb_cbs.m_on_theme_clicked = [this]() { DoToggleThemePicker(); };
    m_status_bar = new StatusBar(this, m_theme_registry, std::move(sb_cbs));
    m_tagbar = new TagbarPanel(this, m_theme_registry, [this](std::uint32_t line) {
        if (auto *c = ActiveCanvas(); c != nullptr) {
            c->GoToLineColumn(line, 1U);
            c->SetFocus();
        }
    });
    m_debug_panel = new DebugPanel(this, m_theme_registry, [this]() {
        if (auto &p = m_aui_manager.GetPane("debug_panel"); p.IsOk() && p.IsShown()) {
            DoToggleDebugPanel();
        }
    });
    m_terminal = new TerminalPanel(this, m_theme_registry, [this]() {
        if (auto &pane = m_aui_manager.GetPane("terminal"); pane.IsOk() && pane.IsShown()) {
            DoToggleTerminal();
        }
    });
    const auto init_term_px = static_cast<std::uint16_t>(std::clamp(
        std::lround(static_cast<float>(
                        FromDIP(static_cast<int>(m_settings_service.Current().m_font_size))) *
                    0.82F),
        10L, 32L));
    m_terminal->ApplyFontConfig(m_font_path, init_term_px);

    m_search_panel = new WorkspaceSearchPanel(
        this, m_theme_registry, m_workspace_indexer,
        [this](const WorkspaceSearchHitRef &hit) {
            OpenFileFromDisk(hit.m_full_path);
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->GoToLineColumn(hit.m_one_based_line, hit.m_one_based_col);
                c->SetFocus();
            }
        },
        [this]() {
            if (auto &p = m_aui_manager.GetPane("search_panel"); p.IsOk() && p.IsShown()) {
                DoToggleWorkspaceSearch();
            }
        });
    m_search_panel->SetWorkspaceRoot(m_sidebar->WorkspaceRoot());

    const int init_max_sidebar_w = std::max(FromDIP(180), GetClientSize().GetWidth() / 4);
    // Left sidebar uses Layer(2) so it flows all the way down past bottom panels (Layer 1) to the
    // Status Bar (Layer 3).
    m_aui_manager.AddPane(
        m_sidebar, wxAuiPaneInfo()
                       .Name("sidebar")
                       .Left()
                       .Layer(2)
                       .CaptionVisible(false)
                       .CloseButton(false)
                       .MinSize(FromDIP(wxSize(48, 200)))
                       .BestSize(wxSize(std::min(FromDIP(268), init_max_sidebar_w), FromDIP(600)))
                       .MaxSize(wxSize(init_max_sidebar_w, -1))
                       .Floatable(!IsWaylandSession())
                       .Hide());

    m_aui_manager.AddPane(m_tagbar, wxAuiPaneInfo()
                                        .Name("tagbar")
                                        .Right()
                                        .Layer(1)
                                        .CaptionVisible(false)
                                        .CloseButton(false)
                                        .MinSize(FromDIP(wxSize(180, 200)))
                                        .BestSize(FromDIP(wxSize(240, 600)))
                                        .Floatable(!IsWaylandSession())
                                        .Hide());

    const int bc_h = m_breadcrumbs->ScaledHeightPx();
    m_aui_manager.AddPane(m_breadcrumbs, wxAuiPaneInfo()
                                             .Name("breadcrumbs")
                                             .Top()
                                             .Layer(0)
                                             .CaptionVisible(false)
                                             .CloseButton(false)
                                             .Gripper(false)
                                             .Resizable(false)
                                             .Floatable(false)
                                             .PaneBorder(false)
                                             .MinSize(wxSize(100, bc_h))
                                             .BestSize(wxSize(1280, bc_h))
                                             .MaxSize(wxSize(-1, bc_h))
                                             .Hide());

    m_aui_manager.AddPane(m_find_bar, wxAuiPaneInfo()
                                          .Name("find_bar")
                                          .Top()
                                          .Layer(0)
                                          .CaptionVisible(false)
                                          .CloseButton(false)
                                          .Gripper(false)
                                          .Resizable(false)
                                          .Floatable(false)
                                          .PaneBorder(false)
                                          .Hide());

    m_aui_manager.AddPane(m_notebook, wxAuiPaneInfo()
                                          .Name("editor_workspace")
                                          .CenterPane()
                                          .PaneBorder(false)
                                          .MinSize(FromDIP(wxSize(260, 160)))
                                          .Hide());

    m_aui_manager.AddPane(
        m_welcome_empty,
        wxAuiPaneInfo().Name("welcome_empty").CenterPane().PaneBorder(false).Show());

    m_aui_manager.AddPane(m_terminal, wxAuiPaneInfo()
                                          .Name("terminal")
                                          .Bottom()
                                          .Layer(1)
                                          .CaptionVisible(false)
                                          .CloseButton(false)
                                          .Gripper(false)
                                          .MinSize(FromDIP(wxSize(200, 120)))
                                          .BestSize(FromDIP(wxSize(800, 240)))
                                          .Floatable(!IsWaylandSession())
                                          .Hide());

    m_aui_manager.AddPane(m_search_panel, wxAuiPaneInfo()
                                              .Name("search_panel")
                                              .Bottom()
                                              .Layer(1)
                                              .CaptionVisible(false)
                                              .CloseButton(false)
                                              .Gripper(false)
                                              .MinSize(FromDIP(wxSize(240, 140)))
                                              .BestSize(FromDIP(wxSize(800, 240)))
                                              .Floatable(!IsWaylandSession())
                                              .Hide());

    m_aui_manager.AddPane(m_debug_panel, wxAuiPaneInfo()
                                             .Name("debug_panel")
                                             .Bottom()
                                             .Layer(1)
                                             .CaptionVisible(false)
                                             .CloseButton(false)
                                             .Gripper(false)
                                             .MinSize(FromDIP(wxSize(240, 140)))
                                             .BestSize(FromDIP(wxSize(800, 240)))
                                             .Floatable(!IsWaylandSession())
                                             .Hide());

    const int status_h = m_status_bar->ScaledHeightPx();
    m_aui_manager.AddPane(m_status_bar, wxAuiPaneInfo()
                                            .Name("status_bar")
                                            .Bottom()
                                            .Layer(3)
                                            .CaptionVisible(false)
                                            .CloseButton(false)
                                            .Gripper(false)
                                            .Resizable(false)
                                            .Floatable(false)
                                            .PaneBorder(false)
                                            .MinSize(wxSize(100, status_h))
                                            .BestSize(wxSize(1280, status_h))
                                            .MaxSize(wxSize(-1, status_h)));

    m_aui_manager.Update();
    m_default_perspective = m_aui_manager.SavePerspective();

    Bind(wxEVT_SIZE, [this](wxSizeEvent &evt) {
        evt.Skip();
        CallAfter([this]() { UpdateResponsiveLayout(); });
    });
    Bind(wxEVT_ACTIVATE, [this](wxActivateEvent &evt) {
        if (evt.GetActive() && m_has_workspace) {
            RefreshGitBranch();
        }
        evt.Skip();
    });
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent &evt) {
        const int key = evt.GetKeyCode();
        if (key == WXK_F11) {
            if (evt.ControlDown() && evt.ShiftDown()) {
                DoToggleTitleBar();
                return;
            }
            if (!evt.ControlDown() && !evt.ShiftDown() && !evt.AltDown()) {
                DoToggleFullscreen();
                return;
            }
        } else if (key == WXK_F10 && evt.AltDown() && !evt.ControlDown() && !evt.ShiftDown()) {
            DoToggleMaximize();
            return;
        }
        evt.Skip();
    });

    // Pre-warm the integrated PTY shell so Ctrl+` opens instantaneously, and populate
    // Recent folders/files on the clean first-run Welcome screen.
    if (const auto loaded = uyawa::services::load_workspace_session(m_session_file); loaded) {
        m_recent_folders = loaded->m_recent_folders;
        m_recent_files = loaded->m_recent_files;
    }
    SyncRecentItemsToWelcome();

    CallAfter([this]() {
        if (m_terminal != nullptr) {
            m_terminal->EnsureStarted(m_sidebar->WorkspaceRoot());
        }
    });

    m_theme_registry.Subscribe(
        [this](const uyawa::theme::ThemeVariant &) { ApplyThemeToWorkspace(); });

    ApplyThemeToWorkspace();
}

MainFrame::~MainFrame() {
    m_alive->store(false);
    m_lsp_manager.ShutdownAll();
    m_workspace_indexer.CancelScan();
    m_aui_manager.UnInit();
}

void MainFrame::LoadInitialSettings() {
    if (auto paths = uyawa::platform::resolve_paths(); paths) {
        (void)uyawa::platform::ensure_runtime_directories(*paths);
        m_settings_file = paths->SettingsFile();
        m_session_file = paths->SessionsDir() / "last_session.json";
        m_plugins_dir = paths->PluginsDir();
        (void)m_settings_service.LoadLayered(m_settings_file);
    }
    const auto &cur = m_settings_service.Current();
    (void)uyawa::services::I18nService::Global().SetLanguage(cur.m_language);
    m_lsp_manager.ApplyServerPreferences(cur.m_lsp_custom_paths, cur.m_lsp_disabled_servers);
    m_theme_registry.SetBuiltin(cur.m_theme_id, cur.m_polarity);
    const auto def_font = find_default_coding_font();
    m_font_family = def_font.m_family;
    m_font_path = def_font.m_file_path;

    // Auto-discover & load bundled plugins (<exe_dir>/plugins, <exe_dir>/../share/uyawa/plugins,
    // or /usr/share/uyawa/plugins) and user plugins, unless launched in --safe-mode.
    const std::filesystem::path exe_dir =
        std::filesystem::path(wxStandardPaths::Get().GetExecutablePath().utf8_string())
            .parent_path();
    const std::array<std::filesystem::path, 3> candidate_bundled_dirs{{
        exe_dir / "plugins",
        exe_dir / ".." / "share" / "uyawa" / "plugins",
        "/usr/share/uyawa/plugins",
    }};
    std::error_code pec;
    for (const auto &cand : candidate_bundled_dirs) {
        if (std::filesystem::is_directory(cand, pec) && !pec) {
            m_bundled_plugins_dir = cand;
            break;
        }
        pec.clear();
    }

    if (!m_safe_mode) {
        const auto is_disabled = [&](std::string_view plugin_id) {
            return std::find(cur.m_disabled_plugins.begin(), cur.m_disabled_plugins.end(),
                             plugin_id) != cur.m_disabled_plugins.end();
        };
        if (!m_bundled_plugins_dir.empty()) {
            for (const auto &manifest : m_plugin_host.DiscoverManifests(m_bundled_plugins_dir)) {
                if (!manifest.m_entry_path.empty() && !is_disabled(manifest.m_id)) {
                    (void)m_plugin_host.LoadNativePlugin(manifest.m_entry_path);
                }
            }
        }
        if (!m_plugins_dir.empty() && m_plugins_dir != m_bundled_plugins_dir) {
            for (const auto &manifest : m_plugin_host.DiscoverManifests(m_plugins_dir)) {
                if (!manifest.m_entry_path.empty() && !is_disabled(manifest.m_id)) {
                    (void)m_plugin_host.LoadNativePlugin(manifest.m_entry_path);
                }
            }
        }
    }
}

EditorCanvasConfig MainFrame::BuildCanvasConfig() const noexcept {
    const auto &cur = m_settings_service.Current();
    return EditorCanvasConfig{
        .m_font_size = cur.m_font_size,
        .m_tab_width = cur.m_tab_width,
        .m_insert_spaces = cur.m_insert_spaces,
        .m_show_line_numbers = m_ui_prefs.m_show_line_numbers,
        .m_highlight_active_line = m_ui_prefs.m_highlight_active_line,
        .m_enable_ligatures = cur.m_enable_ligatures,
        .m_vim_mode = m_vim_mode,
        .m_show_minimap = m_show_minimap,
        .m_show_git_blame = m_show_git_blame,
        .m_show_inline_diagnostics = m_show_inline_diagnostics,
        .m_font_bold = m_font_bold,
        .m_font_italic = m_font_italic,
        .m_ui_scale = m_ui_scale,
        .m_font_path = m_font_path,
    };
}

void MainFrame::ApplyWindowIcon() {
    wxIconBundle icons;
    for (const int sz : {16, 24, 32, 48, 64, 128}) {
        const UiIconId icon_id = (sz <= 24) ? UiIconId::APP_LOGO_CHROME : UiIconId::APP_LOGO;
        const auto bundle =
            render_tinted_svg(icon_id, m_theme_registry.Active().m_ui.m_accent, wxSize(sz, sz));
        const wxBitmap bmp = bundle.GetBitmap(wxSize(sz, sz));
        if (bmp.IsOk()) {
            wxIcon icon;
            icon.CopyFromBitmap(bmp);
            icons.AddIcon(icon);
        }
    }
    if (!icons.IsEmpty()) {
        SetIcons(icons);
    }
}

void MainFrame::UpdateResponsiveLayout() {
    const wxSize client = GetClientSize();
    if (client.GetWidth() <= 0 || client.GetHeight() <= 0 || m_sidebar == nullptr) {
        return;
    }

    // 1. Cap left sidebar max width cleanly via sidebar MaxSize (never fighting editor_workspace
    //    MinSize, which caused a blank gap when dragging the sash past the limit).
    const int max_sidebar_w = std::max(FromDIP(180), client.GetWidth() / 4);
    bool needs_update = false;

    if (auto &sb_pane = m_aui_manager.GetPane("sidebar"); sb_pane.IsOk()) {
        if (m_sidebar->CurrentState() == SidebarState::EXPANDED) {
            if (sb_pane.max_size.GetWidth() != max_sidebar_w) {
                sb_pane.MaxSize(wxSize(max_sidebar_w, -1));
                needs_update = true;
            }
            if (m_sidebar->GetSize().GetWidth() > max_sidebar_w) {
                sb_pane.BestSize(wxSize(max_sidebar_w, -1));
                needs_update = true;
            }
        }
    }

    // 2. Fluid responsive text & chrome scaling proportional to viewport area.
    const float w_ratio = static_cast<float>(client.GetWidth()) / 1280.0F;
    const float h_ratio = static_cast<float>(client.GetHeight()) / 800.0F;
    const float raw_scale = std::sqrt(std::max(0.25F, w_ratio * h_ratio));
    const float next_scale = std::clamp(std::round(raw_scale * 20.0F) / 20.0F, 0.80F, 1.50F);

    if (std::abs(next_scale - m_ui_scale) >= 0.01F) {
        m_ui_scale = next_scale;
        m_sidebar->SetUiScale(m_ui_scale);
        m_status_bar->SetUiScale(m_ui_scale);
        if (m_breadcrumbs != nullptr) {
            m_breadcrumbs->SetUiScale(m_ui_scale);
            const int bc_h = m_breadcrumbs->ScaledHeightPx();
            if (auto &bc_pane = m_aui_manager.GetPane("breadcrumbs"); bc_pane.IsOk()) {
                bc_pane.MinSize(wxSize(100, bc_h))
                    .BestSize(wxSize(client.GetWidth(), bc_h))
                    .MaxSize(wxSize(-1, bc_h));
            }
        }

        const int status_h = m_status_bar->ScaledHeightPx();
        if (auto &st_pane = m_aui_manager.GetPane("status_bar"); st_pane.IsOk()) {
            st_pane.MinSize(wxSize(100, status_h))
                .BestSize(wxSize(client.GetWidth(), status_h))
                .MaxSize(wxSize(-1, status_h));
        }

        const auto cfg = BuildCanvasConfig();
        if (m_terminal != nullptr) {
            const auto term_px = static_cast<std::uint16_t>(std::clamp(
                std::lround(static_cast<float>(FromDIP(cfg.m_font_size)) * 0.82F * m_ui_scale), 10L,
                32L));
            m_terminal->ApplyFontConfig(m_font_path, term_px);
        }
        for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
            if (auto *host = dynamic_cast<TabPageHost *>(m_notebook->GetPage(i));
                host != nullptr && host->Breadcrumbs() != nullptr) {
                host->Breadcrumbs()->SetUiScale(m_ui_scale);
                host->Layout();
            }
            if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(i)); canvas != nullptr) {
                canvas->ApplyConfig(cfg);
            } else if (auto *diff = dynamic_cast<SplitDiffCanvas *>(PageContent(i));
                       diff != nullptr) {
                diff->SetUiScale(m_ui_scale);
            }
        }
        needs_update = true;
    }

    if (needs_update) {
        m_aui_manager.Update();
    }
    PositionThemePicker();
}

void MainFrame::BuildMenuBar() {
    const auto tr_wx = [](std::string_view key, std::string_view accel = {}) -> wxString {
        std::string s = uyawa::services::tr(key);
        if (!accel.empty()) {
            s.push_back('\t');
            s.append(accel);
        }
        return wxString::FromUTF8(s);
    };

    const wxFont ui_chrome_font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS));
    if (ui_chrome_font.IsOk()) {
        SetFont(ui_chrome_font);
    }
    auto *menu_bar = new wxMenuBar();
    if (ui_chrome_font.IsOk()) {
        menu_bar->SetFont(ui_chrome_font);
    }

    // File menu
    auto *file_menu = new wxMenu();
    file_menu->Append(ID_FILE_NEW_TAB, tr_wx("&New Tab", "Ctrl+N"));
    file_menu->Append(ID_FILE_OPEN, tr_wx("&Open File...", "Ctrl+O"));
    file_menu->Append(ID_FILE_OPEN_FOLDER, tr_wx("Open &Folder...", "Ctrl+Shift+O"));
    file_menu->Append(ID_FILE_QUICK_OPEN, tr_wx("&Quick Open...", "Ctrl+P"));
    file_menu->AppendSeparator();
    file_menu->Append(ID_FILE_SAVE, tr_wx("&Save", "Ctrl+S"));
    file_menu->Append(ID_FILE_SAVE_AS, tr_wx("Save &As...", "Ctrl+Shift+S"));
    file_menu->AppendSeparator();
    file_menu->Append(ID_FILE_CLOSE_TAB, tr_wx("&Close Tab", "Ctrl+W"));
    file_menu->Append(ID_FILE_QUIT, tr_wx("&Quit Uyawa", "Ctrl+Q"));
    menu_bar->Append(file_menu, tr_wx("&File"));

    // Edit menu
    auto *edit_menu = new wxMenu();
    edit_menu->Append(ID_EDIT_UNDO, tr_wx("&Undo", "Ctrl+Z"));
    edit_menu->Append(ID_EDIT_REDO, tr_wx("&Redo", "Ctrl+Shift+Z"));
    edit_menu->AppendSeparator();
    edit_menu->Append(ID_EDIT_CUT, tr_wx("Cu&t", "Ctrl+X"));
    edit_menu->Append(ID_EDIT_COPY, tr_wx("&Copy", "Ctrl+C"));
    edit_menu->Append(ID_EDIT_PASTE, tr_wx("&Paste", "Ctrl+V"));
    edit_menu->AppendSeparator();
    edit_menu->Append(ID_EDIT_SELECT_ALL, tr_wx("Select &All", "Ctrl+A"));
    edit_menu->Append(ID_EDIT_SELECT_NEXT, "Select &Next Occurrence\tCtrl+D");
    edit_menu->Append(ID_EDIT_DUPLICATE_LINE, "&Duplicate Line\tShift+Alt+D");
    edit_menu->Append(ID_EDIT_TOGGLE_COMMENT, "Toggle Line C&omment\tCtrl+/");
    edit_menu->Append(ID_EDIT_MOVE_LINE_UP, "Move Line &Up\tAlt+Up");
    edit_menu->Append(ID_EDIT_MOVE_LINE_DOWN, "Move Line Do&wn\tAlt+Down");
    edit_menu->AppendSeparator();
    edit_menu->Append(ID_EDIT_GOTO_LINE, tr_wx("&Go to Line...", "Ctrl+G"));
    edit_menu->Append(ID_EDIT_FIND, tr_wx("&Find...", "Ctrl+F"));
    edit_menu->Append(ID_EDIT_FIND_IN_FILES, tr_wx("Find in &Workspace...", "Ctrl+Shift+F"));
    edit_menu->Append(ID_EDIT_REPLACE, tr_wx("&Replace...", "Ctrl+H"));
    edit_menu->Append(ID_EDIT_FIND_NEXT, "Find Ne&xt\tF3");
    edit_menu->Append(ID_EDIT_FIND_PREV, "Find Pre&vious\tShift+F3");
    edit_menu->AppendSeparator();
    edit_menu->Append(ID_EDIT_GOTO_DEFINITION, "Go to &Definition\tF12");
    edit_menu->Append(ID_EDIT_HOVER_INFO, "Show &Hover Documentation\tCtrl+K");
    edit_menu->Append(ID_EDIT_TRIGGER_COMPLETION, "Trigger Auto&complete\tCtrl+Space");
    menu_bar->Append(edit_menu, tr_wx("&Edit"));

    // View menu
    auto *view_menu = new wxMenu();
    view_menu->Append(ID_VIEW_COMMAND_PALETTE, tr_wx("Command &Palette...", "Ctrl+Shift+P"));
    view_menu->AppendSeparator();
    view_menu->Append(ID_VIEW_TOGGLE_SIDEBAR, tr_wx("Toggle &Sidebar", "Ctrl+B"));
    view_menu->Append(ID_VIEW_TOGGLE_TAGBAR, tr_wx("Toggle &Tagbar Outline", "Alt+O"));
    view_menu->Append(ID_VIEW_TOGGLE_TERMINAL, tr_wx("Toggle &Terminal", "Ctrl+`"));
    view_menu->AppendSeparator();
    auto *vim_item = view_menu->AppendCheckItem(ID_VIEW_TOGGLE_VIM_MODE, tr_wx("&Vim Mode"));
    vim_item->Check(m_vim_mode);
    auto *mm_item = view_menu->AppendCheckItem(ID_VIEW_TOGGLE_MINIMAP, tr_wx("Show &Minimap"));
    mm_item->Check(m_show_minimap);
    auto *blame_item =
        view_menu->AppendCheckItem(ID_VIEW_TOGGLE_GIT_BLAME, tr_wx("Inline Git &Blame"));
    blame_item->Check(m_show_git_blame);
    auto *diag_item =
        view_menu->AppendCheckItem(ID_VIEW_TOGGLE_INLINE_DIAG, tr_wx("Inline &Diagnostics"));
    diag_item->Check(m_show_inline_diagnostics);
    view_menu->AppendSeparator();
    view_menu->Append(ID_VIEW_PREVIEW_MARKDOWN, tr_wx("Preview &Markdown", "Ctrl+Shift+M"));
    view_menu->Append(ID_VIEW_SPLIT_DIFF, tr_wx("Show Split &Diff", "Ctrl+Shift+D"));
    view_menu->AppendSeparator();
    view_menu->Append(ID_VIEW_TOGGLE_FOLD, "Toggle &Fold at Cursor\tCtrl+Shift+[");
    view_menu->Append(ID_VIEW_FOLD_ALL, "Fold &All Regions");
    view_menu->Append(ID_VIEW_UNFOLD_ALL, "&Unfold All Regions\tCtrl+Shift+]");
    view_menu->AppendSeparator();
    view_menu->Append(ID_VIEW_CYCLE_THEME, tr_wx("Cycle &Theme", "F8"));

    auto *theme_submenu = new wxMenu();
    for (std::size_t i = 0; i < kThemeChoices.size(); ++i) {
        theme_submenu->Append(ID_THEME_BASE + static_cast<int>(i), kThemeChoices[i].m_label);
    }
    view_menu->AppendSubMenu(theme_submenu, tr_wx("Select &Theme"));
    view_menu->Append(ID_VIEW_SELECT_FONT, tr_wx("Select System &Font..."));
    auto *lig_item =
        view_menu->AppendCheckItem(ID_VIEW_TOGGLE_LIGATURES, "Enable &Ligatures && Glyphs");
    lig_item->Check(m_settings_service.Current().m_enable_ligatures);
    view_menu->AppendSeparator();
    view_menu->Append(ID_VIEW_TOGGLE_FULLSCREEN, "Toggle &Fullscreen\tF11");
    view_menu->Append(ID_VIEW_TOGGLE_MAXIMIZE, "&Maximize / Restore\tAlt+F10");
    view_menu->Append(ID_VIEW_TOGGLE_TITLEBAR, "Toggle &Title Bar\tCtrl+Shift+F11");
    view_menu->AppendSeparator();
    view_menu->Append(ID_VIEW_REFRESH_EXPLORER, "&Refresh Explorer");
    view_menu->Append(ID_VIEW_RESET_LAYOUT, "Reset Workspace &Layout");
    menu_bar->Append(view_menu, tr_wx("&View"));

    // Settings menu
    auto *settings_menu = new wxMenu();
    settings_menu->Append(ID_SETTINGS_PREFERENCES, tr_wx("&Preferences...", "Ctrl+,"));
    settings_menu->Append(ID_SETTINGS_EXTENSIONS,
                          tr_wx("&Extensions && Plugins...", "Ctrl+Shift+X"));
    settings_menu->Append(ID_SETTINGS_LSP_SERVERS, tr_wx("Language &Servers..."));
    settings_menu->Append(ID_SETTINGS_LSP_RELOAD, tr_wx("&Reload Language Servers"));
    settings_menu->AppendSeparator();
    auto *lang_submenu = new wxMenu();
    const auto active_lang = uyawa::services::I18nService::Global().CurrentLanguage();
    for (std::size_t i = 0U; i < uyawa::services::kSupportedLanguages.size(); ++i) {
        const auto &ld = uyawa::services::kSupportedLanguages[i];
        const std::string lbl =
            std::string(ld.m_native_name) + " (" + std::string(ld.m_english_name) + ")";
        auto *item = lang_submenu->AppendRadioItem(ID_LANG_BASE + static_cast<int>(i),
                                                   wxString::FromUTF8(lbl));
        if (ld.m_code == active_lang) {
            item->Check(true);
        }
    }
    settings_menu->AppendSubMenu(lang_submenu, tr_wx("&Language"));
    settings_menu->AppendSeparator();
    auto *line_num_item =
        settings_menu->AppendCheckItem(ID_SETTINGS_LINE_NUMBERS, "Show &Line Numbers");
    line_num_item->Check(m_ui_prefs.m_show_line_numbers);
    auto *active_line_item =
        settings_menu->AppendCheckItem(ID_SETTINGS_ACTIVE_LINE, "Highlight &Active Line");
    active_line_item->Check(m_ui_prefs.m_highlight_active_line);

    auto *font_submenu = new wxMenu();
    font_submenu->Append(ID_SETTINGS_FONT_INC, "&Increase Font Size\tCtrl+=");
    font_submenu->Append(ID_SETTINGS_FONT_DEC, "&Decrease Font Size\tCtrl+-");
    font_submenu->Append(ID_SETTINGS_FONT_RESET, "&Reset Font Size (15 px)\tCtrl+0");
    font_submenu->AppendSeparator();
    auto *bold_item = font_submenu->AppendCheckItem(ID_SETTINGS_FONT_BOLD, tr_wx("&Bold Text"));
    bold_item->Check(m_font_bold);
    auto *italic_item =
        font_submenu->AppendCheckItem(ID_SETTINGS_FONT_ITALIC, tr_wx("&Italic Text"));
    italic_item->Check(m_font_italic);
    settings_menu->AppendSubMenu(font_submenu, tr_wx("&Font"));

    auto *tab_submenu = new wxMenu();
    tab_submenu->Append(ID_SETTINGS_TAB_2, "2 Spaces");
    tab_submenu->Append(ID_SETTINGS_TAB_4, "4 Spaces");
    tab_submenu->Append(ID_SETTINGS_TAB_8, "8 Spaces");
    settings_menu->AppendSubMenu(tab_submenu, "&Tab Width");
    menu_bar->Append(settings_menu, tr_wx("&Settings"));

    // Terminal menu
    auto *term_menu = new wxMenu();
    term_menu->Append(ID_TERM_TOGGLE, tr_wx("Toggle &Terminal", "Ctrl+`"));
    term_menu->Append(ID_TERM_SPLIT, tr_wx("&Split / Unsplit Terminal", "Ctrl+Shift+5"));
    term_menu->Append(ID_TERM_NEW, tr_wx("&New / Restart Shell"));
    term_menu->Append(ID_TERM_CLEAR, tr_wx("&Clear Terminal"));
    menu_bar->Append(term_menu, tr_wx("&Terminal"));

    // Run menu
    auto *run_menu = new wxMenu();
    run_menu->Append(ID_RUN_TASK_PICKER, tr_wx("&Run Build / Test Task...", "Ctrl+Shift+B"));
    run_menu->Append(ID_RUN_DEBUG_PANEL, tr_wx("&Debug C++ / Rust...", "F5"));
    menu_bar->Append(run_menu, tr_wx("&Run"));

    // Help menu
    auto *help_menu = new wxMenu();
    help_menu->Append(ID_HELP_SHORTCUTS, tr_wx("&Keyboard Shortcuts...", "Ctrl+Shift+?"));
    help_menu->AppendSeparator();
    help_menu->Append(ID_HELP_ABOUT, tr_wx("&About Uyawa..."));
    help_menu->Append(ID_HELP_LICENSE, tr_wx("Apache-2.0 &License..."));
    menu_bar->Append(help_menu, tr_wx("&Help"));

    auto *old_bar = GetMenuBar();
    SetMenuBar(menu_bar);
    delete old_bar;

    static bool s_menus_bound = false;
    if (s_menus_bound) {
        return;
    }
    s_menus_bound = true;

    for (std::size_t i = 0U; i < uyawa::services::kSupportedLanguages.size(); ++i) {
        Bind(
            wxEVT_MENU,
            [this, i](wxCommandEvent &) {
                const auto &ld = uyawa::services::kSupportedLanguages[i];
                (void)uyawa::services::I18nService::Global().SetLanguage(ld.m_code);
                auto next = m_settings_service.Current();
                next.m_language = std::string(ld.m_code);
                m_settings_service.Update(next);
                if (!m_settings_file.empty()) {
                    (void)m_settings_service.SaveToFile(m_settings_file);
                }
                BuildMenuBar();
                ShowToast("Language: " + std::string(ld.m_native_name));
            },
            ID_LANG_BASE + static_cast<int>(i));
    }

    // File bindings
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { HandleSidebarAction(SidebarAction::NEW_TAB); },
        ID_FILE_NEW_TAB);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoOpenFileDialog(); }, ID_FILE_OPEN);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoOpenFolderDialog(); }, ID_FILE_OPEN_FOLDER);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoQuickOpenDialog(); }, ID_FILE_QUICK_OPEN);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoSaveActiveTab(); }, ID_FILE_SAVE);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoSaveAsActiveTab(); }, ID_FILE_SAVE_AS);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoCloseActiveTab(); }, ID_FILE_CLOSE_TAB);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { Close(false); }, ID_FILE_QUIT);

    // Edit bindings
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->Undo();
            }
        },
        ID_EDIT_UNDO);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->Redo();
            }
        },
        ID_EDIT_REDO);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->Cut();
            }
        },
        ID_EDIT_CUT);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->Copy();
            }
        },
        ID_EDIT_COPY);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->Paste();
            }
        },
        ID_EDIT_PASTE);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->SelectAll();
            }
        },
        ID_EDIT_SELECT_ALL);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->SelectNextOccurrence();
            }
        },
        ID_EDIT_SELECT_NEXT);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->DuplicateLine();
            }
        },
        ID_EDIT_DUPLICATE_LINE);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->ToggleLineComment();
            }
        },
        ID_EDIT_TOGGLE_COMMENT);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->MoveLineUp();
            }
        },
        ID_EDIT_MOVE_LINE_UP);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->MoveLineDown();
            }
        },
        ID_EDIT_MOVE_LINE_DOWN);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoGoToLineDialog(); }, ID_EDIT_GOTO_LINE);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { DoOpenFindBar(FindBarMode::FIND_ONLY); },
        ID_EDIT_FIND);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { DoToggleWorkspaceSearch(); }, ID_EDIT_FIND_IN_FILES);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { DoOpenFindBar(FindBarMode::FIND_AND_REPLACE); },
        ID_EDIT_REPLACE);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoFindNext(); }, ID_EDIT_FIND_NEXT);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoFindPrevious(); }, ID_EDIT_FIND_PREV);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoLspGoToDefinition(); }, ID_EDIT_GOTO_DEFINITION);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoLspHoverInfo(); }, ID_EDIT_HOVER_INFO);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoLspCompletion(); }, ID_EDIT_TRIGGER_COMPLETION);

    // View bindings
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { DoCommandPaletteDialog(); },
        ID_VIEW_COMMAND_PALETTE);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { CycleSidebarState(); }, ID_VIEW_TOGGLE_SIDEBAR);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoToggleTagbar(); }, ID_VIEW_TOGGLE_TAGBAR);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoToggleTerminal(); }, ID_VIEW_TOGGLE_TERMINAL);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            m_vim_mode = evt.IsChecked();
            const auto cfg = BuildCanvasConfig();
            for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
                if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(i)); c != nullptr) {
                    c->ApplyConfig(cfg);
                }
            }
            UpdateStatusForCanvas(ActiveCanvas());
            ShowToast(m_vim_mode ? "Vim Mode enabled (NORMAL)" : "Vim Mode disabled");
        },
        ID_VIEW_TOGGLE_VIM_MODE);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            m_show_minimap = evt.IsChecked();
            const auto cfg = BuildCanvasConfig();
            for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
                if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(i)); c != nullptr) {
                    c->ApplyConfig(cfg);
                }
            }
        },
        ID_VIEW_TOGGLE_MINIMAP);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            m_show_git_blame = evt.IsChecked();
            const auto cfg = BuildCanvasConfig();
            for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
                if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(i)); c != nullptr) {
                    c->ApplyConfig(cfg);
                }
            }
        },
        ID_VIEW_TOGGLE_GIT_BLAME);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            m_show_inline_diagnostics = evt.IsChecked();
            const auto cfg = BuildCanvasConfig();
            for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
                if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(i)); c != nullptr) {
                    c->ApplyConfig(cfg);
                }
            }
        },
        ID_VIEW_TOGGLE_INLINE_DIAG);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoPreviewMarkdown(); }, ID_VIEW_PREVIEW_MARKDOWN);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoOpenSplitDiff(); }, ID_VIEW_SPLIT_DIFF);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->ToggleFoldAtCursor();
            }
        },
        ID_VIEW_TOGGLE_FOLD);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->FoldAll();
            }
        },
        ID_VIEW_FOLD_ALL);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (auto *c = ActiveCanvas(); c != nullptr) {
                c->UnfoldAll();
            }
        },
        ID_VIEW_UNFOLD_ALL);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { CycleThemeLive(); }, ID_VIEW_CYCLE_THEME);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoSelectSystemFont(); }, ID_VIEW_SELECT_FONT);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            auto next = m_settings_service.Current();
            next.m_enable_ligatures = evt.IsChecked();
            ApplySettingsToWorkspace(next, m_ui_prefs, true);
        },
        ID_VIEW_TOGGLE_LIGATURES);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            m_sidebar->RefreshTree();
            if (!m_sidebar->WorkspaceRoot().empty()) {
                m_workspace_indexer.StartScan(m_sidebar->WorkspaceRoot());
            }
        },
        ID_VIEW_REFRESH_EXPLORER);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { HandleSidebarAction(SidebarAction::RESET_LAYOUT); },
        ID_VIEW_RESET_LAYOUT);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoToggleFullscreen(); }, ID_VIEW_TOGGLE_FULLSCREEN);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoToggleMaximize(); }, ID_VIEW_TOGGLE_MAXIMIZE);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoToggleTitleBar(); }, ID_VIEW_TOGGLE_TITLEBAR);

    for (std::size_t i = 0; i < kThemeChoices.size(); ++i) {
        Bind(
            wxEVT_MENU,
            [this, choice = kThemeChoices[i]](wxCommandEvent &) {
                auto next = m_settings_service.Current();
                next.m_theme_id = choice.m_id;
                next.m_polarity = choice.m_polarity;
                ApplySettingsToWorkspace(next, m_ui_prefs, true);
            },
            ID_THEME_BASE + static_cast<int>(i));
    }

    // Settings bindings
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoOpenSettingsDialog(); }, ID_SETTINGS_PREFERENCES);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { DoOpenExtensionsDialog(); }, ID_SETTINGS_EXTENSIONS);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { DoLanguageServersDialog(); },
        ID_SETTINGS_LSP_SERVERS);
    Bind(
        wxEVT_MENU, [this](wxCommandEvent &) { DoReloadLanguageServers(); },
        ID_SETTINGS_LSP_RELOAD);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            UiEditorPreferences next_ui = m_ui_prefs;
            next_ui.m_show_line_numbers = evt.IsChecked();
            ApplySettingsToWorkspace(m_settings_service.Current(), next_ui, false);
        },
        ID_SETTINGS_LINE_NUMBERS);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            UiEditorPreferences next_ui = m_ui_prefs;
            next_ui.m_highlight_active_line = evt.IsChecked();
            ApplySettingsToWorkspace(m_settings_service.Current(), next_ui, false);
        },
        ID_SETTINGS_ACTIVE_LINE);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoAdjustFontSize(+1); }, ID_SETTINGS_FONT_INC);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoAdjustFontSize(-1); }, ID_SETTINGS_FONT_DEC);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            auto next = m_settings_service.Current();
            next.m_font_size = 15U;
            ApplySettingsToWorkspace(next, m_ui_prefs, true);
        },
        ID_SETTINGS_FONT_RESET);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            m_font_bold = evt.IsChecked();
            const auto cfg = BuildCanvasConfig();
            for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
                if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(i)); c != nullptr) {
                    c->ApplyConfig(cfg);
                }
            }
        },
        ID_SETTINGS_FONT_BOLD);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &evt) {
            m_font_italic = evt.IsChecked();
            const auto cfg = BuildCanvasConfig();
            for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
                if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(i)); c != nullptr) {
                    c->ApplyConfig(cfg);
                }
            }
        },
        ID_SETTINGS_FONT_ITALIC);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            auto next = m_settings_service.Current();
            next.m_tab_width = 2U;
            ApplySettingsToWorkspace(next, m_ui_prefs, true);
        },
        ID_SETTINGS_TAB_2);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            auto next = m_settings_service.Current();
            next.m_tab_width = 4U;
            ApplySettingsToWorkspace(next, m_ui_prefs, true);
        },
        ID_SETTINGS_TAB_4);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            auto next = m_settings_service.Current();
            next.m_tab_width = 8U;
            ApplySettingsToWorkspace(next, m_ui_prefs, true);
        },
        ID_SETTINGS_TAB_8);

    // Terminal bindings
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoToggleTerminal(); }, ID_TERM_TOGGLE);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoRestartTerminal(); }, ID_TERM_NEW);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            auto &pane = m_aui_manager.GetPane("terminal");
            if (pane.IsOk() && m_terminal != nullptr) {
                if (!pane.IsShown()) {
                    pane.Show(true);
                    m_aui_manager.Update();
                    m_terminal->EnsureStarted(m_sidebar->WorkspaceRoot());
                }
                m_terminal->ToggleSplit();
            }
        },
        ID_TERM_SPLIT);
    Bind(
        wxEVT_MENU,
        [this](wxCommandEvent &) {
            if (m_terminal != nullptr) {
                m_terminal->ClearTerminal();
            }
        },
        ID_TERM_CLEAR);

    // Run bindings
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoRunTaskPicker(); }, ID_RUN_TASK_PICKER);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoToggleDebugPanel(); }, ID_RUN_DEBUG_PANEL);

    // Help bindings
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoShowShortcuts(); }, ID_HELP_SHORTCUTS);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoShowAbout(); }, ID_HELP_ABOUT);
    Bind(wxEVT_MENU, [this](wxCommandEvent &) { DoShowLicense(); }, ID_HELP_LICENSE);
}

wxWindow *MainFrame::PageContent(std::size_t page_index) const {
    if (m_notebook == nullptr || page_index >= m_notebook->GetPageCount()) {
        return nullptr;
    }
    wxWindow *page = m_notebook->GetPage(page_index);
    if (auto *host = dynamic_cast<TabPageHost *>(page); host != nullptr) {
        return host->Content();
    }
    return page;
}

int MainFrame::FindPageForContent(const wxWindow *content) const {
    if (m_notebook == nullptr || content == nullptr) {
        return wxNOT_FOUND;
    }
    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        if (PageContent(i) == content) {
            return static_cast<int>(i);
        }
    }
    return wxNOT_FOUND;
}

BreadcrumbsBar *MainFrame::ActiveBreadcrumbs() const {
    if (m_notebook != nullptr && m_notebook->GetPageCount() > 0U) {
        if (auto *host = dynamic_cast<TabPageHost *>(m_notebook->GetCurrentPage());
            host != nullptr && host->Breadcrumbs() != nullptr) {
            return host->Breadcrumbs();
        }
    }
    return m_breadcrumbs;
}

EditorCanvas *MainFrame::ActiveCanvas() const {
    if (m_notebook == nullptr || m_notebook->GetPageCount() == 0U) {
        return nullptr;
    }
    const int sel = m_notebook->GetSelection();
    if (sel == wxNOT_FOUND) {
        return nullptr;
    }
    return dynamic_cast<EditorCanvas *>(PageContent(static_cast<std::size_t>(sel)));
}

void MainFrame::RefreshGitBranch() {
    m_git_branch.clear();
    m_git_status = {};
    if (m_sidebar == nullptr || m_sidebar->WorkspaceRoot().empty()) {
        return;
    }
    const auto ws_root = m_sidebar->WorkspaceRoot();
    if (auto branch = uyawa::services::read_git_branch_name(ws_root); branch) {
        m_git_branch = *branch;
    }
    if (!uyawa::services::find_git_repo_root(ws_root).has_value()) {
        return;
    }
    // Query full porcelain status asynchronously so UI responsiveness stays instant.
    auto alive = m_alive;
    std::thread([this, alive, ws_root]() {
        auto st = uyawa::services::read_git_repo_status(ws_root);
        if (!alive->load()) {
            return;
        }
        CallAfter([this, alive, ws_root, st = std::move(st)]() {
            if (!alive->load() || m_sidebar == nullptr || m_sidebar->WorkspaceRoot() != ws_root) {
                return;
            }
            m_git_status = st;
            if (!st.m_branch.empty()) {
                m_git_branch = st.m_branch;
            }
            if (auto *c = ActiveCanvas(); c != nullptr) {
                UpdateStatusForCanvas(c);
            } else {
                SyncEmptyState();
            }
        });
    }).detach();
}

std::string MainFrame::DisplayLanguageForCanvas(const EditorCanvas *canvas) const {
    if (canvas == nullptr) {
        return "Plain Text";
    }
    std::filesystem::path probe;
    if (canvas->FilePath().has_value()) {
        probe = *canvas->FilePath();
    } else if (const int sel = m_notebook->GetSelection(); sel != wxNOT_FOUND) {
        probe = std::filesystem::path(
            m_notebook->GetPageText(static_cast<std::size_t>(sel)).utf8_string());
    }

    if (!probe.empty()) {
        const std::string stem = resolve_pl_icon_name(probe);
        if (stem == "cpp") {
            return "C++";
        }
        if (stem == "hpp") {
            return "C++ Header";
        }
        if (stem == "c") {
            return "C";
        }
        if (stem == "h") {
            return "C Header";
        }
        if (stem == "python") {
            return "Python";
        }
        if (stem == "django") {
            return "Django";
        }
        if (stem == "javascript") {
            return "JavaScript";
        }
        if (stem == "typescript") {
            return "TypeScript";
        }
        if (stem == "react") {
            return "React";
        }
        if (stem == "vue") {
            return "Vue";
        }
        if (stem == "angular") {
            return "Angular";
        }
        if (stem == "nodejs") {
            return "Node.js";
        }
        if (stem == "rust") {
            return "Rust";
        }
        if (stem == "go") {
            return "Go";
        }
        if (stem == "java") {
            return "Java";
        }
        if (stem == "html") {
            return "HTML";
        }
        if (stem == "css") {
            return "CSS";
        }
        if (stem == "json") {
            return "JSON";
        }
        if (stem == "xml") {
            return "XML";
        }
        if (stem == "yaml") {
            return "YAML";
        }
        if (stem == "cmake") {
            return "CMake";
        }
        if (stem == "ninja") {
            return "Ninja";
        }
        if (stem == "git") {
            return "Git";
        }
        if (stem == "clang") {
            return "Clang Config";
        }
        if (stem == "license") {
            return "License";
        }
        if (stem == "shell") {
            return "Shell";
        }
        if (stem == "batch") {
            return "Batch";
        }
        if (stem == "desktop") {
            return "Desktop Entry";
        }
        if (stem == "markdown") {
            return "Markdown";
        }
        if (stem == "shader") {
            return "Shader";
        }
        if (stem == "sql") {
            return "SQL";
        }
    }
    return std::string(uyawa::syntax::language_name(canvas->Language()));
}

void MainFrame::UpdateStatusForCanvas(EditorCanvas *canvas) {
    if (canvas == nullptr || m_status_bar == nullptr) {
        return;
    }
    const auto &buf = canvas->Bus().Buffer();
    const auto &sels = canvas->Bus().Selections();
    const auto &settings = m_settings_service.Current();

    StatusSnapshot snap;
    snap.m_has_active_file = true;
    snap.m_renderer_badge = std::string(canvas->RendererBadge());
    if (const auto pt = buf.ByteToPoint(sels.Primary().m_head); pt) {
        snap.m_line = pt->m_row + 1U;
        snap.m_column = pt->m_column + 1U;
    }
    snap.m_cursor_count = sels.Count();
    snap.m_selected_bytes = sels.Primary().Range().Length();
    snap.m_total_lines = buf.LineCount();
    snap.m_byte_length = buf.ByteLength();
    snap.m_error_count = canvas->ErrorCount();
    snap.m_warning_count = canvas->WarningCount();
    snap.m_info_count = canvas->InfoCount();
    snap.m_tab_width = settings.m_tab_width;
    snap.m_insert_spaces = settings.m_insert_spaces;
    snap.m_is_dirty = canvas->Bus().IsDirty();
    snap.m_language = DisplayLanguageForCanvas(canvas);
    snap.m_lsp_active = false;
    if (canvas->FilePath().has_value()) {
        if (const auto key = m_lsp_manager.ServerKeyForFile(*canvas->FilePath()); key.has_value()) {
            const auto active_servers = m_lsp_manager.ActiveServerNames();
            snap.m_lsp_active = std::find(active_servers.begin(), active_servers.end(), *key) !=
                                active_servers.end();
        }
    }
    if (canvas->FilePath().has_value()) {
        const auto ws = m_sidebar != nullptr ? m_sidebar->WorkspaceRoot() : std::filesystem::path{};
        if (!m_git_branch.empty() && !ws.empty() &&
            canvas->FilePath()->string().starts_with(ws.string())) {
            snap.m_git_branch = m_git_branch;
            if (m_git_status.m_is_repo) {
                snap.m_git_status_known = true;
                snap.m_git_added = m_git_status.m_added;
                snap.m_git_modified = m_git_status.m_modified;
                snap.m_git_deleted = m_git_status.m_deleted;
                snap.m_git_ahead = m_git_status.m_ahead;
                snap.m_git_behind = m_git_status.m_behind;
            }
        } else {
            static std::unordered_map<std::string, std::string> s_branch_cache;
            const std::string dir_key = canvas->FilePath()->parent_path().string();
            if (const auto it = s_branch_cache.find(dir_key); it != s_branch_cache.end()) {
                snap.m_git_branch = it->second.empty() ? m_git_branch : it->second;
            } else {
                const auto branch =
                    uyawa::services::read_git_branch_name(canvas->FilePath()->parent_path());
                s_branch_cache.emplace(dir_key, branch.value_or(std::string{}));
                snap.m_git_branch = branch.has_value() ? *branch : m_git_branch;
            }
        }
    } else {
        snap.m_git_branch = m_git_branch;
        if (m_git_status.m_is_repo) {
            snap.m_git_status_known = true;
            snap.m_git_added = m_git_status.m_added;
            snap.m_git_modified = m_git_status.m_modified;
            snap.m_git_deleted = m_git_status.m_deleted;
            snap.m_git_ahead = m_git_status.m_ahead;
            snap.m_git_behind = m_git_status.m_behind;
        }
    }

    switch (buf.Encoding()) {
        case uyawa::core::TextEncoding::UTF8:
            snap.m_encoding = "UTF-8";
            break;
        case uyawa::core::TextEncoding::UTF8_BOM:
            snap.m_encoding = "UTF-8 BOM";
            break;
        case uyawa::core::TextEncoding::UTF16_LE:
            snap.m_encoding = "UTF-16 LE";
            break;
        case uyawa::core::TextEncoding::UTF16_BE:
            snap.m_encoding = "UTF-16 BE";
            break;
        case uyawa::core::TextEncoding::LATIN1:
            snap.m_encoding = "Latin-1";
            break;
    }

    switch (buf.LineEndingStyle()) {
        case uyawa::core::LineEnding::LF:
            snap.m_eol = "LF";
            break;
        case uyawa::core::LineEnding::CRLF:
            snap.m_eol = "CRLF";
            break;
    }

    snap.m_vim_mode_badge = std::string(canvas->VimModeBadge());
    m_status_bar->UpdateStatus(std::move(snap));
    SyncTabCaption(canvas);
    RefreshTagbarForCanvas(canvas);
    if (auto *bc = ActiveBreadcrumbs(); bc != nullptr) {
        const std::filesystem::path ws =
            m_sidebar != nullptr ? m_sidebar->WorkspaceRoot() : std::filesystem::path{};
        if (canvas->FilePath().has_value()) {
            bc->SetActivePath(ws, *canvas->FilePath());
        } else {
            const int idx = FindPageForContent(canvas);
            const std::string cap =
                idx != wxNOT_FOUND
                    ? m_notebook->GetPageText(static_cast<std::size_t>(idx)).utf8_string()
                    : "Untitled";
            bc->SetActivePath(ws, {}, cap);
        }
    }
}

void MainFrame::SyncTabCaption(EditorCanvas *canvas) {
    if (canvas == nullptr || m_notebook == nullptr) {
        return;
    }
    const int idx = FindPageForContent(canvas);
    if (idx == wxNOT_FOUND) {
        return;
    }
    std::string base = canvas->FilePath().has_value()
                           ? canvas->FilePath()->filename().string()
                           : m_notebook->GetPageText(static_cast<std::size_t>(idx)).utf8_string();
    constexpr std::string_view kDirtySuffix = " ●";
    if (base.ends_with(kDirtySuffix)) {
        base.resize(base.size() - kDirtySuffix.size());
    }
    const std::string desired = canvas->Bus().IsDirty() ? (base + " ●") : base;
    const wxString desired_ws = wxString::FromUTF8(desired);
    if (m_notebook->GetPageText(static_cast<std::size_t>(idx)) != desired_ws) {
        m_notebook->SetPageText(static_cast<std::size_t>(idx), desired_ws);
    }
}

bool MainFrame::ConfirmCloseTab(std::size_t page_index) {
    if (m_notebook == nullptr || page_index >= m_notebook->GetPageCount()) {
        return true;
    }
    auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(page_index));
    if (canvas == nullptr || !canvas->Bus().IsDirty()) {
        return true;
    }
    const std::string name = canvas->FilePath().has_value()
                                 ? canvas->FilePath()->filename().string()
                                 : m_notebook->GetPageText(page_index).utf8_string();
    const auto res = show_mdl_tri_confirm_dialog(this, m_theme_registry, "Unsaved Changes",
                                                 "Save changes to \"" + name + "\" before closing?",
                                                 "Save", "Don't Save", "Cancel");
    if (res == MdlConfirmResult::CANCEL) {
        return false;
    }
    if (res == MdlConfirmResult::CONFIRM) {
        m_notebook->SetSelection(page_index);
        DoSaveActiveTab();
        if (canvas->Bus().IsDirty()) {
            return false;  // User cancelled Save As
        }
    }
    return true;
}

void MainFrame::HandleExplorerPathRenamed(const std::filesystem::path &old_path,
                                          const std::filesystem::path &new_path) {
    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(i));
            canvas != nullptr && canvas->FilePath().has_value() &&
            *canvas->FilePath() == old_path) {
            canvas->SetFilePath(new_path);
            canvas->SetLanguage(uyawa::syntax::detect_language_from_path(new_path.string()));
            SyncTabCaption(canvas);
            const auto icon = load_pl_icon_for_path(
                new_path, m_theme_registry.Active().m_ui.m_text_muted, wxSize(16, 16));
            m_notebook->SetPageBitmap(i, icon);
            UpdateStatusForCanvas(canvas);
        }
    }
}

void MainFrame::HandleExplorerPathDeleted(const std::filesystem::path &deleted_path) {
    for (int i = static_cast<int>(m_notebook->GetPageCount()) - 1; i >= 0; --i) {
        if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(static_cast<std::size_t>(i)));
            canvas != nullptr && canvas->FilePath().has_value() &&
            *canvas->FilePath() == deleted_path) {
            m_notebook->DeletePage(static_cast<std::size_t>(i));
        }
    }
}

void MainFrame::OpenNewEditorTab(const std::string &caption, uyawa::core::TextBuffer buffer,
                                 std::optional<std::filesystem::path> file_path) {
    auto *host = new TabPageHost(m_notebook, m_theme_registry);
    auto *host_bc = new BreadcrumbsBar(host, m_theme_registry, [this](const std::string &path_str) {
        if (wxTheClipboard->Open()) {
            wxTheClipboard->SetData(new wxTextDataObject(wxString::FromUTF8(path_str)));
            wxTheClipboard->Close();
            ShowToast("Copied path");
        }
    });
    host_bc->SetUiScale(m_ui_scale);
    auto *canvas = new EditorCanvas(
        host, m_theme_registry, std::move(buffer),
        [this](std::uint32_t /*line*/, std::uint32_t /*col*/, std::size_t /*cursor_count*/) {
            UpdateStatusForCanvas(ActiveCanvas());
        },
        m_force_software);
    host->Attach(host_bc, canvas);

    canvas->ApplyConfig(BuildCanvasConfig());
    const std::filesystem::path icon_path =
        file_path.has_value() ? *file_path : std::filesystem::path(caption);
    if (file_path.has_value()) {
        canvas->SetFilePath(*file_path);
        canvas->SetLanguage(uyawa::syntax::detect_language_from_path(file_path->string()));
        canvas->SetDiffBaseText(canvas->Bus().Buffer().FullText(), false);
        // Load Git HEAD baseline asynchronously so clicking files in the sidebar is instant.
        const std::filesystem::path target_path = *file_path;
        auto alive = m_alive;
        std::thread([this, alive, canvas, target_path]() {
            if (auto head_text = uyawa::services::read_git_head_file_content(target_path);
                head_text.has_value() && alive->load()) {
                CallAfter([this, alive, canvas, target_path, text = std::move(*head_text)]() {
                    if (!alive->load()) {
                        return;
                    }
                    if (FindPageForContent(canvas) != wxNOT_FOUND &&
                        canvas->FilePath().has_value() && *canvas->FilePath() == target_path) {
                        canvas->SetDiffBaseText(text, true);
                    }
                });
            }
        }).detach();
        constexpr std::size_t kMaxLspFileBytes = 4ULL * 1024ULL * 1024ULL;
        if (canvas->Bus().Buffer().ByteLength() <= kMaxLspFileBytes) {
            m_lsp_manager.NotifyOpen(
                *file_path, static_cast<std::int64_t>(canvas->Bus().Buffer().Version() + 1U),
                canvas->Bus().Buffer().FullText());
            CheckMissingLspForFile(*file_path);
        }
    } else {
        canvas->SetLanguage(uyawa::syntax::detect_language_from_path(caption));
        canvas->SetDiffBaseText(canvas->Bus().Buffer().FullText(), false);
    }
    canvas->SetBufferChangedCallback([this, canvas](std::uint64_t version) {
        constexpr std::size_t kMaxLspFileBytes = 4ULL * 1024ULL * 1024ULL;
        if (canvas->FilePath().has_value() &&
            canvas->Bus().Buffer().ByteLength() <= kMaxLspFileBytes) {
            m_lsp_manager.NotifyChange(*canvas->FilePath(), static_cast<std::int64_t>(version + 1U),
                                       canvas->Bus().Buffer().FullText());
        }
        SyncLiveMarkdownPreviews(canvas);
    });

    const auto tab_icon = load_pl_icon_for_path(
        icon_path, m_theme_registry.Active().m_ui.m_text_muted, wxSize(16, 16));
    m_notebook->AddPage(host, wxString::FromUTF8(caption), true, tab_icon);
    SyncEmptyState();
    UpdateStatusForCanvas(canvas);
    canvas->SetFocus();
}

void MainFrame::OpenFileFromDisk(const std::filesystem::path &path) {
    std::error_code ec;
    const auto canonical = std::filesystem::weakly_canonical(path, ec);
    const auto &target = ec ? path : canonical;

    // Focus existing tab if this file is already open.
    for (std::size_t i = 0; i < m_notebook->GetPageCount(); ++i) {
        if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(i));
            canvas != nullptr && canvas->FilePath().has_value() && *canvas->FilePath() == target) {
            m_notebook->SetSelection(i);
            canvas->SetFocus();
            UpdateStatusForCanvas(canvas);
            return;
        }
        if (auto *img = dynamic_cast<ImageCanvas *>(m_notebook->GetPage(i));
            img != nullptr && img->FilePath() == target) {
            m_notebook->SetSelection(i);
            img->SetFocus();
            return;
        }
    }

    // Baked-in native Photo & SVG Image Viewer (Stage 1.2).
    if (is_supported_image_file(target)) {
        auto *img_view = new ImageCanvas(m_notebook, m_theme_registry, target);
        const auto tab_icon = load_pl_icon_for_path(
            target, m_theme_registry.Active().m_ui.m_text_muted, wxSize(16, 16));
        m_notebook->AddPage(img_view, wxString::FromUTF8(target.filename().string()), true,
                            tab_icon);
        SyncEmptyState();
        RecordRecentFile(target);
        img_view->SetFocus();
        return;
    }

    auto loaded = uyawa::core::TextBuffer::FromFile(target);
    if (!loaded) {
        show_mdl_message_dialog(this, m_theme_registry, "Open File", "Could not open file.",
                                target.string(), true);
        return;
    }

    OpenNewEditorTab(target.filename().string(), std::move(*loaded), target);
    RecordRecentFile(target);
}

void MainFrame::OpenWorkspaceFolder(const std::filesystem::path &folder_path) {
    std::error_code ec;
    const auto canonical = std::filesystem::weakly_canonical(folder_path, ec);
    const auto &dir = ec ? folder_path : canonical;
    if (!std::filesystem::is_directory(dir, ec) || ec) {
        return;
    }

    // Close open tabs from any previous folder so breadcrumbs never display stale files.
    for (int i = static_cast<int>(m_notebook->GetPageCount()) - 1; i >= 0; --i) {
        if (!ConfirmCloseTab(static_cast<std::size_t>(i))) {
            return;
        }
        if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(static_cast<std::size_t>(i)));
            c != nullptr && c->FilePath().has_value()) {
            m_lsp_manager.NotifyClose(*c->FilePath());
        }
        m_notebook->DeletePage(static_cast<std::size_t>(i));
    }

    m_has_workspace = true;
    m_sidebar->SetWorkspaceRoot(dir);
    m_sidebar->SetSidebarState(SidebarState::EXPANDED);
    if (auto &sb_pane = m_aui_manager.GetPane("sidebar"); sb_pane.IsOk()) {
        sb_pane.Show(true);
    }
    if (auto &bc_pane = m_aui_manager.GetPane("breadcrumbs"); bc_pane.IsOk()) {
        bc_pane.Show(true);
    }
    if (m_breadcrumbs != nullptr) {
        const std::string name =
            dir.filename().string().empty() ? dir.string() : dir.filename().string();
        m_breadcrumbs->SetActivePath(dir, {}, name);
    }
    if (m_search_panel != nullptr) {
        m_search_panel->SetWorkspaceRoot(dir);
    }
    if (m_debug_panel != nullptr) {
        m_debug_panel->SetWorkspaceRoot(dir);
    }
    if (m_terminal != nullptr) {
        m_terminal->SyncWorkspaceDir(dir);
    }
    m_workspace_indexer.StartScan(dir);
    m_lsp_manager.SetWorkspaceRoot(dir);
    m_warned_missing_lsps.clear();
    RefreshGitBranch();
    RecordRecentFolder(dir);
    SyncEmptyState();
    m_aui_manager.Update();
    ShowToast("Opened " +
              (dir.filename().string().empty() ? dir.string() : dir.filename().string()));
}

void MainFrame::DoNewProjectDialog() {
    wxDirDialog dir_dlg(this, "Choose Parent Folder for New Project",
                        wxString::FromUTF8(m_sidebar->WorkspaceRoot().string()),
                        wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dir_dlg.ShowModal() != wxID_OK) {
        return;
    }
    const auto proj_name = show_mdl_prompt_dialog(this, m_theme_registry, "New Project",
                                                  "Project folder name:", "my_project", "Create");
    if (!proj_name || proj_name->empty()) {
        return;
    }
    std::error_code ec;
    const std::filesystem::path proj_dir =
        std::filesystem::path(dir_dlg.GetPath().utf8_string()) / *proj_name;
    std::filesystem::create_directories(proj_dir, ec);
    if (ec) {
        show_mdl_message_dialog(this, m_theme_registry, "New Project",
                                "Could not create project folder.", proj_dir.string(), true);
        return;
    }
    const auto readme = proj_dir / "README.md";
    if (!std::filesystem::exists(readme, ec)) {
        std::ofstream ofs(readme);
        ofs << "# " << *proj_name << "\n\nCreated with Uyawa.\n";
    }
    OpenWorkspaceFolder(proj_dir);
    OpenFileFromDisk(readme);
}

void MainFrame::DoOpenFileDialog() {
    wxFileDialog dlg(this, "Open File", wxString::FromUTF8(m_sidebar->WorkspaceRoot().string()), "",
                     "All files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK) {
        OpenFileFromDisk(std::filesystem::path(dlg.GetPath().utf8_string()));
    }
}

void MainFrame::DoOpenFolderDialog() {
    wxDirDialog dlg(this, "Open Workspace Folder",
                    wxString::FromUTF8(m_sidebar->WorkspaceRoot().string()),
                    wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK) {
        OpenWorkspaceFolder(std::filesystem::path(dlg.GetPath().utf8_string()));
    }
}

void MainFrame::DoQuickOpenDialog() {
    const auto &ui = m_theme_registry.Active().m_ui;
    const wxSize vp = GetClientSize();
    const int dlg_w = std::clamp(static_cast<int>(static_cast<float>(vp.GetWidth()) * 0.38F),
                                 FromDIP(320), FromDIP(540));
    const int dlg_h = std::clamp(static_cast<int>(static_cast<float>(vp.GetHeight()) * 0.42F),
                                 FromDIP(220), FromDIP(360));
    const wxPoint origin =
        ClientToScreen(wxPoint(std::max(0, (vp.GetWidth() - dlg_w) / 2), FromDIP(42)));
    wxDialog dlg(this, wxID_ANY, "Quick Open", origin, wxSize(dlg_w, dlg_h),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));
    const wxFont compact_font(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS));
    if (compact_font.IsOk()) {
        dlg.SetFont(compact_font);
    }

    auto *sizer = new wxBoxSizer(wxVERTICAL);

    auto *input =
        new wxTextCtrl(&dlg, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    input->SetHint("Search files in workspace...");
    input->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    input->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    sizer->Add(input, 0, wxEXPAND | wxALL, dlg.FromDIP(6));

    auto *results = new wxListBox(&dlg, wxID_ANY);
    results->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    results->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    sizer->Add(results, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(6));

    std::vector<std::string> current_hits;
    auto populate = [&](std::string_view query) {
        current_hits.clear();
        results->Clear();
        const auto matches = m_workspace_indexer.FuzzyQuery(query, 40U);
        for (const auto &hit : matches) {
            current_hits.push_back(hit.m_relative_path);
            results->Append(wxString::FromUTF8(hit.m_relative_path));
        }
        if (results->GetCount() > 0U) {
            results->SetSelection(0);
        }
    };

    populate("");

    input->Bind(wxEVT_TEXT, [&](wxCommandEvent &) { populate(input->GetValue().utf8_string()); });

    std::string chosen_rel;
    auto accept_selection = [&]() {
        const int sel = results->GetSelection();
        if (sel != wxNOT_FOUND && static_cast<std::size_t>(sel) < current_hits.size()) {
            chosen_rel = current_hits[static_cast<std::size_t>(sel)];
            dlg.EndModal(wxID_OK);
        }
    };

    input->Bind(wxEVT_TEXT_ENTER, [&](wxCommandEvent &) { accept_selection(); });
    results->Bind(wxEVT_LISTBOX_DCLICK, [&](wxCommandEvent &) { accept_selection(); });
    input->Bind(wxEVT_KEY_DOWN, [&](wxKeyEvent &evt) {
        const int key = evt.GetKeyCode();
        if (key == WXK_DOWN && results->GetCount() > 0U) {
            const int next =
                std::min(static_cast<int>(results->GetCount()) - 1, results->GetSelection() + 1);
            results->SetSelection(next);
            return;
        }
        if (key == WXK_UP && results->GetCount() > 0U) {
            const int prev = std::max(0, results->GetSelection() - 1);
            results->SetSelection(prev);
            return;
        }
        if (key == WXK_ESCAPE) {
            dlg.EndModal(wxID_CANCEL);
            return;
        }
        evt.Skip();
    });

    dlg.SetSizer(sizer);
    input->SetFocus();

    if (dlg.ShowModal() == wxID_OK && !chosen_rel.empty()) {
        OpenFileFromDisk(m_sidebar->WorkspaceRoot() / std::filesystem::path(chosen_rel));
    }
}

void MainFrame::DoSaveActiveTab() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    if (!canvas->FilePath().has_value()) {
        DoSaveAsActiveTab();
        return;
    }
    if (auto res = canvas->SaveToDisk(*canvas->FilePath()); !res) {
        show_mdl_message_dialog(this, m_theme_registry, "Save File", "Failed to save file.",
                                canvas->FilePath()->string(), true);
        return;
    }
    m_lsp_manager.NotifySave(*canvas->FilePath());
    SyncLiveMarkdownPreviews(canvas);
    RefreshGitBranch();
    UpdateStatusForCanvas(canvas);
    ShowToast("Saved " + canvas->FilePath()->filename().string());
}

void MainFrame::DoSaveAsActiveTab() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    const std::string default_dir = canvas->FilePath().has_value()
                                        ? canvas->FilePath()->parent_path().string()
                                        : m_sidebar->WorkspaceRoot().string();
    const std::string default_name =
        canvas->FilePath().has_value() ? canvas->FilePath()->filename().string() : "untitled.txt";

    wxFileDialog dlg(this, "Save File As", wxString::FromUTF8(default_dir),
                     wxString::FromUTF8(default_name), "All files (*.*)|*.*",
                     wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }

    const std::filesystem::path dest(dlg.GetPath().utf8_string());
    if (auto res = canvas->SaveToDisk(dest); !res) {
        show_mdl_message_dialog(this, m_theme_registry, "Save File As", "Failed to save file.",
                                dest.string(), true);
        return;
    }

    const int page_idx = m_notebook->GetSelection();
    if (page_idx != wxNOT_FOUND) {
        m_notebook->SetPageText(static_cast<std::size_t>(page_idx),
                                wxString::FromUTF8(dest.filename().string()));
        const auto tab_icon = load_pl_icon_for_path(
            dest, m_theme_registry.Active().m_ui.m_text_muted, wxSize(16, 16));
        m_notebook->SetPageBitmap(static_cast<std::size_t>(page_idx), tab_icon);
    }
    canvas->SetLanguage(uyawa::syntax::detect_language_from_path(dest.string()));
    m_sidebar->RefreshTree();
    UpdateStatusForCanvas(canvas);
}

void MainFrame::DoCloseActiveTab() {
    if (m_notebook->GetPageCount() == 0U) {
        return;
    }
    const int sel = m_notebook->GetSelection();
    if (sel != wxNOT_FOUND && ConfirmCloseTab(static_cast<std::size_t>(sel))) {
        m_notebook->DeletePage(static_cast<std::size_t>(sel));
    }
}

void MainFrame::DoOpenFindBar(FindBarMode mode) {
    std::string seed;
    if (auto *canvas = ActiveCanvas(); canvas != nullptr) {
        const std::string sel = canvas->Bus().ExtractSelectedText();
        if (!sel.empty() && sel.find('\n') == std::string::npos && sel.size() <= 128U) {
            seed = sel;
        }
    }

    auto &pane = m_aui_manager.GetPane("find_bar");
    pane.Show(true);
    m_find_bar->OpenWithMode(mode, seed);
    const wxSize best = m_find_bar->GetBestSize();
    pane.BestSize(-1, best.GetHeight()).MinSize(-1, best.GetHeight());
    m_aui_manager.Update();
}

void MainFrame::DoCloseFindBar() {
    auto &pane = m_aui_manager.GetPane("find_bar");
    pane.Show(false);
    m_aui_manager.Update();
    if (auto *canvas = ActiveCanvas(); canvas != nullptr) {
        canvas->ClearSearchMatches();
        canvas->SetFocus();
    }
}

void MainFrame::DoToggleWorkspaceSearch() {
    auto &pane = m_aui_manager.GetPane("search_panel");
    if (!pane.IsOk() || m_search_panel == nullptr) {
        return;
    }
    const bool show = !pane.IsShown();
    pane.Show(show);
    m_aui_manager.Update();
    if (show) {
        std::string seed;
        if (auto *canvas = ActiveCanvas(); canvas != nullptr) {
            const std::string sel = canvas->Bus().ExtractSelectedText();
            if (!sel.empty() && sel.find('\n') == std::string::npos && sel.size() <= 96U) {
                seed = sel;
            }
        }
        m_search_panel->SetWorkspaceRoot(m_sidebar->WorkspaceRoot());
        m_search_panel->FocusSearchInput(seed);
    } else if (auto *canvas = ActiveCanvas(); canvas != nullptr) {
        canvas->SetFocus();
    }
}

void MainFrame::DoGoToLineDialog() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    const auto total = canvas->Bus().Buffer().LineCount();
    const auto input =
        show_mdl_prompt_dialog(this, m_theme_registry, "Go to Line",
                               "Line[:column] (1 – " + std::to_string(total) + "):", "", "Go");
    if (!input || input->empty()) {
        return;
    }
    const std::string &raw = *input;
    std::uint32_t line = 1U;
    std::uint32_t col = 1U;
    try {
        const auto colon = raw.find(':');
        if (colon == std::string::npos) {
            line = static_cast<std::uint32_t>(std::stoul(raw));
        } else {
            line = static_cast<std::uint32_t>(std::stoul(raw.substr(0U, colon)));
            if (colon + 1U < raw.size()) {
                col = static_cast<std::uint32_t>(std::stoul(raw.substr(colon + 1U)));
            }
        }
        canvas->GoToLineColumn(line, col);
        canvas->SetFocus();
    } catch (...) {
        // Ignore invalid numeric input gracefully.
    }
}

void MainFrame::DoCommandPaletteDialog() {
    struct PaletteEntry {
        std::string m_label;
        std::function<void()> m_action;
    };

    std::vector<PaletteEntry> all_cmds = {
        {"File: New Tab (Ctrl+N)", [this]() { HandleSidebarAction(SidebarAction::NEW_TAB); }},
        {"File: Open File... (Ctrl+O)", [this]() { DoOpenFileDialog(); }},
        {"File: Open Folder... (Ctrl+Shift+O)", [this]() { DoOpenFolderDialog(); }},
        {"File: Quick Open... (Ctrl+P)", [this]() { DoQuickOpenDialog(); }},
        {"File: Save (Ctrl+S)", [this]() { DoSaveActiveTab(); }},
        {"File: Save As... (Ctrl+Shift+S)", [this]() { DoSaveAsActiveTab(); }},
        {"File: Close Tab (Ctrl+W)", [this]() { DoCloseActiveTab(); }},
        {"Edit: Find... (Ctrl+F)", [this]() { DoOpenFindBar(FindBarMode::FIND_ONLY); }},
        {"Edit: Find in Workspace... (Ctrl+Shift+F)", [this]() { DoToggleWorkspaceSearch(); }},
        {"Edit: Replace... (Ctrl+H)", [this]() { DoOpenFindBar(FindBarMode::FIND_AND_REPLACE); }},
        {"Edit: Go to Line... (Ctrl+G)", [this]() { DoGoToLineDialog(); }},
        {"Edit: Toggle Line Comment (Ctrl+/)",
         [this]() {
             if (auto *c = ActiveCanvas(); c != nullptr) {
                 c->ToggleLineComment();
             }
         }},
        {"Edit: Duplicate Line (Shift+Alt+D)",
         [this]() {
             if (auto *c = ActiveCanvas(); c != nullptr) {
                 c->DuplicateLine();
             }
         }},
        {"View: Toggle Sidebar (Ctrl+B)", [this]() { CycleSidebarState(); }},
        {"View: Toggle Tagbar Outline (Alt+O)", [this]() { DoToggleTagbar(); }},
        {"View: Toggle Terminal (Ctrl+`)", [this]() { DoToggleTerminal(); }},
        {"Run: Debug C++ / Rust... (F5)", [this]() { DoToggleDebugPanel(); }},
        {"View: Preview Markdown (Ctrl+Shift+M)", [this]() { DoPreviewMarkdown(); }},
        {"View: Show Split Diff (Ctrl+Shift+D)", [this]() { DoOpenSplitDiff(); }},
        {"LSP: Go to Definition (F12)", [this]() { DoLspGoToDefinition(); }},
        {"LSP: Show Hover Documentation (Ctrl+K)", [this]() { DoLspHoverInfo(); }},
        {"LSP: Trigger Autocomplete (Ctrl+Space)", [this]() { DoLspCompletion(); }},
        {"Session: Save Current Workspace Session", [this]() { SaveCurrentSession(); }},
        {"View: Toggle Code Fold at Cursor (Ctrl+Shift+[)",
         [this]() {
             if (auto *c = ActiveCanvas(); c != nullptr) {
                 c->ToggleFoldAtCursor();
             }
         }},
        {"View: Fold All Regions",
         [this]() {
             if (auto *c = ActiveCanvas(); c != nullptr) {
                 c->FoldAll();
             }
         }},
        {"View: Unfold All Regions (Ctrl+Shift+])",
         [this]() {
             if (auto *c = ActiveCanvas(); c != nullptr) {
                 c->UnfoldAll();
             }
         }},
        {"View: Cycle Theme (F8)", [this]() { CycleThemeLive(); }},
        {"View: Select System Font...", [this]() { DoSelectSystemFont(); }},
        {"View: Reset Workspace Layout",
         [this]() { HandleSidebarAction(SidebarAction::RESET_LAYOUT); }},
        {"View: Toggle Fullscreen (F11)", [this]() { DoToggleFullscreen(); }},
        {"View: Maximize / Restore Window (Alt+F10)", [this]() { DoToggleMaximize(); }},
        {"View: Toggle Title Bar (Ctrl+Shift+F11)", [this]() { DoToggleTitleBar(); }},
        {"Terminal: Restart Shell", [this]() { DoRestartTerminal(); }},
        {"Terminal: Split / Unsplit Terminal (Ctrl+Shift+5)",
         [this]() {
             auto &pane = m_aui_manager.GetPane("terminal");
             if (pane.IsOk() && m_terminal != nullptr) {
                 if (!pane.IsShown()) {
                     pane.Show(true);
                     m_aui_manager.Update();
                     m_terminal->EnsureStarted(m_sidebar->WorkspaceRoot());
                 }
                 m_terminal->ToggleSplit();
             }
         }},
        {"Run: Run Build / Test Task... (Ctrl+Shift+B)", [this]() { DoRunTaskPicker(); }},
        {"Settings: Preferences... (Ctrl+,)", [this]() { DoOpenSettingsDialog(); }},
        {"Settings: Extensions & Plugins... (Ctrl+Shift+X)",
         [this]() { DoOpenExtensionsDialog(); }},
        {"LSP: Language Servers...", [this]() { DoLanguageServersDialog(); }},
        {"LSP: Reload / Refresh Language Servers", [this]() { DoReloadLanguageServers(); }},
        {"Help: Keyboard Shortcuts... (Ctrl+Shift+?)", [this]() { DoShowShortcuts(); }},
        {"Help: About Uyawa...", [this]() { DoShowAbout(); }},
        {"Help: Apache-2.0 License...", [this]() { DoShowLicense(); }},
    };

    // Include any commands dynamically registered by Stage 1.3 native plugins.
    for (const auto &pc : m_plugin_host.RegisteredCommands()) {
        const std::string cid = pc.m_command_id;
        all_cmds.push_back(PaletteEntry{
            "Plugin: " + cid,
            [this, cid]() {
                const std::size_t before = m_plugin_host.Logs().size();
                if (m_plugin_host.InvokeCommand(cid).has_value() &&
                    m_plugin_host.Logs().size() > before) {
                    ShowToast(m_plugin_host.Logs().back().m_message);
                }
            },
        });
    }

    std::vector<std::string> labels;
    labels.reserve(all_cmds.size());
    for (const auto &c : all_cmds) {
        labels.push_back(c.m_label);
    }

    const auto &ui = m_theme_registry.Active().m_ui;
    const wxSize vp = GetClientSize();
    const int dlg_w = std::clamp(static_cast<int>(static_cast<float>(vp.GetWidth()) * 0.40F),
                                 FromDIP(340), FromDIP(560));
    const int dlg_h = std::clamp(static_cast<int>(static_cast<float>(vp.GetHeight()) * 0.44F),
                                 FromDIP(240), FromDIP(380));
    const wxPoint origin =
        ClientToScreen(wxPoint(std::max(0, (vp.GetWidth() - dlg_w) / 2), FromDIP(42)));
    wxDialog dlg(this, wxID_ANY, "Command Palette", origin, wxSize(dlg_w, dlg_h),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *sizer = new wxBoxSizer(wxVERTICAL);
    auto *input =
        new wxTextCtrl(&dlg, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    input->SetHint("Type a command to execute...");
    input->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    input->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    sizer->Add(input, 0, wxEXPAND | wxALL, dlg.FromDIP(10));

    auto *results = new wxListBox(&dlg, wxID_ANY);
    results->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    results->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    sizer->Add(results, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(10));

    std::vector<std::size_t> filtered_indices;
    auto populate = [&](std::string_view query) {
        filtered_indices.clear();
        results->Clear();
        if (query.empty()) {
            for (std::size_t i = 0U; i < all_cmds.size(); ++i) {
                filtered_indices.push_back(i);
                results->Append(wxString::FromUTF8(all_cmds[i].m_label));
            }
        } else {
            const auto hits = uyawa::core::fuzzy_rank(query, labels, 40U);
            for (const auto &h : hits) {
                filtered_indices.push_back(h.m_candidate_index);
                results->Append(wxString::FromUTF8(all_cmds[h.m_candidate_index].m_label));
            }
        }
        if (results->GetCount() > 0U) {
            results->SetSelection(0);
        }
    };
    populate("");

    std::size_t chosen_idx = std::string::npos;
    auto accept = [&]() {
        const int sel = results->GetSelection();
        if (sel != wxNOT_FOUND && static_cast<std::size_t>(sel) < filtered_indices.size()) {
            chosen_idx = filtered_indices[static_cast<std::size_t>(sel)];
            dlg.EndModal(wxID_OK);
        }
    };

    input->Bind(wxEVT_TEXT, [&](wxCommandEvent &) { populate(input->GetValue().utf8_string()); });
    input->Bind(wxEVT_TEXT_ENTER, [&](wxCommandEvent &) { accept(); });
    results->Bind(wxEVT_LISTBOX_DCLICK, [&](wxCommandEvent &) { accept(); });
    input->Bind(wxEVT_KEY_DOWN, [&](wxKeyEvent &evt) {
        const int key = evt.GetKeyCode();
        if (key == WXK_DOWN && results->GetCount() > 0U) {
            results->SetSelection(
                std::min(static_cast<int>(results->GetCount()) - 1, results->GetSelection() + 1));
            return;
        }
        if (key == WXK_UP && results->GetCount() > 0U) {
            results->SetSelection(std::max(0, results->GetSelection() - 1));
            return;
        }
        if (key == WXK_ESCAPE) {
            dlg.EndModal(wxID_CANCEL);
            return;
        }
        evt.Skip();
    });

    dlg.SetSizer(sizer);
    input->SetFocus();
    if (dlg.ShowModal() == wxID_OK && chosen_idx < all_cmds.size() &&
        all_cmds[chosen_idx].m_action) {
        all_cmds[chosen_idx].m_action();
    }
}

void MainFrame::DoRunFindQuery(const FindQuery &query) {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        m_find_bar->SetMatchStatus(0U, std::nullopt);
        return;
    }
    if (query.m_pattern.empty()) {
        canvas->ClearSearchMatches();
        m_find_bar->SetMatchStatus(0U, std::nullopt);
        return;
    }
    auto res =
        uyawa::services::search_buffer(canvas->Bus().Buffer(), query.m_pattern, query.m_options);
    if (!res) {
        canvas->ClearSearchMatches();
        m_find_bar->SetMatchStatus(0U, std::nullopt,
                                   res.error() == uyawa::services::SearchError::INVALID_REGEX);
        return;
    }
    const std::size_t count =
        canvas->SetSearchMatches(std::move(*res), SearchJumpPolicy::JUMP_TO_NEAREST);
    m_find_bar->SetMatchStatus(count, canvas->ActiveMatchIndex());
}

void MainFrame::DoFindNext() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    if (canvas->SearchMatchCount() == 0U && m_aui_manager.GetPane("find_bar").IsShown()) {
        DoRunFindQuery(m_find_bar->CurrentQuery());
        return;
    }
    const auto idx = canvas->FindNextMatch();
    m_find_bar->SetMatchStatus(canvas->SearchMatchCount(), idx);
}

void MainFrame::DoFindPrevious() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    const auto idx = canvas->FindPreviousMatch();
    m_find_bar->SetMatchStatus(canvas->SearchMatchCount(), idx);
}

void MainFrame::DoReplaceOne(const std::string &replacement) {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    if (canvas->ReplaceCurrentMatch(replacement)) {
        DoRunFindQuery(m_find_bar->CurrentQuery());
    }
}

void MainFrame::DoReplaceAll(const std::string &replacement) {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    if (canvas->ReplaceAllMatches(replacement) > 0U) {
        DoRunFindQuery(m_find_bar->CurrentQuery());
    }
}

void MainFrame::ApplySettingsToWorkspace(const uyawa::services::EditorSettings &settings,
                                         const UiEditorPreferences &ui_prefs, bool persist) {
    m_settings_service.Update(settings);
    m_ui_prefs = ui_prefs;

    if (m_theme_registry.ActiveFamilyId() != settings.m_theme_id ||
        m_theme_registry.ActivePolarity() != settings.m_polarity) {
        m_theme_registry.SetBuiltin(settings.m_theme_id, settings.m_polarity);
    }

    if (auto *mb = GetMenuBar(); mb != nullptr) {
        if (auto *item = mb->FindItem(ID_SETTINGS_LINE_NUMBERS); item != nullptr) {
            item->Check(m_ui_prefs.m_show_line_numbers);
        }
        if (auto *item = mb->FindItem(ID_SETTINGS_ACTIVE_LINE); item != nullptr) {
            item->Check(m_ui_prefs.m_highlight_active_line);
        }
    }

    const auto cfg = BuildCanvasConfig();
    if (m_sidebar != nullptr) {
        m_sidebar->SetFontPreferences(m_font_family, settings.m_font_size);
    }
    if (m_terminal != nullptr) {
        const auto term_px = static_cast<std::uint16_t>(std::clamp(
            std::lround(static_cast<float>(FromDIP(cfg.m_font_size)) * 0.82F * m_ui_scale), 10L,
            32L));
        m_terminal->ApplyFontConfig(m_font_path, term_px);
    }
    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(i)); canvas != nullptr) {
            canvas->ApplyConfig(cfg);
        }
    }

    if (persist && !m_settings_file.empty()) {
        (void)m_settings_service.SaveToFile(m_settings_file);
    }
    UpdateStatusForCanvas(ActiveCanvas());
}

void MainFrame::PositionThemePicker() {
    if (m_theme_picker == nullptr || !m_theme_picker->IsShown()) {
        return;
    }
    const wxSize client = GetClientSize();
    const wxSize pop_sz = m_theme_picker->GetSize();
    const int status_h =
        m_status_bar != nullptr ? m_status_bar->GetSize().GetHeight() : FromDIP(24);
    const int px = std::max(FromDIP(8), client.GetWidth() - pop_sz.GetWidth() - FromDIP(8));
    const int py =
        std::max(FromDIP(8), client.GetHeight() - status_h - pop_sz.GetHeight() - FromDIP(6));
    m_theme_picker->SetPosition(wxPoint(px, py));
    m_theme_picker->Raise();
}

void MainFrame::DoToggleThemePicker() {
    if (m_theme_picker == nullptr) {
        m_theme_picker = new MdlThemePickerPopup(
            this, m_theme_registry,
            [this](uyawa::theme::ThemeId id, uyawa::theme::Polarity polarity) {
                auto next = m_settings_service.Current();
                next.m_theme_id = id;
                next.m_polarity = polarity;
                ApplySettingsToWorkspace(next, m_ui_prefs, true);
            },
            [this]() {
                if (m_theme_picker != nullptr && m_theme_picker->IsShown()) {
                    m_theme_picker->Hide();
                    if (auto *c = ActiveCanvas(); c != nullptr) {
                        c->SetFocus();
                    }
                }
            });
        m_theme_picker->Hide();
    }
    auto *popup = static_cast<MdlThemePickerPopup *>(m_theme_picker);
    if (popup->IsShown()) {
        popup->Hide();
        return;
    }
    if (popup->RecentlyDismissed()) {
        return;
    }
    popup->SyncHighlightToActive();
    popup->Show();
    PositionThemePicker();
    popup->SetFocus();
}

void MainFrame::DoOpenSettingsDialog() {
    SettingsDialogCallbacks cbs;
    cbs.m_on_apply = [this](const uyawa::services::EditorSettings &next,
                            const UiEditorPreferences &next_ui) {
        ApplySettingsToWorkspace(next, next_ui, true);
    };
    cbs.m_on_select_font = [this]() { DoSelectSystemFont(); };
    cbs.m_on_open_config_file = [this]() {
        if (!m_settings_file.empty()) {
            (void)m_settings_service.SaveToFile(m_settings_file);
            OpenFileFromDisk(m_settings_file);
        }
    };
    cbs.m_on_toast = [this](std::string msg) { ShowToast(std::move(msg)); };
    show_settings_dialog(this, m_theme_registry, m_settings_service.Current(), m_ui_prefs,
                         m_settings_file, std::move(cbs));
}

void MainFrame::DoOpenExtensionsDialog() {
    ExtensionsDialogCallbacks cbs;
    cbs.m_on_toggle_disabled = [this](std::string_view plugin_id, bool disabled) {
        auto next = m_settings_service.Current();
        auto &vec = next.m_disabled_plugins;
        const std::string pid(plugin_id);
        vec.erase(std::remove(vec.begin(), vec.end(), pid), vec.end());
        if (disabled) {
            vec.push_back(pid);
        }
        m_settings_service.Update(next);
        if (!m_settings_file.empty()) {
            (void)m_settings_service.SaveToFile(m_settings_file);
        }
    };
    cbs.m_on_toast = [this](std::string msg) { ShowToast(std::move(msg)); };
    show_extensions_dialog(this, m_theme_registry, m_plugin_host, m_plugins_dir,
                           m_bundled_plugins_dir, m_settings_service.Current().m_disabled_plugins,
                           m_safe_mode, std::move(cbs));
}

void MainFrame::CheckMissingLspForFile(const std::filesystem::path &path) {
    const auto missing = m_lsp_manager.MissingServerForFile(path);
    if (!missing.has_value()) {
        return;
    }
    if (m_warned_missing_lsps.contains(missing->m_server_key)) {
        return;
    }
    m_warned_missing_lsps.insert(missing->m_server_key);
    if (auto *bc = ActiveBreadcrumbs(); bc != nullptr) {
        const std::string server_key = missing->m_server_key;
        bc->ShowToast("Missing LSP: " + missing->m_binary_name + " (" + missing->m_language_name +
                          ") — Click to configure",
                      6000, [this, server_key]() { DoLanguageServersDialog(server_key); });
    }
}

void MainFrame::DoReloadLanguageServers() {
    m_lsp_manager.ShutdownAll();
    m_warned_missing_lsps.clear();
    if (m_sidebar != nullptr && !m_sidebar->WorkspaceRoot().empty()) {
        m_lsp_manager.SetWorkspaceRoot(m_sidebar->WorkspaceRoot());
    }
    constexpr std::size_t kMaxLspFileBytes = 4ULL * 1024ULL * 1024ULL;
    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(i));
            canvas != nullptr && canvas->FilePath().has_value() &&
            canvas->Bus().Buffer().ByteLength() <= kMaxLspFileBytes) {
            canvas->SetLspDiagnostics({});
            m_lsp_manager.NotifyOpen(
                *canvas->FilePath(),
                static_cast<std::int64_t>(canvas->Bus().Buffer().Version() + 1U),
                canvas->Bus().Buffer().FullText());
        }
    }
    const auto active = m_lsp_manager.ActiveServerNames();
    if (auto *cur = ActiveCanvas(); cur != nullptr && cur->FilePath().has_value()) {
        if (const auto missing = m_lsp_manager.MissingServerForFile(*cur->FilePath());
            missing.has_value()) {
            CheckMissingLspForFile(*cur->FilePath());
            return;
        }
    }
    if (active.empty()) {
        ShowToast("Language servers refreshed (no active server for open tabs)");
    } else {
        ShowToast("Reloaded " + std::to_string(active.size()) + " language server(s)");
    }
}

void MainFrame::DoLanguageServersDialog(std::string_view initial_server_key) {
    std::string init_key(initial_server_key);
    if (init_key.empty()) {
        if (auto *cur = ActiveCanvas(); cur != nullptr && cur->FilePath().has_value()) {
            if (const auto k = m_lsp_manager.ServerKeyForFile(*cur->FilePath()); k.has_value()) {
                init_key = *k;
            }
        }
    }

    LanguageServerDialogCallbacks cbs;
    cbs.m_on_reopen_docs_for_server = [this](std::string_view server_key) {
        constexpr std::size_t kMaxLspFileBytes = 4ULL * 1024ULL * 1024ULL;
        for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
            if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(i));
                canvas != nullptr && canvas->FilePath().has_value() &&
                canvas->Bus().Buffer().ByteLength() <= kMaxLspFileBytes) {
                if (const auto fk = m_lsp_manager.ServerKeyForFile(*canvas->FilePath());
                    fk.has_value() && *fk == server_key) {
                    canvas->SetLspDiagnostics({});
                    m_lsp_manager.NotifyOpen(
                        *canvas->FilePath(),
                        static_cast<std::int64_t>(canvas->Bus().Buffer().Version() + 1U),
                        canvas->Bus().Buffer().FullText());
                }
            }
        }
    };
    cbs.m_on_run_in_terminal = [this](std::string_view command) {
        auto &pane = m_aui_manager.GetPane("terminal");
        if (pane.IsOk() && m_terminal != nullptr) {
            pane.Show(true);
            m_aui_manager.Update();
            m_terminal->EnsureStarted(m_sidebar->WorkspaceRoot());
            m_terminal->RunCommand(command, m_sidebar->WorkspaceRoot());
            m_terminal->FocusTerminal();
        }
    };
    cbs.m_on_custom_path = [this](std::string_view server_key, std::string custom_path) {
        auto next = m_settings_service.Current();
        if (custom_path.empty()) {
            next.m_lsp_custom_paths.erase(std::string(server_key));
        } else {
            next.m_lsp_custom_paths[std::string(server_key)] = std::move(custom_path);
        }
        m_settings_service.Update(next);
        if (!m_settings_file.empty()) {
            (void)m_settings_service.SaveToFile(m_settings_file);
        }
    };
    cbs.m_on_toggle_disabled = [this](std::string_view server_key, bool disabled) {
        auto next = m_settings_service.Current();
        auto &vec = next.m_lsp_disabled_servers;
        const std::string key(server_key);
        vec.erase(std::remove(vec.begin(), vec.end(), key), vec.end());
        if (disabled) {
            vec.push_back(key);
        }
        m_settings_service.Update(next);
        if (!m_settings_file.empty()) {
            (void)m_settings_service.SaveToFile(m_settings_file);
        }
    };
    cbs.m_on_toast = [this](std::string msg) { ShowToast(std::move(msg)); };

    show_language_servers_dialog(this, m_theme_registry, m_lsp_manager, init_key, std::move(cbs));
}

void MainFrame::DoSelectSystemFont() {
    show_font_picker_dialog(
        this, m_theme_registry, m_font_family, [this](const SystemFontEntry &chosen) {
            m_font_family = chosen.m_family;
            m_font_path = chosen.m_file_path;
            m_sidebar->SetFontPreferences(m_font_family, m_settings_service.Current().m_font_size);
            m_status_bar->SetUiFontFamily(m_font_family);
            const auto cfg = BuildCanvasConfig();
            if (m_terminal != nullptr) {
                const auto term_px = static_cast<std::uint16_t>(std::clamp(
                    std::lround(static_cast<float>(FromDIP(cfg.m_font_size)) * 0.82F * m_ui_scale),
                    10L, 32L));
                m_terminal->ApplyFontConfig(m_font_path, term_px);
            }
            for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
                if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(i));
                    canvas != nullptr) {
                    canvas->ApplyConfig(cfg);
                }
            }
        });
}

void MainFrame::DoAdjustFontSize(int delta_px) {
    auto next = m_settings_service.Current();
    const int clamped = std::clamp(static_cast<int>(next.m_font_size) + delta_px, 10, 32);
    next.m_font_size = static_cast<std::uint16_t>(clamped);
    ApplySettingsToWorkspace(next, m_ui_prefs, true);
}

void MainFrame::DoToggleTerminal() {
    auto &pane = m_aui_manager.GetPane("terminal");
    if (!pane.IsOk() || m_terminal == nullptr) {
        return;
    }
    const bool show = !pane.IsShown();
    pane.Show(show);
    m_aui_manager.Update();
    if (show) {
        m_terminal->EnsureStarted(m_sidebar->WorkspaceRoot());
        m_terminal->FocusTerminal();
    } else if (auto *canvas = ActiveCanvas(); canvas != nullptr) {
        canvas->SetFocus();
    }
}

void MainFrame::DoRestartTerminal() {
    auto &pane = m_aui_manager.GetPane("terminal");
    if (!pane.IsOk() || m_terminal == nullptr) {
        return;
    }
    pane.Show(true);
    m_aui_manager.Update();
    m_terminal->RestartShell(m_sidebar->WorkspaceRoot());
}

void MainFrame::DoToggleTagbar() {
    auto &pane = m_aui_manager.GetPane("tagbar");
    if (!pane.IsOk() || m_tagbar == nullptr) {
        return;
    }
    const bool show = !pane.IsShown();
    pane.Show(show);
    if (show) {
        RefreshTagbarForCanvas(ActiveCanvas());
    }
    m_aui_manager.Update();
}

void MainFrame::DoToggleDebugPanel() {
    auto &pane = m_aui_manager.GetPane("debug_panel");
    if (!pane.IsOk() || m_debug_panel == nullptr) {
        return;
    }
    const bool show = !pane.IsShown();
    pane.Show(show);
    if (show && m_sidebar != nullptr && !m_sidebar->WorkspaceRoot().empty()) {
        m_debug_panel->SetWorkspaceRoot(m_sidebar->WorkspaceRoot());
    }
    m_aui_manager.Update();
}

void MainFrame::RefreshTagbarForCanvas(EditorCanvas *canvas) {
    if (m_tagbar == nullptr) {
        return;
    }
    const auto &pane = m_aui_manager.GetPane("tagbar");
    if (!pane.IsOk() || !pane.IsShown()) {
        return;
    }
    if (canvas == nullptr) {
        m_tagbar->ClearTags();
        return;
    }
    const std::string name =
        canvas->FilePath().has_value() ? canvas->FilePath()->filename().string() : "Untitled";
    m_tagbar->UpdateFromSource(canvas->Bus().Buffer().FullText(), canvas->Language(), name);
}

void MainFrame::DoRunTaskPicker() {
    const auto tasks = uyawa::services::discover_workspace_tasks(m_sidebar->WorkspaceRoot());
    if (tasks.empty()) {
        show_mdl_message_dialog(
            this, m_theme_registry, "Run Task",
            "No CMake, Cargo, npm, Makefile, or .uyawa/tasks.json targets detected.",
            m_sidebar->WorkspaceRoot().string(), false);
        return;
    }

    const auto &ui = m_theme_registry.Active().m_ui;
    wxDialog dlg(this, wxID_ANY, "Run Workspace Task — Uyawa", wxDefaultPosition, wxSize(560, 360),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *sizer = new wxBoxSizer(wxVERTICAL);
    auto *hint = new wxStaticText(&dlg, wxID_ANY, "Select a detected build or test task to run:");
    hint->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    sizer->Add(hint, 0, wxALL, dlg.FromDIP(10));

    auto *list = new wxListBox(&dlg, wxID_ANY);
    list->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    list->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    for (const auto &t : tasks) {
        list->Append(wxString::FromUTF8(t.m_label + "   [" + t.m_command + "]"));
    }
    list->SetSelection(0);
    sizer->Add(list, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(10));

    auto *btn_row = new wxBoxSizer(wxHORIZONTAL);
    btn_row->AddStretchSpacer(1);
    btn_row->Add(new wxButton(&dlg, wxID_CANCEL, "Cancel"), 0, wxRIGHT, dlg.FromDIP(8));
    auto *run_btn = new wxButton(&dlg, wxID_OK, "Run in Terminal");
    run_btn->SetDefault();
    btn_row->Add(run_btn, 0);
    sizer->Add(btn_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(10));

    list->Bind(wxEVT_LISTBOX_DCLICK, [&](wxCommandEvent &) { dlg.EndModal(wxID_OK); });

    dlg.SetSizer(sizer);
    dlg.CentreOnParent();
    if (dlg.ShowModal() == wxID_OK) {
        const int sel = list->GetSelection();
        if (sel != wxNOT_FOUND && static_cast<std::size_t>(sel) < tasks.size()) {
            auto &pane = m_aui_manager.GetPane("terminal");
            if (pane.IsOk() && m_terminal != nullptr) {
                pane.Show(true);
                m_aui_manager.Update();
                const auto &task = tasks[static_cast<std::size_t>(sel)];
                m_terminal->RunCommand(task.m_command, task.m_cwd);
            }
        }
    }
}

void MainFrame::SyncLiveMarkdownPreviews(EditorCanvas *source) {
    if (source == nullptr || m_notebook == nullptr) {
        return;
    }
    const std::filesystem::path base_dir = source->FilePath().has_value()
                                               ? source->FilePath()->parent_path()
                                               : m_sidebar->WorkspaceRoot();
    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        if (auto *md = dynamic_cast<MarkdownPreviewCanvas *>(m_notebook->GetPage(i));
            md != nullptr && md->SourceKey() == static_cast<const void *>(source)) {
            md->SetMarkdown(source->Bus().Buffer().FullText(), base_dir);
        }
    }
}

void MainFrame::DoToggleFullscreen() {
    ShowFullScreen(!IsFullScreen(), wxFULLSCREEN_ALL);
}

void MainFrame::DoToggleMaximize() {
    if (IsFullScreen()) {
        ShowFullScreen(false, wxFULLSCREEN_ALL);
    }
    Maximize(!IsMaximized());
}

void MainFrame::DoToggleTitleBar() {
    m_titlebar_visible = !m_titlebar_visible;
#if defined(__WXGTK3__) && defined(UYAWA_HAS_GTK3_HEADERS)
    if (GtkWidget *win = GetHandle(); win != nullptr && GTK_IS_WINDOW(win)) {
        // On Wayland/KWin & X11, unmap+remap the toplevel so the compositor re-negotiates
        // server-side xdg-decoration cleanly and hides/restores the title bar immediately.
        gtk_window_set_decorated(GTK_WINDOW(win), m_titlebar_visible ? TRUE : FALSE);
        if (GdkWindow *gwin = gtk_widget_get_window(win); gwin != nullptr) {
            gdk_window_set_decorations(
                gwin, m_titlebar_visible ? GDK_DECOR_ALL : static_cast<GdkWMDecoration>(0));
        }
        if (IsWaylandSession()) {
            gtk_widget_hide(win);
            gtk_window_set_decorated(GTK_WINDOW(win), m_titlebar_visible ? TRUE : FALSE);
            gtk_widget_show(win);
        }
    }
#elif defined(_WIN32)
    long style = GetWindowStyleFlag();
    if (m_titlebar_visible) {
        style |= wxCAPTION | wxSYSTEM_MENU | wxCLOSE_BOX | wxMINIMIZE_BOX | wxMAXIMIZE_BOX;
    } else {
        style &= ~(wxCAPTION | wxSYSTEM_MENU | wxCLOSE_BOX | wxMINIMIZE_BOX | wxMAXIMIZE_BOX);
    }
    SetWindowStyleFlag(style);
    Refresh(true);
#endif
    ShowToast(m_titlebar_visible ? "Title bar shown" : "Title bar hidden (Ctrl+Shift+F11)");
}

void MainFrame::DoPreviewMarkdown() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    const std::filesystem::path base_dir = canvas->FilePath().has_value()
                                               ? canvas->FilePath()->parent_path()
                                               : m_sidebar->WorkspaceRoot();
    // Reuse & refresh existing live preview tab if already open for this buffer.
    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        if (auto *existing = dynamic_cast<MarkdownPreviewCanvas *>(m_notebook->GetPage(i));
            existing != nullptr && existing->SourceKey() == static_cast<const void *>(canvas)) {
            existing->SetMarkdown(canvas->Bus().Buffer().FullText(), base_dir);
            m_notebook->SetSelection(i);
            return;
        }
    }
    const std::string title = canvas->FilePath().has_value()
                                  ? ("Preview: " + canvas->FilePath()->filename().string())
                                  : "Markdown Preview";
    auto *preview = new MarkdownPreviewCanvas(m_notebook, m_theme_registry,
                                              canvas->Bus().Buffer().FullText(), base_dir);
    preview->SetSourceKey(canvas);
    const auto icon = render_tinted_svg(UiIconId::FILE_MARKDOWN,
                                        m_theme_registry.Active().m_ui.m_accent, wxSize(16, 16));
    m_notebook->AddPage(preview, wxString::FromUTF8(title), true, icon);
    preview->SetFocus();
}

void MainFrame::DoShowAbout() {
    std::string_view badge = "SIMD CPU Compositor";
    if (auto *c = ActiveCanvas(); c != nullptr) {
        badge = c->RendererBadge();
    }
    show_about_dialog(this, m_theme_registry, badge);
}

void MainFrame::DoShowLicense() {
    show_license_dialog(this, m_theme_registry);
}

void MainFrame::DoShowShortcuts() {
    show_shortcuts_dialog(this, m_theme_registry);
}

void MainFrame::ShowToast(std::string message) {
    if (auto *bc = ActiveBreadcrumbs(); bc != nullptr) {
        bc->ShowToast(std::move(message));
    }
}

void MainFrame::SyncEmptyState() {
    if (m_notebook == nullptr || m_welcome_empty == nullptr) {
        return;
    }
    const bool is_empty = (m_notebook->GetPageCount() == 0U);
    auto &ed_pane = m_aui_manager.GetPane("editor_workspace");
    auto &wel_pane = m_aui_manager.GetPane("welcome_empty");
    auto &bc_pane = m_aui_manager.GetPane("breadcrumbs");
    bool changed = false;
    if (ed_pane.IsOk() && wel_pane.IsOk()) {
        if (ed_pane.IsShown() == is_empty || wel_pane.IsShown() != is_empty) {
            ed_pane.Show(!is_empty);
            wel_pane.Show(is_empty);
            changed = true;
        }
    }
    if (bc_pane.IsOk()) {
        // When tabs are open, breadcrumbs live inside each tab directly below the tab strip.
        const bool show_top_bc = (is_empty && m_has_workspace);
        if (bc_pane.IsShown() != show_top_bc) {
            bc_pane.Show(show_top_bc);
            changed = true;
        }
    }
    if (is_empty && m_status_bar != nullptr) {
        StatusSnapshot empty_snap;
        empty_snap.m_has_active_file = false;
        empty_snap.m_git_branch = m_has_workspace ? m_git_branch : std::string{};
        if (m_has_workspace && m_git_status.m_is_repo) {
            empty_snap.m_git_status_known = true;
            empty_snap.m_git_added = m_git_status.m_added;
            empty_snap.m_git_modified = m_git_status.m_modified;
            empty_snap.m_git_deleted = m_git_status.m_deleted;
            empty_snap.m_git_ahead = m_git_status.m_ahead;
            empty_snap.m_git_behind = m_git_status.m_behind;
        }
        empty_snap.m_renderer_badge =
            std::string(uyawa::render::backend_kind_name(m_gpu_decision.m_kind));
        m_status_bar->UpdateStatus(std::move(empty_snap));
    }
    if (is_empty && m_breadcrumbs != nullptr) {
        if (m_has_workspace && m_sidebar != nullptr && !m_sidebar->WorkspaceRoot().empty()) {
            const auto &root = m_sidebar->WorkspaceRoot();
            const std::string name =
                root.filename().string().empty() ? root.string() : root.filename().string();
            m_breadcrumbs->SetActivePath(root, {}, name);
        } else {
            m_breadcrumbs->SetActivePath({}, {}, "");
        }
    }
    if (changed) {
        m_aui_manager.Update();
    }
}

void MainFrame::RecordRecentFolder(const std::filesystem::path &dir) {
    if (dir.empty()) {
        return;
    }
    m_recent_folders.erase(std::remove(m_recent_folders.begin(), m_recent_folders.end(), dir),
                           m_recent_folders.end());
    m_recent_folders.insert(m_recent_folders.begin(), dir);
    if (m_recent_folders.size() > 8U) {
        m_recent_folders.resize(8U);
    }
    SyncRecentItemsToWelcome();
}

void MainFrame::RecordRecentFile(const std::filesystem::path &file) {
    if (file.empty()) {
        return;
    }
    m_recent_files.erase(std::remove(m_recent_files.begin(), m_recent_files.end(), file),
                         m_recent_files.end());
    m_recent_files.insert(m_recent_files.begin(), file);
    if (m_recent_files.size() > 8U) {
        m_recent_files.resize(8U);
    }
    SyncRecentItemsToWelcome();
}

void MainFrame::SyncRecentItemsToWelcome() {
    if (m_welcome_empty == nullptr) {
        return;
    }
    std::vector<RecentEntry> entries;
    std::error_code ec;
    for (const auto &d : m_recent_folders) {
        if (std::filesystem::is_directory(d, ec) && !ec) {
            entries.push_back(RecentEntry{d, true});
        }
    }
    for (const auto &f : m_recent_files) {
        if (std::filesystem::is_regular_file(f, ec) && !ec) {
            entries.push_back(RecentEntry{f, false});
        }
    }
    m_welcome_empty->SetRecentItems(std::move(entries));
}

void MainFrame::ShowTabContextMenu(std::size_t tab_index) {
    if (m_notebook == nullptr || tab_index >= m_notebook->GetPageCount()) {
        return;
    }
    enum TabCtxId : int {
        ID_TAB_CLOSE = wxID_HIGHEST + 850,
        ID_TAB_CLOSE_OTHERS,
        ID_TAB_CLOSE_ALL,
        ID_TAB_COPY_PATH,
        ID_TAB_SPLIT_DIFF
    };
    wxMenu menu;
    menu.Append(ID_TAB_CLOSE, "&Close Tab");
    menu.Append(ID_TAB_CLOSE_OTHERS, "Close &Other Tabs");
    menu.Append(ID_TAB_CLOSE_ALL, "Close &All Tabs");
    auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(tab_index));
    if (canvas != nullptr && canvas->FilePath().has_value()) {
        menu.AppendSeparator();
        menu.Append(ID_TAB_COPY_PATH, "Copy File &Path");
        menu.Append(ID_TAB_SPLIT_DIFF, "Show Split &Diff");
    }

    const int chosen = GetPopupMenuSelectionFromUser(menu);
    switch (chosen) {
        case ID_TAB_CLOSE:
            if (ConfirmCloseTab(tab_index)) {
                if (canvas != nullptr && canvas->FilePath().has_value()) {
                    m_lsp_manager.NotifyClose(*canvas->FilePath());
                }
                m_notebook->DeletePage(tab_index);
                SyncEmptyState();
            }
            break;
        case ID_TAB_CLOSE_OTHERS:
            for (int i = static_cast<int>(m_notebook->GetPageCount()) - 1; i >= 0; --i) {
                if (static_cast<std::size_t>(i) == tab_index) {
                    continue;
                }
                if (ConfirmCloseTab(static_cast<std::size_t>(i))) {
                    if (auto *c =
                            dynamic_cast<EditorCanvas *>(PageContent(static_cast<std::size_t>(i)));
                        c != nullptr && c->FilePath().has_value()) {
                        m_lsp_manager.NotifyClose(*c->FilePath());
                    }
                    m_notebook->DeletePage(static_cast<std::size_t>(i));
                }
            }
            SyncEmptyState();
            break;
        case ID_TAB_CLOSE_ALL:
            for (int i = static_cast<int>(m_notebook->GetPageCount()) - 1; i >= 0; --i) {
                if (ConfirmCloseTab(static_cast<std::size_t>(i))) {
                    if (auto *c =
                            dynamic_cast<EditorCanvas *>(PageContent(static_cast<std::size_t>(i)));
                        c != nullptr && c->FilePath().has_value()) {
                        m_lsp_manager.NotifyClose(*c->FilePath());
                    }
                    m_notebook->DeletePage(static_cast<std::size_t>(i));
                }
            }
            SyncEmptyState();
            break;
        case ID_TAB_COPY_PATH:
            if (canvas != nullptr && canvas->FilePath().has_value() && wxTheClipboard->Open()) {
                wxTheClipboard->SetData(
                    new wxTextDataObject(wxString::FromUTF8(canvas->FilePath()->string())));
                wxTheClipboard->Close();
                ShowToast("Copied file path");
            }
            break;
        case ID_TAB_SPLIT_DIFF:
            m_notebook->SetSelection(tab_index);
            DoOpenSplitDiff();
            break;
        default:
            break;
    }
}

void MainFrame::CycleSidebarState() {
    Freeze();
    switch (m_sidebar->CurrentState()) {
        case SidebarState::EXPANDED: {
            m_sidebar->SetSidebarState(SidebarState::ICON_RAIL);
            const int rail_w = m_sidebar->PreferredWidthPx();
            m_sidebar->SetMinSize(wxSize(rail_w, FromDIP(200)));
            m_sidebar->SetMaxSize(wxSize(rail_w, -1));
            m_aui_manager.DetachPane(m_sidebar);
            m_aui_manager.Update();  // Destroy stale 240px left dock so new dock sizes to rail_w.
            m_aui_manager.AddPane(m_sidebar, wxAuiPaneInfo()
                                                 .Name("sidebar")
                                                 .Left()
                                                 .Layer(2)
                                                 .CaptionVisible(false)
                                                 .CloseButton(false)
                                                 .Gripper(false)
                                                 .PaneBorder(false)
                                                 .Fixed()
                                                 .MinSize(wxSize(rail_w, FromDIP(200)))
                                                 .BestSize(wxSize(rail_w, FromDIP(600)))
                                                 .MaxSize(wxSize(rail_w, -1))
                                                 .Floatable(false));
            m_sidebar->Show(true);
            m_aui_manager.Update();
            break;
        }
        case SidebarState::ICON_RAIL:
            m_sidebar->SetSidebarState(SidebarState::HIDDEN);
            m_aui_manager.GetPane("sidebar").Show(false);
            m_aui_manager.Update();
            break;
        case SidebarState::HIDDEN: {
            m_sidebar->SetSidebarState(SidebarState::EXPANDED);
            const int max_w = std::max(FromDIP(140), GetClientSize().GetWidth() / 5);
            const int exp_w = std::min(m_sidebar->PreferredWidthPx(), max_w);
            m_sidebar->SetMinSize(wxSize(FromDIP(48), FromDIP(200)));
            m_sidebar->SetMaxSize(wxDefaultSize);
            m_aui_manager.DetachPane(m_sidebar);
            m_aui_manager.Update();  // Destroy stale 34px left dock before restoring expanded dock.
            m_aui_manager.AddPane(m_sidebar, wxAuiPaneInfo()
                                                 .Name("sidebar")
                                                 .Left()
                                                 .Layer(2)
                                                 .CaptionVisible(false)
                                                 .CloseButton(false)
                                                 .MinSize(FromDIP(wxSize(48, 200)))
                                                 .BestSize(wxSize(exp_w, FromDIP(600)))
                                                 .Floatable(!IsWaylandSession()));
            m_sidebar->Show(true);
            m_aui_manager.Update();
            break;
        }
    }
    Thaw();
}

void MainFrame::DoOpenSplitDiff() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr) {
        return;
    }
    const std::string name =
        canvas->FilePath().has_value() ? canvas->FilePath()->filename().string() : "Untitled";
    const auto cur_lines = uyawa::services::split_lines_utf8(canvas->Bus().Buffer().FullText());
    const auto &base_lines = canvas->DiffBaseLines();
    auto rows = uyawa::services::build_split_diff_rows(base_lines, cur_lines);
    const std::string left_lbl = (canvas->IsGitHeadBaseline() ? "HEAD: " : "Saved: ") + name;
    const std::string right_lbl = "Working Copy: " + name;

    auto *diff_view =
        new SplitDiffCanvas(m_notebook, m_theme_registry, left_lbl, right_lbl, std::move(rows));
    diff_view->SetUiScale(m_ui_scale);
    const auto icon =
        load_pl_icon_for_path(canvas->FilePath().value_or(std::filesystem::path(name)),
                              m_theme_registry.Active().m_ui.m_accent, wxSize(16, 16));
    m_notebook->AddPage(diff_view, wxString::FromUTF8("Diff: " + name), true, icon);
    diff_view->SetFocus();
}

void MainFrame::HandleLspDiagnosticsPublished(const std::string &uri) {
    if (m_notebook == nullptr) {
        return;
    }
    const auto target_path = uyawa::lsp::uri_to_file_path(uri);
    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        if (auto *canvas = dynamic_cast<EditorCanvas *>(PageContent(i));
            canvas != nullptr && canvas->FilePath().has_value()) {
            if (uyawa::lsp::file_path_to_uri(*canvas->FilePath()) == uri ||
                *canvas->FilePath() == target_path) {
                canvas->SetLspDiagnostics(m_lsp_manager.DiagnosticsForFile(*canvas->FilePath()));
                if (canvas == ActiveCanvas()) {
                    UpdateStatusForCanvas(canvas);
                }
            }
        }
    }
}

void MainFrame::DoLspGoToDefinition() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr || !canvas->FilePath().has_value()) {
        return;
    }
    const auto path = *canvas->FilePath();
    const auto pos = canvas->PrimaryCaretUtf16Point();
    (void)m_lsp_manager.RequestDefinition(
        path, pos, [this](std::vector<uyawa::lsp::Location> locs) {
            CallAfter([this, locs = std::move(locs)]() {
                if (locs.empty()) {
                    ShowToast("No definition found");
                    return;
                }
                const auto &loc = locs.front();
                const auto target = uyawa::lsp::uri_to_file_path(loc.m_uri);
                OpenFileFromDisk(target);
                if (auto *c = ActiveCanvas(); c != nullptr) {
                    c->GoToLineColumn(loc.m_start.m_row + 1U, loc.m_start.m_column + 1U);
                    c->SetFocus();
                }
            });
        });
}

void MainFrame::DoLspHoverInfo() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr || !canvas->FilePath().has_value()) {
        return;
    }
    const auto path = *canvas->FilePath();
    const auto pos = canvas->PrimaryCaretUtf16Point();
    (void)m_lsp_manager.RequestHover(path, pos, [this](uyawa::lsp::HoverInfo info) {
        CallAfter([this, md = std::move(info.m_markdown)]() {
            if (md.empty()) {
                return;
            }
            const auto &ui = m_theme_registry.Active().m_ui;
            wxDialog dlg(this, wxID_ANY, "Hover Documentation — Uyawa LSP", wxDefaultPosition,
                         wxSize(560, 280), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
            dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
            dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));
            auto *sizer = new wxBoxSizer(wxVERTICAL);
            auto *body =
                new wxTextCtrl(&dlg, wxID_ANY, wxString::FromUTF8(md), wxDefaultPosition,
                               wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
            body->SetBackgroundColour(to_wx_colour(ui.m_canvas));
            body->SetForegroundColour(to_wx_colour(ui.m_text_primary));
            sizer->Add(body, 1, wxEXPAND | wxALL, dlg.FromDIP(10));
            dlg.SetSizer(sizer);
            dlg.CentreOnParent();
            (void)dlg.ShowModal();
        });
    });
}

void MainFrame::DoLspCompletion() {
    auto *canvas = ActiveCanvas();
    if (canvas == nullptr || !canvas->FilePath().has_value()) {
        return;
    }
    const auto path = *canvas->FilePath();
    const auto pos = canvas->PrimaryCaretUtf16Point();
    (void)m_lsp_manager.RequestCompletion(
        path, pos, [this](std::vector<uyawa::lsp::CompletionItem> items) {
            CallAfter([this, items = std::move(items)]() {
                auto *cur = ActiveCanvas();
                if (cur == nullptr || items.empty()) {
                    return;
                }
                const auto &ui = m_theme_registry.Active().m_ui;
                wxDialog dlg(this, wxID_ANY, "Autocomplete — Uyawa LSP", wxDefaultPosition,
                             wxSize(480, 320), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
                dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
                dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));
                auto *sizer = new wxBoxSizer(wxVERTICAL);
                auto *list = new wxListBox(&dlg, wxID_ANY);
                list->SetBackgroundColour(to_wx_colour(ui.m_canvas));
                list->SetForegroundColour(to_wx_colour(ui.m_text_primary));
                const std::size_t limit = std::min<std::size_t>(items.size(), 80U);
                for (std::size_t i = 0U; i < limit; ++i) {
                    const std::string row = items[i].m_detail.empty()
                                                ? items[i].m_label
                                                : (items[i].m_label + "  —  " + items[i].m_detail);
                    list->Append(wxString::FromUTF8(row));
                }
                list->SetSelection(0);
                sizer->Add(list, 1, wxEXPAND | wxALL, dlg.FromDIP(8));

                std::size_t chosen = std::string::npos;
                auto accept = [&]() {
                    const int sel = list->GetSelection();
                    if (sel != wxNOT_FOUND && static_cast<std::size_t>(sel) < limit) {
                        chosen = static_cast<std::size_t>(sel);
                        dlg.EndModal(wxID_OK);
                    }
                };
                list->Bind(wxEVT_LISTBOX_DCLICK, [&](wxCommandEvent &) { accept(); });
                list->Bind(wxEVT_KEY_DOWN, [&](wxKeyEvent &evt) {
                    if (evt.GetKeyCode() == WXK_RETURN) {
                        accept();
                        return;
                    }
                    if (evt.GetKeyCode() == WXK_ESCAPE) {
                        dlg.EndModal(wxID_CANCEL);
                        return;
                    }
                    evt.Skip();
                });

                dlg.SetSizer(sizer);
                dlg.CentreOnParent();
                list->SetFocus();
                if (dlg.ShowModal() == wxID_OK && chosen < limit) {
                    cur->InsertCompletionText(items[chosen].m_insert_text);
                    cur->SetFocus();
                }
            });
        });
}

void MainFrame::OpenFileAtLocation(const std::filesystem::path &path, std::uint32_t one_based_line,
                                   std::uint32_t one_based_col) {
    OpenFileFromDisk(path);
    if (auto *c = ActiveCanvas(); c != nullptr) {
        c->GoToLineColumn(one_based_line, one_based_col);
        c->SetFocus();
    }
}

void MainFrame::OpenDiffFiles(const std::filesystem::path &left_path,
                              const std::filesystem::path &right_path) {
    auto read_all = [](const std::filesystem::path &p) -> std::string {
        std::ifstream ifs(p, std::ios::binary);
        if (!ifs) {
            return {};
        }
        std::ostringstream oss;
        oss << ifs.rdbuf();
        return oss.str();
    };
    const auto left_lines = uyawa::services::split_lines_utf8(read_all(left_path));
    const auto right_lines = uyawa::services::split_lines_utf8(read_all(right_path));
    auto rows = uyawa::services::build_split_diff_rows(left_lines, right_lines);

    auto *diff_view =
        new SplitDiffCanvas(m_notebook, m_theme_registry, left_path.filename().string(),
                            right_path.filename().string(), std::move(rows));
    diff_view->SetUiScale(m_ui_scale);
    const auto icon =
        load_pl_icon_for_path(right_path, m_theme_registry.Active().m_ui.m_accent, wxSize(16, 16));
    m_notebook->AddPage(diff_view,
                        wxString::FromUTF8("Diff: " + left_path.filename().string() + " ↔ " +
                                           right_path.filename().string()),
                        true, icon);
    SyncEmptyState();
    diff_view->SetFocus();
}

void MainFrame::SaveCurrentSession() {
    if (m_session_file.empty() || m_notebook == nullptr) {
        return;
    }
    uyawa::services::WorkspaceSession sess;
    sess.m_workspace_root = (m_has_workspace && m_sidebar != nullptr) ? m_sidebar->WorkspaceRoot()
                                                                      : std::filesystem::path{};
    const wxSize sz = GetSize();
    sess.m_window_width = sz.GetWidth();
    sess.m_window_height = sz.GetHeight();
    sess.m_maximized = IsMaximized();
    const int sel = m_notebook->GetSelection();
    sess.m_active_tab_index = sel >= 0 ? static_cast<std::uint32_t>(sel) : 0U;
    sess.m_recent_folders = m_recent_folders;
    sess.m_recent_files = m_recent_files;

    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        if (auto *c = dynamic_cast<EditorCanvas *>(PageContent(i));
            c != nullptr && c->FilePath().has_value()) {
            const auto pt = c->PrimaryCaretUtf16Point();
            sess.m_open_tabs.push_back(uyawa::services::SessionTabState{
                .m_file_path = *c->FilePath(),
                .m_line = pt.m_row + 1U,
                .m_column = pt.m_column + 1U,
            });
        }
    }
    (void)uyawa::services::save_workspace_session(m_session_file, sess);
}

void MainFrame::RestoreLastSession() {
    if (m_session_file.empty()) {
        return;
    }
    const auto loaded = uyawa::services::load_workspace_session(m_session_file);
    if (!loaded) {
        return;
    }
    const auto &sess = *loaded;
    if (sess.m_window_width >= 640 && sess.m_window_height >= 480) {
        SetSize(sess.m_window_width, sess.m_window_height);
    }
    if (sess.m_maximized) {
        Maximize(true);
    }

    std::error_code ec;
    if (!sess.m_workspace_root.empty() &&
        std::filesystem::is_directory(sess.m_workspace_root, ec)) {
        m_sidebar->SetWorkspaceRoot(sess.m_workspace_root);
        if (m_search_panel != nullptr) {
            m_search_panel->SetWorkspaceRoot(sess.m_workspace_root);
        }
        m_workspace_indexer.StartScan(sess.m_workspace_root);
        m_lsp_manager.SetWorkspaceRoot(sess.m_workspace_root);
        if (m_terminal != nullptr) {
            m_terminal->SyncWorkspaceDir(sess.m_workspace_root);
        }
        RefreshGitBranch();
    }

    std::size_t opened = 0U;
    for (const auto &tab : sess.m_open_tabs) {
        if (std::filesystem::is_regular_file(tab.m_file_path, ec) && !ec) {
            OpenFileAtLocation(tab.m_file_path, tab.m_line, tab.m_column);
            ++opened;
        }
    }
    if (opened > 0U && m_notebook->GetPageCount() > opened) {
        // Remove the default welcome tab once real session tabs are restored.
        m_notebook->DeletePage(0U);
        const std::size_t target_idx =
            std::min<std::size_t>(sess.m_active_tab_index, m_notebook->GetPageCount() - 1U);
        m_notebook->SetSelection(target_idx);
        UpdateStatusForCanvas(ActiveCanvas());
    }
}

void MainFrame::CycleThemeLive() {
    m_theme_registry.CycleNextTheme();
    auto next = m_settings_service.Current();
    next.m_theme_id = m_theme_registry.ActiveFamilyId();
    next.m_polarity = m_theme_registry.ActivePolarity();
    m_settings_service.Update(next);
    ShowToast("Theme: " + std::string(m_theme_registry.ActiveDisplayName()));
}

void MainFrame::HandleSidebarAction(SidebarAction action) {
    switch (action) {
        case SidebarAction::NEW_TAB:
            OpenNewEditorTab("untitled_" + std::to_string(m_untitled_counter++) + ".txt",
                             uyawa::core::TextBuffer{});
            break;
        case SidebarAction::OPEN_FILE:
            DoOpenFileDialog();
            break;
        case SidebarAction::OPEN_FOLDER:
            DoOpenFolderDialog();
            break;
        case SidebarAction::QUICK_OPEN:
            DoQuickOpenDialog();
            break;
        case SidebarAction::CYCLE_THEME:
            CycleThemeLive();
            break;
        case SidebarAction::TOGGLE_SIDEBAR:
            CycleSidebarState();
            break;
        case SidebarAction::RESET_LAYOUT:
            m_sidebar->SetSidebarState(SidebarState::EXPANDED);
            m_aui_manager.LoadPerspective(m_default_perspective, true);
            break;
        case SidebarAction::OPEN_SETTINGS:
            DoOpenSettingsDialog();
            break;
        case SidebarAction::ABOUT_UYAWA:
            DoShowAbout();
            break;
        case SidebarAction::QUIT_APP:
            Close(false);
            break;
    }
}

void MainFrame::ApplyThemeToWorkspace() {
    const auto &active_theme = m_theme_registry.Active();
    const auto &ui = active_theme.m_ui;
    SetBackgroundColour(to_wx_colour(ui.m_canvas));

    // Adapt native Menu Bar & Title Bar chrome to the active Tulivu theme.
#ifdef _WIN32
    if (HWND hwnd = static_cast<HWND>(GetHWND()); hwnd != nullptr) {
        const BOOL dark_mode =
            (active_theme.m_polarity == uyawa::theme::Polarity::DARK) ? TRUE : FALSE;
        (void)DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark_mode,
                                    sizeof(dark_mode));
        const COLORREF caption_bgr =
            RGB((ui.m_surface >> 16U) & 0xFFU, (ui.m_surface >> 8U) & 0xFFU, ui.m_surface & 0xFFU);
        const COLORREF text_bgr = RGB((ui.m_text_primary >> 16U) & 0xFFU,
                                      (ui.m_text_primary >> 8U) & 0xFFU, ui.m_text_primary & 0xFFU);
        (void)DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption_bgr,
                                    sizeof(caption_bgr));
        (void)DwmSetWindowAttribute(hwnd, 36 /* DWMWA_TEXT_COLOR */, &text_bgr, sizeof(text_bgr));
    }
#elif defined(__WXGTK3__) && defined(UYAWA_HAS_GTK3_HEADERS)
    if (GtkSettings *settings = gtk_settings_get_default(); settings != nullptr) {
        g_object_set(settings, "gtk-application-prefer-dark-theme",
                     active_theme.m_polarity == uyawa::theme::Polarity::DARK ? TRUE : FALSE,
                     nullptr);
    }
    if (GdkScreen *screen = gdk_screen_get_default(); screen != nullptr) {
        static GtkCssProvider *s_chrome_css = nullptr;
        if (s_chrome_css == nullptr) {
            s_chrome_css = gtk_css_provider_new();
            // Use priority above GTK_STYLE_PROVIDER_PRIORITY_USER so Uyawa's active Tulivu
            // dark/light palette overrides static desktop stylesheets (e.g. KDE kde-gtk-config
            // gtk.css).
            gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(s_chrome_css),
                                                      GTK_STYLE_PROVIDER_PRIORITY_USER + 1);
        }
        const std::string surf = std::format("#{:06X}", ui.m_surface & 0xFFFFFFU);
        const std::string elev = std::format("#{:06X}", ui.m_surface_elev & 0xFFFFFFU);
        const std::string fg = std::format("#{:06X}", ui.m_text_primary & 0xFFFFFFU);
        const std::string muted = std::format("#{:06X}", ui.m_text_muted & 0xFFFFFFU);
        const std::string accent = std::format("#{:06X}", ui.m_accent & 0xFFFFFFU);
        const std::string border = std::format("#{:06X}", ui.m_border & 0xFFFFFFU);
        const std::string css = std::format(
            "menubar, .menubar, menubar:backdrop, .menubar:backdrop {{ background-color: {0}; "
            "background-image: none; color: {2}; border-bottom: 1px solid {5}; padding: 1px 4px; "
            "font-family: Inter, 'Segoe UI', Roboto, sans-serif; font-size: 9.2pt; }}\n"
            "menubar > menuitem, menubar > menuitem:backdrop {{ background-color: transparent; "
            "background-image: none; color: {2}; padding: 3px 8px; border-radius: 4px; }}\n"
            "menubar > menuitem > label, menubar > menuitem:backdrop > label, menubar label, "
            "menubar:backdrop label {{ color: {2}; }}\n"
            "menubar > menuitem:hover, menubar > menuitem:selected {{ background-color: {1}; "
            "background-image: none; color: {4}; }}\n"
            "menubar > menuitem:hover > label, menubar > menuitem:selected > label {{ "
            "color: {4}; }}\n"
            "menu, .menu, popover {{ background-color: {0}; background-image: none; color: {2}; "
            "border: 1px solid {5}; border-radius: 6px; padding: 4px; "
            "font-family: Inter, 'Segoe UI', Roboto, sans-serif; font-size: 9.2pt; }}\n"
            "menu > menuitem {{ background-color: transparent; background-image: none; "
            "color: {2}; padding: 5px 12px; border-radius: 4px; }}\n"
            "menu > menuitem > label, menu label, menu accel {{ color: {2}; }}\n"
            "menu > menuitem:hover {{ background-color: {1}; background-image: none; "
            "color: {4}; }}\n"
            "menu > menuitem:hover > label, menu > menuitem:hover accel {{ color: {4}; }}\n"
            "menu > menuitem:disabled, menu > menuitem:disabled > label {{ color: {3}; }}\n"
            "menu separator {{ background-color: {5}; margin: 4px 8px; min-height: 1px; }}\n"
            "entry {{ background-color: {6}; background-image: none; color: {2}; "
            "border: 1px solid {5}; border-radius: 5px; padding: 4px 8px; caret-color: {4}; }}\n"
            "entry placeholder {{ color: {3}; }}\n"
            "entry:focus {{ border-color: {4}; box-shadow: none; }}\n"
            "combobox button, combobox box, combobox cellview {{ background-color: {1}; "
            "background-image: none; color: {2}; border-color: {5}; }}\n"
            "spinbutton, spinbutton entry, spinbutton button {{ background-color: {6}; "
            "background-image: none; color: {2}; border-color: {5}; }}\n",
            surf, elev, fg, muted, accent, border, std::format("#{:06X}", ui.m_canvas & 0xFFFFFFU));
        gtk_css_provider_load_from_data(s_chrome_css, css.c_str(), static_cast<gssize>(css.size()),
                                        nullptr);
    }
#endif

    m_dock_art->SyncFromTheme();
    m_sidebar->ApplyTheme();
    if (m_breadcrumbs != nullptr) {
        m_breadcrumbs->ApplyTheme();
    }
    if (m_welcome_empty != nullptr) {
        m_welcome_empty->ApplyTheme();
    }
    m_find_bar->ApplyTheme();
    if (m_terminal != nullptr) {
        m_terminal->ApplyTheme();
    }
    if (m_search_panel != nullptr) {
        m_search_panel->ApplyTheme();
    }
    if (m_tagbar != nullptr) {
        m_tagbar->ApplyTheme();
    }
    if (m_debug_panel != nullptr) {
        m_debug_panel->ApplyTheme();
    }
    m_status_bar->ApplyTheme();
    if (m_theme_picker != nullptr && m_theme_picker->IsShown()) {
        m_theme_picker->Refresh(false);
        m_theme_picker->Raise();
    }

    for (std::size_t i = 0U; i < m_notebook->GetPageCount(); ++i) {
        wxWindow *raw_page = m_notebook->GetPage(i);
        if (auto *host = dynamic_cast<TabPageHost *>(raw_page); host != nullptr) {
            host->ApplyTheme();
        }
        wxWindow *page = PageContent(i);
        if (auto *canvas = dynamic_cast<EditorCanvas *>(page); canvas != nullptr) {
            canvas->ApplyTheme();
        } else if (auto *img = dynamic_cast<ImageCanvas *>(page); img != nullptr) {
            img->ApplyTheme();
        } else if (auto *md = dynamic_cast<MarkdownPreviewCanvas *>(page); md != nullptr) {
            md->ApplyTheme();
        } else if (auto *diff = dynamic_cast<SplitDiffCanvas *>(page); diff != nullptr) {
            diff->ApplyTheme();
        }
    }
    m_notebook->Refresh(false);
    m_aui_manager.Update();
    Refresh(false);
}

}  // namespace uyawa::ui
