// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/language_servers_dialog.cpp
// Purpose:     Master-detail MDL v2.0 Language Servers manager & log inspector
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2027-01-01
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/language_servers_dialog.hpp"

#include <wx/checkbox.h>
#include <wx/clipbrd.h>
#include <wx/dcbuffer.h>
#include <wx/dialog.h>
#include <wx/filedlg.h>
#include <wx/graphics.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

[[nodiscard]] std::string to_lower_copy(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

[[nodiscard]] std::string shorten_home_path(std::string_view path_str) {
    if (path_str.empty()) {
        return {};
    }
#ifdef _WIN32
    const char *home = std::getenv("USERPROFILE");
#else
    const char *home = std::getenv("HOME");
#endif
    if (home != nullptr && home[0] != '\0') {
        const std::string_view h(home);
        if (path_str.starts_with(h) && (path_str.size() == h.size() || path_str[h.size()] == '/' ||
                                        path_str[h.size()] == '\\')) {
            return "~" + std::string(path_str.substr(h.size()));
        }
    }
    return std::string(path_str);
}

void copy_text_to_clipboard(const std::string &text) {
    if (wxTheClipboard != nullptr && wxTheClipboard->Open()) {
        wxTheClipboard->SetData(new wxTextDataObject(wxString::FromUTF8(text)));
        wxTheClipboard->Close();
    }
}

[[nodiscard]] wxColour state_accent_colour(uyawa::lsp::ServerState state,
                                           const uyawa::theme::UiPalette &ui,
                                           bool is_dark) noexcept {
    switch (state) {
        case uyawa::lsp::ServerState::FAILED:
            return is_dark ? wxColour(243, 139, 168) : wxColour(204, 41, 61);
        case uyawa::lsp::ServerState::RUNNING:
            return is_dark ? wxColour(115, 218, 145) : wxColour(30, 142, 62);
        case uyawa::lsp::ServerState::AVAILABLE:
            return to_wx_colour(ui.m_accent);
        case uyawa::lsp::ServerState::NOT_INSTALLED:
        case uyawa::lsp::ServerState::DISABLED:
            return to_wx_colour(ui.m_text_muted);
    }
    return to_wx_colour(ui.m_text_muted);
}

/// @brief Compact owner-drawn MDL v2.0 button matching Uyawa's dark/light theme.
class LspPillButton final : public wxPanel {
   public:
    LspPillButton(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                  const std::string &label, bool primary, bool danger,
                  std::function<void()> on_click)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(registry),
          m_label(label),
          m_primary(primary),
          m_danger(danger),
          m_on_click(std::move(on_click)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetCursor(wxCursor(wxCURSOR_HAND));
        UpdateBestSize();

        Bind(wxEVT_PAINT, &LspPillButton::OnPaint, this);
        Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent &) {
            m_hovered = true;
            Refresh(false);
        });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            m_hovered = false;
            m_pressed = false;
            Refresh(false);
        });
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent &) {
            if (!IsEnabled()) {
                return;
            }
            m_pressed = true;
            Refresh(false);
        });
        Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &) {
            const bool fire = m_pressed && m_hovered && IsEnabled();
            m_pressed = false;
            Refresh(false);
            if (fire && m_on_click) {
                m_on_click();
            }
        });
    }

    void SetLabelText(const std::string &label) {
        if (m_label == label) {
            return;
        }
        m_label = label;
        UpdateBestSize();
        Refresh(false);
    }

   private:
    void UpdateBestSize() {
        wxClientDC dc(this);
        wxFont f = GetFont();
        f.SetPointSize(9);
        f.SetWeight(m_primary ? wxFONTWEIGHT_SEMIBOLD : wxFONTWEIGHT_MEDIUM);
        dc.SetFont(f);
        const wxSize tw = dc.GetTextExtent(wxString::FromUTF8(m_label));
        SetMinSize(wxSize(tw.GetWidth() + FromDIP(22), FromDIP(28)));
    }

    void OnPaint(wxPaintEvent &) {
        wxAutoBufferedPaintDC dc(this);
        const auto &theme = m_registry.Active();
        const auto &ui = theme.m_ui;
        const bool is_dark = theme.m_polarity == uyawa::theme::Polarity::DARK;
        const wxSize sz = GetClientSize();

        wxWindow *p = GetParent();
        dc.SetBrush(wxBrush(p != nullptr ? p->GetBackgroundColour() : to_wx_colour(ui.m_surface)));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

        wxColour bg = to_wx_colour(ui.m_surface_elev);
        wxColour fg = to_wx_colour(ui.m_text_primary);
        wxColour border = to_wx_colour(ui.m_border);

        if (m_primary) {
            bg = to_wx_colour(ui.m_accent);
            fg = is_dark ? wxColour(18, 20, 24) : wxColour(255, 255, 255);
            border = bg;
            if (m_hovered) {
                bg = bg.ChangeLightness(is_dark ? 112 : 90);
            }
        } else if (m_danger) {
            fg = is_dark ? wxColour(243, 139, 168) : wxColour(198, 40, 40);
            border = fg;
            if (m_hovered) {
                bg = is_dark ? wxColour(62, 34, 42) : wxColour(252, 232, 235);
            }
        } else if (m_hovered) {
            bg = bg.ChangeLightness(is_dark ? 118 : 94);
        }

        if (!IsEnabled()) {
            fg = to_wx_colour(ui.m_text_muted);
        }

        if (std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc)); gc) {
            gc->SetBrush(wxBrush(bg));
            gc->SetPen(wxPen(border, 1));
            gc->DrawRoundedRectangle(0.5, 0.5, static_cast<double>(sz.GetWidth() - 1),
                                     static_cast<double>(sz.GetHeight() - 1),
                                     static_cast<double>(FromDIP(5)));
        }

        wxFont f = GetFont();
        f.SetPointSize(9);
        f.SetWeight(m_primary ? wxFONTWEIGHT_SEMIBOLD : wxFONTWEIGHT_MEDIUM);
        dc.SetFont(f);
        dc.SetTextForeground(fg);
        const wxSize tw = dc.GetTextExtent(wxString::FromUTF8(m_label));
        dc.DrawText(wxString::FromUTF8(m_label), (sz.GetWidth() - tw.GetWidth()) / 2,
                    (sz.GetHeight() - tw.GetHeight()) / 2);
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    std::string m_label;
    bool m_primary{false};
    bool m_danger{false};
    bool m_hovered{false};
    bool m_pressed{false};
    std::function<void()> m_on_click;
};

/// @brief Custom-painted grouped server list rail (no native GTK selection clash).
class ServerListRail final : public wxPanel {
   public:
    ServerListRail(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                   std::function<void(const std::string &)> on_select)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                  wxBORDER_NONE | wxWANTS_CHARS),
          m_registry(registry),
          m_on_select(std::move(on_select)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &ServerListRail::OnPaint, this);
        Bind(wxEVT_MOTION, &ServerListRail::OnMouseMove, this);
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            if (m_hovered_row != -1) {
                m_hovered_row = -1;
                SetCursor(wxNullCursor);
                Refresh(false);
            }
        });
        Bind(wxEVT_LEFT_DOWN, &ServerListRail::OnClick, this);
        Bind(wxEVT_MOUSEWHEEL, &ServerListRail::OnWheel, this);
        Bind(wxEVT_KEY_DOWN, &ServerListRail::OnKeyDown, this);
    }

    void SetServers(std::vector<uyawa::lsp::LanguageServerStatus> servers,
                    const std::string &filter_text, const std::string &selected_key) {
        m_rows.clear();
        m_selected_key = selected_key;
        const std::string needle = to_lower_copy(filter_text);

        struct GroupDef {
            uyawa::lsp::ServerState m_state;
            const char *m_header;
        };
        constexpr std::array<GroupDef, 5> kGroups{{
            {uyawa::lsp::ServerState::FAILED, "FAILED"},
            {uyawa::lsp::ServerState::RUNNING, "ACTIVE"},
            {uyawa::lsp::ServerState::AVAILABLE, "AVAILABLE"},
            {uyawa::lsp::ServerState::NOT_INSTALLED, "NOT INSTALLED"},
            {uyawa::lsp::ServerState::DISABLED, "DISABLED"},
        }};

        for (const auto &g : kGroups) {
            std::vector<const uyawa::lsp::LanguageServerStatus *> matches;
            for (const auto &s : servers) {
                if (s.m_state != g.m_state) {
                    continue;
                }
                if (!needle.empty()) {
                    const std::string hay = to_lower_copy(
                        s.m_language_name + " " + s.m_binary_name + " " + s.m_file_extensions);
                    if (hay.find(needle) == std::string::npos) {
                        continue;
                    }
                }
                matches.push_back(&s);
            }
            if (matches.empty()) {
                continue;
            }
            m_rows.push_back(Row{true, g.m_header, {}, g.m_state});
            for (const auto *s : matches) {
                m_rows.push_back(Row{false, s->m_language_name, s->m_server_key, s->m_state});
            }
        }
        ClampScroll();
        Refresh(false);
    }

    [[nodiscard]] std::string FirstVisibleServerKey() const {
        for (const auto &r : m_rows) {
            if (!r.m_is_header) {
                return r.m_server_key;
            }
        }
        return {};
    }

   private:
    struct Row {
        bool m_is_header{false};
        std::string m_label;
        std::string m_server_key;
        uyawa::lsp::ServerState m_state{uyawa::lsp::ServerState::NOT_INSTALLED};
    };

    [[nodiscard]] int RowHeight(const Row &r) const {
        return r.m_is_header ? FromDIP(24) : FromDIP(30);
    }

    [[nodiscard]] int TotalHeight() const {
        int h = FromDIP(8);
        for (const auto &r : m_rows) {
            h += RowHeight(r);
        }
        return h + FromDIP(8);
    }

    void ClampScroll() {
        const int max_scroll = std::max(0, TotalHeight() - GetClientSize().GetHeight());
        m_scroll_y = std::clamp(m_scroll_y, 0, max_scroll);
    }

    [[nodiscard]] int HitTestRow(int y) const {
        int cur_y = FromDIP(6) - m_scroll_y;
        for (std::size_t i = 0U; i < m_rows.size(); ++i) {
            const int rh = RowHeight(m_rows[i]);
            if (y >= cur_y && y < cur_y + rh) {
                return m_rows[i].m_is_header ? -1 : static_cast<int>(i);
            }
            cur_y += rh;
        }
        return -1;
    }

    void SelectRelative(int delta) {
        std::vector<int> selectable;
        int cur_pos = -1;
        for (std::size_t i = 0U; i < m_rows.size(); ++i) {
            if (!m_rows[i].m_is_header) {
                if (m_rows[i].m_server_key == m_selected_key) {
                    cur_pos = static_cast<int>(selectable.size());
                }
                selectable.push_back(static_cast<int>(i));
            }
        }
        if (selectable.empty()) {
            return;
        }
        const int next_pos =
            (cur_pos < 0) ? 0
                          : std::clamp(cur_pos + delta, 0, static_cast<int>(selectable.size()) - 1);
        const std::string &next_key =
            m_rows[static_cast<std::size_t>(selectable[static_cast<std::size_t>(next_pos)])]
                .m_server_key;
        if (next_key != m_selected_key) {
            m_selected_key = next_key;
            Refresh(false);
            if (m_on_select) {
                m_on_select(m_selected_key);
            }
        }
    }

    void OnMouseMove(wxMouseEvent &evt) {
        const int hit = HitTestRow(evt.GetPosition().y);
        if (hit != m_hovered_row) {
            m_hovered_row = hit;
            SetCursor(hit >= 0 ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
            Refresh(false);
        }
    }

    void OnClick(wxMouseEvent &evt) {
        SetFocus();
        const int hit = HitTestRow(evt.GetPosition().y);
        if (hit >= 0 && static_cast<std::size_t>(hit) < m_rows.size()) {
            const std::string &key = m_rows[static_cast<std::size_t>(hit)].m_server_key;
            if (key != m_selected_key) {
                m_selected_key = key;
                Refresh(false);
                if (m_on_select) {
                    m_on_select(m_selected_key);
                }
            }
        }
    }

    void OnWheel(wxMouseEvent &evt) {
        m_scroll_y -= (evt.GetWheelRotation() > 0 ? FromDIP(30) : -FromDIP(30));
        ClampScroll();
        Refresh(false);
    }

    void OnKeyDown(wxKeyEvent &evt) {
        if (evt.GetKeyCode() == WXK_DOWN) {
            SelectRelative(+1);
            return;
        }
        if (evt.GetKeyCode() == WXK_UP) {
            SelectRelative(-1);
            return;
        }
        evt.Skip();
    }

    void OnPaint(wxPaintEvent &) {
        wxAutoBufferedPaintDC dc(this);
        const auto &theme = m_registry.Active();
        const auto &ui = theme.m_ui;
        const bool is_dark = theme.m_polarity == uyawa::theme::Polarity::DARK;
        const wxSize sz = GetClientSize();

        dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

        wxFont header_font = GetFont();
        header_font.SetPointSize(8);
        header_font.SetWeight(wxFONTWEIGHT_BOLD);

        wxFont row_font = GetFont();
        row_font.SetPointSize(9);
        row_font.SetWeight(wxFONTWEIGHT_NORMAL);

        wxFont sel_font = row_font;
        sel_font.SetWeight(wxFONTWEIGHT_SEMIBOLD);

        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        int y = FromDIP(6) - m_scroll_y;
        for (std::size_t i = 0U; i < m_rows.size(); ++i) {
            const auto &row = m_rows[i];
            const int rh = RowHeight(row);
            if (y + rh < 0) {
                y += rh;
                continue;
            }
            if (y > sz.GetHeight()) {
                break;
            }

            if (row.m_is_header) {
                dc.SetFont(header_font);
                dc.SetTextForeground(row.m_state == uyawa::lsp::ServerState::FAILED
                                         ? state_accent_colour(row.m_state, ui, is_dark)
                                         : to_wx_colour(ui.m_text_muted));
                dc.DrawText(wxString::FromUTF8(row.m_label), FromDIP(12), y + FromDIP(6));
            } else {
                const bool selected = (row.m_server_key == m_selected_key);
                const bool hovered = (static_cast<int>(i) == m_hovered_row);
                if (gc && (selected || hovered)) {
                    wxColour pill = to_wx_colour(ui.m_surface_elev);
                    if (!selected && hovered) {
                        pill = is_dark ? pill.ChangeLightness(90) : pill.ChangeLightness(104);
                    }
                    gc->SetBrush(wxBrush(pill));
                    gc->SetPen(*wxTRANSPARENT_PEN);
                    gc->DrawRoundedRectangle(
                        static_cast<double>(FromDIP(6)), static_cast<double>(y + FromDIP(2)),
                        static_cast<double>(sz.GetWidth() - FromDIP(12)),
                        static_cast<double>(rh - FromDIP(4)), static_cast<double>(FromDIP(5)));
                    if (selected) {
                        gc->SetBrush(wxBrush(to_wx_colour(ui.m_accent)));
                        gc->DrawRoundedRectangle(static_cast<double>(FromDIP(6)),
                                                 static_cast<double>(y + FromDIP(6)),
                                                 static_cast<double>(FromDIP(3)),
                                                 static_cast<double>(rh - FromDIP(12)), 1.5);
                    }
                }

                // Draw shape + color status glyph (● / ○ / ✕ / – / ⊘)
                const wxColour dot_col = state_accent_colour(row.m_state, ui, is_dark);
                const double cx = static_cast<double>(FromDIP(20));
                const double cy = static_cast<double>(y + rh / 2);
                const double rad = static_cast<double>(FromDIP(4));
                if (gc) {
                    if (row.m_state == uyawa::lsp::ServerState::RUNNING) {
                        gc->SetBrush(wxBrush(dot_col));
                        gc->SetPen(*wxTRANSPARENT_PEN);
                        gc->DrawEllipse(cx - rad, cy - rad, rad * 2.0, rad * 2.0);
                    } else if (row.m_state == uyawa::lsp::ServerState::AVAILABLE) {
                        gc->SetBrush(*wxTRANSPARENT_BRUSH);
                        gc->SetPen(wxPen(dot_col, 2));
                        gc->DrawEllipse(cx - rad, cy - rad, rad * 2.0, rad * 2.0);
                    } else if (row.m_state == uyawa::lsp::ServerState::FAILED) {
                        gc->SetPen(wxPen(dot_col, 2));
                        gc->StrokeLine(cx - rad * 0.8, cy - rad * 0.8, cx + rad * 0.8,
                                       cy + rad * 0.8);
                        gc->StrokeLine(cx + rad * 0.8, cy - rad * 0.8, cx - rad * 0.8,
                                       cy + rad * 0.8);
                    } else if (row.m_state == uyawa::lsp::ServerState::DISABLED) {
                        gc->SetBrush(*wxTRANSPARENT_BRUSH);
                        gc->SetPen(wxPen(dot_col, 1));
                        gc->DrawEllipse(cx - rad, cy - rad, rad * 2.0, rad * 2.0);
                        gc->StrokeLine(cx - rad * 0.7, cy + rad * 0.7, cx + rad * 0.7,
                                       cy - rad * 0.7);
                    } else {
                        gc->SetPen(wxPen(dot_col, 2));
                        gc->StrokeLine(cx - rad, cy, cx + rad, cy);
                    }
                }

                dc.SetFont(selected ? sel_font : row_font);
                const bool dim = (row.m_state == uyawa::lsp::ServerState::NOT_INSTALLED ||
                                  row.m_state == uyawa::lsp::ServerState::DISABLED);
                dc.SetTextForeground((dim && !selected) ? to_wx_colour(ui.m_text_muted)
                                                        : to_wx_colour(ui.m_text_primary));
                const wxSize tw = dc.GetTextExtent(wxString::FromUTF8(row.m_label));
                dc.DrawText(wxString::FromUTF8(row.m_label), FromDIP(32),
                            y + (rh - tw.GetHeight()) / 2);
            }
            y += rh;
        }
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    std::function<void(const std::string &)> m_on_select;
    std::vector<Row> m_rows;
    std::string m_selected_key;
    int m_hovered_row{-1};
    int m_scroll_y{0};
};

[[nodiscard]] std::string compact_server_version(std::string_view raw) {
    if (raw.empty()) {
        return {};
    }
    for (std::size_t i = 0U; i < raw.size(); ++i) {
        if (std::isdigit(static_cast<unsigned char>(raw[i])) != 0) {
            std::size_t j = i;
            bool has_dot = false;
            while (j < raw.size() &&
                   (std::isdigit(static_cast<unsigned char>(raw[j])) != 0 || raw[j] == '.')) {
                if (raw[j] == '.') {
                    has_dot = true;
                }
                ++j;
            }
            if (has_dot && j > i + 2U) {
                return std::string(raw.substr(i, j - i));
            }
        }
    }
    constexpr std::size_t kMaxLen = 18U;
    return raw.size() > kMaxLen ? (std::string(raw.substr(0U, kMaxLen - 1U)) + "…")
                                : std::string(raw);
}

}  // namespace

void show_language_servers_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                                  uyawa::lsp::LspSessionManager &lsp_manager,
                                  std::string_view initial_server_key,
                                  LanguageServerDialogCallbacks callbacks) {
    const auto &theme = registry.Active();
    const auto &ui = theme.m_ui;
    const bool is_dark = theme.m_polarity == uyawa::theme::Polarity::DARK;

    wxDialog dlg(parent, wxID_ANY, "Language Servers — Uyawa", wxDefaultPosition,
                 wxSize(parent->FromDIP(760), parent->FromDIP(520)),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetMinSize(wxSize(dlg.FromDIP(640), dlg.FromDIP(420)));
    const wxFont ui_font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS));
    const wxFont ui_small(wxFontInfo(8.5).Family(wxFONTFAMILY_SWISS));
    const wxFont ui_bold(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS).Bold());
    const wxFont mono_font(wxFontInfo(9.0).Family(wxFONTFAMILY_TELETYPE));
    dlg.SetFont(ui_font);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *root_sizer = new wxBoxSizer(wxVERTICAL);

    // ── Header Bar ────────────────────────────────────────────────────────────
    auto *header_panel =
        new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    header_panel->SetFont(ui_font);
    header_panel->SetBackgroundColour(to_wx_colour(ui.m_surface));
    auto *header_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto *title_col = new wxBoxSizer(wxVERTICAL);
    auto *title_lbl = new wxStaticText(header_panel, wxID_ANY, "Language Servers");
    title_lbl->SetFont(wxFont(wxFontInfo(12.0).Family(wxFONTFAMILY_SWISS).Bold()));
    title_lbl->SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *sub_lbl = new wxStaticText(
        header_panel, wxID_ANY, "Auto-discovered across workspace, PATH && toolchain directories.");
    sub_lbl->SetFont(ui_small);
    sub_lbl->SetForegroundColour(to_wx_colour(ui.m_text_muted));

    title_col->Add(title_lbl, 0, wxBOTTOM, dlg.FromDIP(2));
    title_col->Add(sub_lbl, 0);
    header_sizer->Add(title_col, 1, wxALIGN_CENTER_VERTICAL);

    auto *search_ctrl =
        new wxTextCtrl(header_panel, wxID_ANY, "", wxDefaultPosition, wxSize(dlg.FromDIP(190), -1));
    search_ctrl->SetFont(ui_font);
    search_ctrl->SetHint("Search servers...");
    search_ctrl->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    search_ctrl->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    header_sizer->Add(search_ctrl, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, dlg.FromDIP(12));

    header_panel->SetSizer(header_sizer);
    root_sizer->Add(header_panel, 0, wxEXPAND | wxALL, dlg.FromDIP(12));

    auto make_divider = [&](wxWindow *p, bool vertical) {
        auto *line = new wxPanel(p, wxID_ANY, wxDefaultPosition,
                                 vertical ? wxSize(1, -1) : wxSize(-1, 1), wxBORDER_NONE);
        line->SetBackgroundColour(to_wx_colour(ui.m_border));
        return line;
    };
    root_sizer->Add(make_divider(&dlg, false), 0, wxEXPAND);

    // ── Body (Left Rail + Right Detail Pane) ──────────────────────────────────
    auto *body_sizer = new wxBoxSizer(wxHORIZONTAL);

    std::vector<uyawa::lsp::LanguageServerStatus> servers = lsp_manager.InspectLanguageServers();
    std::string selected_key(initial_server_key);
    bool show_logs = false;
    bool show_other_installs = false;

    auto *detail_panel =
        new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    detail_panel->SetFont(ui_font);
    detail_panel->SetBackgroundColour(to_wx_colour(ui.m_canvas));

    // Right pane widgets
    auto *detail_sizer = new wxBoxSizer(wxVERTICAL);

    auto *d_lang = new wxStaticText(detail_panel, wxID_ANY, "");
    d_lang->SetFont(wxFont(wxFontInfo(13.0).Family(wxFONTFAMILY_SWISS).Bold()));
    d_lang->SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *d_bin = new wxStaticText(detail_panel, wxID_ANY, "");
    d_bin->SetFont(mono_font);
    d_bin->SetForegroundColour(to_wx_colour(ui.m_text_muted));

    auto *d_status = new wxStaticText(detail_panel, wxID_ANY, "");
    d_status->SetFont(ui_bold);

    detail_sizer->Add(d_lang, 0, wxBOTTOM, dlg.FromDIP(2));
    detail_sizer->Add(d_bin, 0, wxBOTTOM, dlg.FromDIP(4));
    detail_sizer->Add(d_status, 0, wxBOTTOM, dlg.FromDIP(10));

    // Error banner (shown when FAILED)
    auto *err_box =
        new wxTextCtrl(detail_panel, wxID_ANY, "", wxDefaultPosition, wxSize(-1, dlg.FromDIP(42)),
                       wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
    err_box->SetFont(mono_font);
    err_box->SetBackgroundColour(is_dark ? wxColour(54, 28, 36) : wxColour(253, 236, 238));
    err_box->SetForegroundColour(is_dark ? wxColour(243, 139, 168) : wxColour(185, 28, 28));
    detail_sizer->Add(err_box, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(10));

    const int label_col_w = dlg.FromDIP(86);

    // Path row
    auto *path_row = new wxBoxSizer(wxHORIZONTAL);
    auto *path_lbl = new wxStaticText(detail_panel, wxID_ANY, "Path");
    path_lbl->SetFont(ui_font);
    path_lbl->SetMinSize(wxSize(label_col_w, -1));
    path_lbl->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    auto *path_val = new wxStaticText(detail_panel, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                      wxST_ELLIPSIZE_MIDDLE);
    path_val->SetFont(mono_font);
    path_val->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    path_row->Add(path_lbl, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(8));
    path_row->Add(path_val, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(8));

    LspPillButton *copy_path_btn = nullptr;
    LspPillButton *browse_path_btn = nullptr;
    LspPillButton *reset_path_btn = nullptr;

    // Files row
    auto *files_row = new wxBoxSizer(wxHORIZONTAL);
    auto *files_lbl = new wxStaticText(detail_panel, wxID_ANY, "Files");
    files_lbl->SetFont(ui_font);
    files_lbl->SetMinSize(wxSize(label_col_w, -1));
    files_lbl->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    auto *files_val = new wxStaticText(detail_panel, wxID_ANY, "");
    files_val->SetFont(mono_font);
    files_val->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    files_row->Add(files_lbl, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(8));
    files_row->Add(files_val, 1, wxALIGN_CENTER_VERTICAL);

    // Workspace health row
    auto *ws_row = new wxBoxSizer(wxHORIZONTAL);
    auto *ws_lbl = new wxStaticText(detail_panel, wxID_ANY, "Workspace");
    ws_lbl->SetFont(ui_font);
    ws_lbl->SetMinSize(wxSize(label_col_w, -1));
    ws_lbl->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    auto *ws_val = new wxStaticText(detail_panel, wxID_ANY, "", wxDefaultPosition, wxDefaultSize,
                                    wxST_ELLIPSIZE_END);
    ws_val->SetFont(ui_font);
    ws_val->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    ws_row->Add(ws_lbl, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(8));
    ws_row->Add(ws_val, 1, wxALIGN_CENTER_VERTICAL);

    // Auto-start checkbox
    auto *autostart_cb = new wxCheckBox(detail_panel, wxID_ANY, "Auto-start for this language");
    autostart_cb->SetFont(ui_font);
    autostart_cb->SetForegroundColour(to_wx_colour(ui.m_text_primary));

    // Action buttons row (for installed / running / failed servers)
    auto *actions_row = new wxBoxSizer(wxHORIZONTAL);
    LspPillButton *start_btn = nullptr;
    LspPillButton *restart_btn = nullptr;
    LspPillButton *stop_btn = nullptr;
    LspPillButton *log_btn = nullptr;

    // Install panel (shown for NOT_INSTALLED)
    auto *install_panel =
        new wxPanel(detail_panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    install_panel->SetBackgroundColour(to_wx_colour(ui.m_surface));
    auto *install_sizer = new wxBoxSizer(wxVERTICAL);
    auto *install_hdr = new wxStaticText(install_panel, wxID_ANY, "Recommended install command");
    install_hdr->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    install_sizer->Add(install_hdr, 0, wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(10));

    auto *install_cmd_ctrl = new wxTextCtrl(install_panel, wxID_ANY, "", wxDefaultPosition,
                                            wxDefaultSize, wxTE_READONLY | wxBORDER_NONE);
    install_cmd_ctrl->SetFont(mono_font);
    install_cmd_ctrl->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    install_cmd_ctrl->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    install_sizer->Add(install_cmd_ctrl, 0, wxEXPAND | wxALL, dlg.FromDIP(10));

    auto *install_btn_row = new wxBoxSizer(wxHORIZONTAL);
    LspPillButton *copy_cmd_btn = nullptr;
    LspPillButton *run_cmd_btn = nullptr;
    LspPillButton *other_opts_btn = nullptr;

    auto *other_opts_ctrl =
        new wxTextCtrl(install_panel, wxID_ANY, "", wxDefaultPosition, wxSize(-1, dlg.FromDIP(58)),
                       wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
    other_opts_ctrl->SetFont(mono_font);
    other_opts_ctrl->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    other_opts_ctrl->SetForegroundColour(to_wx_colour(ui.m_text_muted));

    // Inline Log Viewer drawer
    auto *log_panel =
        new wxPanel(detail_panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    log_panel->SetBackgroundColour(to_wx_colour(ui.m_surface));
    auto *log_sizer = new wxBoxSizer(wxVERTICAL);
    auto *log_hdr_row = new wxBoxSizer(wxHORIZONTAL);
    auto *log_title = new wxStaticText(log_panel, wxID_ANY, "Server Log (stderr & lifecycle)");
    log_title->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    log_hdr_row->Add(log_title, 1, wxALIGN_CENTER_VERTICAL);
    LspPillButton *copy_log_btn = nullptr;

    auto *log_text =
        new wxTextCtrl(log_panel, wxID_ANY, "", wxDefaultPosition, wxSize(-1, dlg.FromDIP(120)),
                       wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
    log_text->SetFont(mono_font);
    log_text->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    log_text->SetForegroundColour(to_wx_colour(ui.m_text_primary));

    ServerListRail *rail = nullptr;

    auto find_selected = [&]() -> const uyawa::lsp::LanguageServerStatus * {
        for (const auto &s : servers) {
            if (s.m_server_key == selected_key) {
                return &s;
            }
        }
        return servers.empty() ? nullptr : &servers.front();
    };

    std::function<void()> refresh_all;

    auto refresh_detail = [&]() {
        const auto *s = find_selected();
        if (s == nullptr) {
            return;
        }
        selected_key = s->m_server_key;

        d_lang->SetLabel(wxString::FromUTF8(s->m_language_name));
        d_bin->SetLabel(wxString::FromUTF8(s->m_binary_name));

        std::string st_line;
        switch (s->m_state) {
            case uyawa::lsp::ServerState::RUNNING: {
                st_line = "● Running";
                if (const std::string ver = compact_server_version(s->m_server_version);
                    !ver.empty()) {
                    st_line += " · " + s->m_binary_name + " " + ver;
                }
                if (s->m_open_doc_count > 0U) {
                    st_line += " · " + std::to_string(s->m_open_doc_count) +
                               (s->m_open_doc_count == 1U ? " file" : " files");
                }
                break;
            }
            case uyawa::lsp::ServerState::FAILED:
                st_line = "✕ Failed";
                break;
            case uyawa::lsp::ServerState::AVAILABLE:
                st_line = "○ Available (starts on file open)";
                break;
            case uyawa::lsp::ServerState::NOT_INSTALLED:
                st_line = "– Not installed";
                break;
            case uyawa::lsp::ServerState::DISABLED:
                st_line = "⊘ Disabled";
                break;
        }
        d_status->SetLabel(wxString::FromUTF8(st_line));
        d_status->SetForegroundColour(state_accent_colour(s->m_state, ui, is_dark));

        const bool has_err =
            (s->m_state == uyawa::lsp::ServerState::FAILED && !s->m_last_error.empty());
        err_box->Show(has_err);
        if (has_err) {
            err_box->SetValue(wxString::FromUTF8(s->m_last_error));
        }

        const std::string display_path =
            s->m_installed ? shorten_home_path(s->m_resolved_path) : "Not found on PATH";
        path_val->SetLabel(wxString::FromUTF8(display_path));
        path_val->SetToolTip(wxString::FromUTF8(s->m_resolved_path));
        copy_path_btn->Show(s->m_installed);
        reset_path_btn->Show(!s->m_custom_path.empty());

        files_val->SetLabel(wxString::FromUTF8(s->m_file_extensions));
        ws_val->SetLabel(wxString::FromUTF8(s->m_workspace_health));
        autostart_cb->SetValue(!s->m_disabled);

        start_btn->Show(s->m_installed && !s->m_running && !s->m_disabled);
        restart_btn->Show(s->m_running);
        stop_btn->Show(s->m_running);
        log_btn->Show(s->m_installed || s->m_state == uyawa::lsp::ServerState::FAILED);
        log_btn->SetLabelText(show_logs ? "Hide log" : "View log");

        const bool show_install = (!s->m_installed && !s->m_disabled);
        install_panel->Show(show_install);
        if (show_install) {
            install_cmd_ctrl->SetValue(wxString::FromUTF8(s->m_install_hint));
            const bool has_others = !s->m_other_install_options.empty();
            other_opts_btn->Show(has_others);
            other_opts_ctrl->Show(has_others && show_other_installs);
            if (has_others) {
                std::string joined;
                for (std::size_t i = 0U; i < s->m_other_install_options.size(); ++i) {
                    if (i > 0U) {
                        joined += "\n";
                    }
                    joined += s->m_other_install_options[i];
                }
                other_opts_ctrl->SetValue(wxString::FromUTF8(joined));
            }
        }

        const bool expand_log = show_logs || (s->m_state == uyawa::lsp::ServerState::FAILED);
        log_panel->Show(expand_log);
        if (expand_log) {
            const auto logs = lsp_manager.ServerLogs(s->m_server_key);
            if (logs.empty()) {
                log_text->SetValue("(No log output captured yet for this server.)");
            } else {
                std::string all;
                for (const auto &line : logs) {
                    all += line + "\n";
                }
                log_text->SetValue(wxString::FromUTF8(all));
                log_text->ShowPosition(log_text->GetLastPosition());
            }
        }

        detail_panel->Layout();
        dlg.Layout();
    };

    // Wire buttons now that lambdas exist
    copy_path_btn = new LspPillButton(detail_panel, registry, "Copy", false, false, [&]() {
        if (const auto *s = find_selected(); s != nullptr && !s->m_resolved_path.empty()) {
            copy_text_to_clipboard(s->m_resolved_path);
            if (callbacks.m_on_toast) {
                callbacks.m_on_toast("Copied server path");
            }
        }
    });
    browse_path_btn = new LspPillButton(detail_panel, registry, "Browse…", false, false, [&]() {
        const auto *s = find_selected();
        if (s == nullptr) {
            return;
        }
        wxFileDialog fd(&dlg, "Select Language Server Executable", "", "", "*",
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
        if (fd.ShowModal() == wxID_OK) {
            const std::string picked = fd.GetPath().utf8_string();
            lsp_manager.SetCustomServerPath(s->m_server_key, picked);
            if (callbacks.m_on_custom_path) {
                callbacks.m_on_custom_path(s->m_server_key, picked);
            }
            refresh_all();
        }
    });
    reset_path_btn = new LspPillButton(detail_panel, registry, "Reset", false, false, [&]() {
        if (const auto *s = find_selected(); s != nullptr) {
            lsp_manager.SetCustomServerPath(s->m_server_key, {});
            if (callbacks.m_on_custom_path) {
                callbacks.m_on_custom_path(s->m_server_key, {});
            }
            refresh_all();
        }
    });
    path_row->Add(copy_path_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(6));
    path_row->Add(browse_path_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(6));
    path_row->Add(reset_path_btn, 0, wxALIGN_CENTER_VERTICAL);

    start_btn = new LspPillButton(detail_panel, registry, "Start", true, false, [&]() {
        if (const auto *s = find_selected(); s != nullptr) {
            const std::string key = s->m_server_key;
            (void)lsp_manager.StartServer(key);
            if (callbacks.m_on_reopen_docs_for_server) {
                callbacks.m_on_reopen_docs_for_server(key);
            }
            refresh_all();
        }
    });
    restart_btn = new LspPillButton(detail_panel, registry, "Restart", false, false, [&]() {
        if (const auto *s = find_selected(); s != nullptr) {
            const std::string key = s->m_server_key;
            (void)lsp_manager.RestartServer(key);
            if (callbacks.m_on_reopen_docs_for_server) {
                callbacks.m_on_reopen_docs_for_server(key);
            }
            refresh_all();
        }
    });
    stop_btn = new LspPillButton(detail_panel, registry, "Stop", false, true, [&]() {
        if (const auto *s = find_selected(); s != nullptr) {
            lsp_manager.StopServer(s->m_server_key);
            refresh_all();
        }
    });
    log_btn = new LspPillButton(detail_panel, registry, "View log", false, false, [&]() {
        show_logs = !show_logs;
        refresh_detail();
    });
    actions_row->Add(start_btn, 0, wxRIGHT, dlg.FromDIP(8));
    actions_row->Add(restart_btn, 0, wxRIGHT, dlg.FromDIP(8));
    actions_row->Add(stop_btn, 0, wxRIGHT, dlg.FromDIP(8));
    actions_row->Add(log_btn, 0);

    copy_cmd_btn = new LspPillButton(install_panel, registry, "Copy", true, false, [&]() {
        if (const auto *s = find_selected(); s != nullptr && !s->m_install_hint.empty()) {
            copy_text_to_clipboard(s->m_install_hint);
            if (callbacks.m_on_toast) {
                callbacks.m_on_toast("Copied install command");
            }
        }
    });
    run_cmd_btn =
        new LspPillButton(install_panel, registry, "Run in Terminal", false, false, [&]() {
            if (const auto *s = find_selected(); s != nullptr && !s->m_install_hint.empty()) {
                if (callbacks.m_on_run_in_terminal) {
                    callbacks.m_on_run_in_terminal(s->m_install_hint);
                }
                dlg.EndModal(wxID_OK);
            }
        });
    other_opts_btn =
        new LspPillButton(install_panel, registry, "Other options ▾", false, false, [&]() {
            show_other_installs = !show_other_installs;
            refresh_detail();
        });
    install_btn_row->Add(copy_cmd_btn, 0, wxRIGHT, dlg.FromDIP(8));
    install_btn_row->Add(run_cmd_btn, 0, wxRIGHT, dlg.FromDIP(8));
    install_btn_row->Add(other_opts_btn, 0);
    install_sizer->Add(install_btn_row, 0, wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(10));
    install_sizer->Add(other_opts_ctrl, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(10));
    install_panel->SetSizer(install_sizer);

    copy_log_btn = new LspPillButton(log_panel, registry, "Copy log", false, false, [&]() {
        copy_text_to_clipboard(log_text->GetValue().utf8_string());
        if (callbacks.m_on_toast) {
            callbacks.m_on_toast("Copied server log");
        }
    });
    log_hdr_row->Add(copy_log_btn, 0);
    log_sizer->Add(log_hdr_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(8));
    log_sizer->Add(log_text, 1, wxEXPAND | wxALL, dlg.FromDIP(8));
    log_panel->SetSizer(log_sizer);

    autostart_cb->Bind(wxEVT_CHECKBOX, [&](wxCommandEvent &evt) {
        if (const auto *s = find_selected(); s != nullptr) {
            const bool disabled = !evt.IsChecked();
            lsp_manager.SetServerDisabled(s->m_server_key, disabled);
            if (callbacks.m_on_toggle_disabled) {
                callbacks.m_on_toggle_disabled(s->m_server_key, disabled);
            }
            refresh_all();
        }
    });

    detail_sizer->Add(path_row, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(8));
    detail_sizer->Add(files_row, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(6));
    detail_sizer->Add(ws_row, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(10));
    detail_sizer->Add(autostart_cb, 0, wxBOTTOM, dlg.FromDIP(12));
    detail_sizer->Add(actions_row, 0, wxBOTTOM, dlg.FromDIP(12));
    detail_sizer->Add(install_panel, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(10));
    detail_sizer->Add(log_panel, 1, wxEXPAND);

    auto *detail_pad = new wxBoxSizer(wxVERTICAL);
    detail_pad->Add(detail_sizer, 1, wxEXPAND | wxALL, dlg.FromDIP(16));
    detail_panel->SetSizer(detail_pad);

    rail = new ServerListRail(&dlg, registry, [&](const std::string &key) {
        selected_key = key;
        show_other_installs = false;
        refresh_detail();
    });
    rail->SetMinSize(wxSize(dlg.FromDIP(215), -1));

    refresh_all = [&]() {
        servers = lsp_manager.InspectLanguageServers();
        const std::string query = search_ctrl->GetValue().utf8_string();
        if (selected_key.empty()) {
            // Default to first Failed, then Running, then Available.
            for (const auto st :
                 {uyawa::lsp::ServerState::FAILED, uyawa::lsp::ServerState::RUNNING,
                  uyawa::lsp::ServerState::AVAILABLE, uyawa::lsp::ServerState::NOT_INSTALLED}) {
                for (const auto &s : servers) {
                    if (s.m_state == st) {
                        selected_key = s.m_server_key;
                        break;
                    }
                }
                if (!selected_key.empty()) {
                    break;
                }
            }
        }
        rail->SetServers(servers, query, selected_key);
        const std::string first_vis = rail->FirstVisibleServerKey();
        if (!first_vis.empty() && !query.empty()) {
            bool sel_visible = false;
            for (const auto &s : servers) {
                if (s.m_server_key == selected_key) {
                    const std::string hay = to_lower_copy(
                        s.m_language_name + " " + s.m_binary_name + " " + s.m_file_extensions);
                    sel_visible = hay.find(to_lower_copy(query)) != std::string::npos;
                }
            }
            if (!sel_visible) {
                selected_key = first_vis;
                rail->SetServers(servers, query, selected_key);
            }
        }
        refresh_detail();
    };

    search_ctrl->Bind(wxEVT_TEXT, [&](wxCommandEvent &) { refresh_all(); });

    body_sizer->Add(rail, 0, wxEXPAND);
    body_sizer->Add(make_divider(&dlg, true), 0, wxEXPAND);
    body_sizer->Add(detail_panel, 1, wxEXPAND);
    root_sizer->Add(body_sizer, 1, wxEXPAND);

    // ── Footer Bar ────────────────────────────────────────────────────────────
    root_sizer->Add(make_divider(&dlg, false), 0, wxEXPAND);
    auto *footer_panel =
        new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    footer_panel->SetBackgroundColour(to_wx_colour(ui.m_surface));
    auto *footer_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto *rescan_btn =
        new LspPillButton(footer_panel, registry, "Rescan PATH", false, false, [&]() {
            lsp_manager.RescanServers();
            refresh_all();
            if (callbacks.m_on_toast) {
                std::size_t found = 0U;
                for (const auto &s : servers) {
                    if (s.m_installed) {
                        ++found;
                    }
                }
                callbacks.m_on_toast("Found " + std::to_string(found) + " language server(s)");
            }
        });
    auto *close_btn = new LspPillButton(footer_panel, registry, "Close", false, false,
                                        [&]() { dlg.EndModal(wxID_OK); });

    footer_sizer->Add(rescan_btn, 0, wxALIGN_CENTER_VERTICAL);
    footer_sizer->AddStretchSpacer(1);
    footer_sizer->Add(close_btn, 0, wxALIGN_CENTER_VERTICAL);
    footer_panel->SetSizer(footer_sizer);
    root_sizer->Add(footer_panel, 0, wxEXPAND | wxALL, dlg.FromDIP(10));

    dlg.SetSizer(root_sizer);
    refresh_all();
    rail->SetFocus();
    dlg.CentreOnParent();
    (void)dlg.ShowModal();
}

}  // namespace uyawa::ui
