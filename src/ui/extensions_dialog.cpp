// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/extensions_dialog.cpp
// Purpose:     Master-detail MDL v2.0 Plugins & Extensions Manager dialog
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/extensions_dialog.hpp"

#include <wx/clipbrd.h>
#include <wx/dcbuffer.h>
#include <wx/dialog.h>
#include <wx/filedlg.h>
#include <wx/graphics.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "uyawa/ui/mdl_dialogs.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

enum class PluginState : std::uint8_t {
    FAILED = 0,
    ACTIVE = 1,
    DISABLED = 2,
};

struct PluginItem {
    std::string m_id;
    std::string m_display_name;
    std::string m_semver;
    std::string m_description;
    std::filesystem::path m_entry_path;
    uyawa::plugin::PluginKind m_kind{uyawa::plugin::PluginKind::NATIVE_C_ABI};
    PluginState m_state{PluginState::DISABLED};
    std::string m_failure_reason;
    bool m_is_bundled{false};
};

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

[[nodiscard]] wxColour plugin_state_colour(PluginState state, const uyawa::theme::UiPalette &ui,
                                           bool is_dark) noexcept {
    switch (state) {
        case PluginState::FAILED:
            return is_dark ? wxColour(243, 139, 168) : wxColour(204, 41, 61);
        case PluginState::ACTIVE:
            return is_dark ? wxColour(115, 218, 145) : wxColour(30, 142, 62);
        case PluginState::DISABLED:
            return to_wx_colour(ui.m_text_muted);
    }
    return to_wx_colour(ui.m_text_muted);
}

[[nodiscard]] std::string kind_label(uyawa::plugin::PluginKind kind) {
    switch (kind) {
        case uyawa::plugin::PluginKind::NATIVE_C_ABI:
            return "Native C-ABI (v1)";
        case uyawa::plugin::PluginKind::WASM_WASI:
            return "WASM / WASI";
        case uyawa::plugin::PluginKind::DECLARATIVE_PACK:
            return "Declarative Pack";
    }
    return "Extension";
}

class PluginPillButton final : public wxPanel {
   public:
    PluginPillButton(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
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

        Bind(wxEVT_PAINT, &PluginPillButton::OnPaint, this);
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
        SetMinSize(wxSize(tw.GetWidth() + FromDIP(20), FromDIP(28)));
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
            fg = to_wx_colour(ui.m_on_accent);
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

class PluginListRail final : public wxPanel {
   public:
    PluginListRail(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                   std::function<void(const std::string &)> on_select)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                  wxBORDER_NONE | wxWANTS_CHARS),
          m_registry(registry),
          m_on_select(std::move(on_select)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &PluginListRail::OnPaint, this);
        Bind(wxEVT_MOTION, &PluginListRail::OnMouseMove, this);
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            if (m_hovered_row != -1) {
                m_hovered_row = -1;
                SetCursor(wxNullCursor);
                Refresh(false);
            }
        });
        Bind(wxEVT_LEFT_DOWN, &PluginListRail::OnClick, this);
        Bind(wxEVT_MOUSEWHEEL, &PluginListRail::OnWheel, this);
        Bind(wxEVT_KEY_DOWN, &PluginListRail::OnKeyDown, this);
    }

    void SetItems(const std::vector<PluginItem> &items, const std::string &filter_text,
                  const std::string &selected_id) {
        m_rows.clear();
        m_selected_id = selected_id;
        const std::string needle = to_lower_copy(filter_text);

        struct GroupDef {
            PluginState m_state;
            const char *m_header;
        };
        constexpr std::array<GroupDef, 3> kGroups{{
            {PluginState::FAILED, "FAILED"},
            {PluginState::ACTIVE, "ACTIVE"},
            {PluginState::DISABLED, "DISABLED"},
        }};

        for (const auto &g : kGroups) {
            std::vector<const PluginItem *> matches;
            for (const auto &it : items) {
                if (it.m_state != g.m_state) {
                    continue;
                }
                if (!needle.empty()) {
                    const std::string hay =
                        to_lower_copy(it.m_display_name + " " + it.m_id + " " + it.m_description);
                    if (hay.find(needle) == std::string::npos) {
                        continue;
                    }
                }
                matches.push_back(&it);
            }
            if (matches.empty()) {
                continue;
            }
            m_rows.push_back(Row{true, g.m_header, {}, g.m_state});
            for (const auto *it : matches) {
                m_rows.push_back(Row{false, it->m_display_name, it->m_id, it->m_state});
            }
        }
        ClampScroll();
        Refresh(false);
    }

    [[nodiscard]] std::string FirstVisibleId() const {
        for (const auto &r : m_rows) {
            if (!r.m_is_header) {
                return r.m_id;
            }
        }
        return {};
    }

   private:
    struct Row {
        bool m_is_header{false};
        std::string m_label;
        std::string m_id;
        PluginState m_state{PluginState::ACTIVE};
    };

    [[nodiscard]] int RowHeight(const Row &r) const {
        return r.m_is_header ? FromDIP(24) : FromDIP(32);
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
                if (m_rows[i].m_id == m_selected_id) {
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
        const std::string &next_id =
            m_rows[static_cast<std::size_t>(selectable[static_cast<std::size_t>(next_pos)])].m_id;
        if (next_id != m_selected_id) {
            m_selected_id = next_id;
            Refresh(false);
            if (m_on_select) {
                m_on_select(m_selected_id);
            }
        }
    }

    void OnMouseMove(wxMouseEvent &evt) {
        const int hit = HitTestRow(evt.GetPosition().y);
        if (hit != m_hovered_row) {
            m_hovered_row = hit;
            SetCursor(hit >= 0 ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
            if (hit >= 0 && static_cast<std::size_t>(hit) < m_rows.size()) {
                SetToolTip(wxString::FromUTF8(m_rows[static_cast<std::size_t>(hit)].m_label));
            } else {
                UnsetToolTip();
            }
            Refresh(false);
        }
    }

    void OnClick(wxMouseEvent &evt) {
        SetFocus();
        const int hit = HitTestRow(evt.GetPosition().y);
        if (hit >= 0 && static_cast<std::size_t>(hit) < m_rows.size()) {
            const std::string &id = m_rows[static_cast<std::size_t>(hit)].m_id;
            if (id != m_selected_id) {
                m_selected_id = id;
                Refresh(false);
                if (m_on_select) {
                    m_on_select(m_selected_id);
                }
            }
        }
    }

    void OnWheel(wxMouseEvent &evt) {
        m_scroll_y -= (evt.GetWheelRotation() > 0 ? FromDIP(32) : -FromDIP(32));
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
                dc.SetTextForeground(row.m_state == PluginState::FAILED
                                         ? plugin_state_colour(row.m_state, ui, is_dark)
                                         : to_wx_colour(ui.m_text_muted));
                dc.DrawText(wxString::FromUTF8(row.m_label), FromDIP(12), y + FromDIP(6));
            } else {
                const bool selected = (row.m_id == m_selected_id);
                const bool hovered = (static_cast<int>(i) == m_hovered_row);
                if (gc && (selected || hovered)) {
                    wxColour pill = selected ? to_wx_colour(ui.m_selection_bg)
                                             : to_wx_colour(ui.m_surface_elev);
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

                const wxColour dot_col = plugin_state_colour(row.m_state, ui, is_dark);
                const double cx = static_cast<double>(FromDIP(20));
                const double cy = static_cast<double>(y + rh / 2);
                const double rad = static_cast<double>(FromDIP(4));
                if (gc) {
                    if (row.m_state == PluginState::ACTIVE) {
                        gc->SetBrush(wxBrush(dot_col));
                        gc->SetPen(*wxTRANSPARENT_PEN);
                        gc->DrawEllipse(cx - rad, cy - rad, rad * 2.0, rad * 2.0);
                    } else if (row.m_state == PluginState::FAILED) {
                        gc->SetPen(wxPen(dot_col, 2));
                        gc->StrokeLine(cx - rad * 0.8, cy - rad * 0.8, cx + rad * 0.8,
                                       cy + rad * 0.8);
                        gc->StrokeLine(cx + rad * 0.8, cy - rad * 0.8, cx - rad * 0.8,
                                       cy + rad * 0.8);
                    } else {
                        gc->SetBrush(*wxTRANSPARENT_BRUSH);
                        gc->SetPen(wxPen(dot_col, 1));
                        gc->DrawEllipse(cx - rad, cy - rad, rad * 2.0, rad * 2.0);
                        gc->StrokeLine(cx - rad * 0.7, cy + rad * 0.7, cx + rad * 0.7,
                                       cy - rad * 0.7);
                    }
                }

                // Ellipsized plugin name (group header + icon communicate state cleanly)
                dc.SetFont(selected ? sel_font : row_font);
                const bool dim = (row.m_state == PluginState::DISABLED);
                dc.SetTextForeground((dim && !selected) ? to_wx_colour(ui.m_text_muted)
                                                        : to_wx_colour(ui.m_text_primary));
                const int max_name_w = std::max(FromDIP(60), sz.GetWidth() - FromDIP(44));
                const wxString elided =
                    wxControl::Ellipsize(wxString::FromUTF8(row.m_label), dc, wxELLIPSIZE_END,
                                         max_name_w, wxELLIPSIZE_FLAGS_NONE);
                const wxSize tw = dc.GetTextExtent(elided);
                dc.DrawText(elided, FromDIP(32), y + (rh - tw.GetHeight()) / 2);
            }
            y += rh;
        }
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    std::function<void(const std::string &)> m_on_select;
    std::vector<Row> m_rows;
    std::string m_selected_id;
    int m_hovered_row{-1};
    int m_scroll_y{0};
};

}  // namespace

void show_extensions_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                            uyawa::plugin::PluginHost &host,
                            const std::filesystem::path &user_plugins_dir,
                            const std::filesystem::path &bundled_plugins_dir,
                            const std::vector<std::string> &disabled_plugins, bool safe_mode,
                            ExtensionsDialogCallbacks callbacks) {
    const auto &theme = registry.Active();
    const auto &ui = theme.m_ui;
    const bool is_dark = theme.m_polarity == uyawa::theme::Polarity::DARK;

    wxDialog dlg(parent, wxID_ANY, "Plugins — Uyawa", wxDefaultPosition,
                 wxSize(parent->FromDIP(760), parent->FromDIP(500)),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetMinSize(wxSize(dlg.FromDIP(640), dlg.FromDIP(400)));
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
    auto *title_lbl = new wxStaticText(header_panel, wxID_ANY, "Plugins");
    title_lbl->SetFont(wxFont(wxFontInfo(12.0).Family(wxFONTFAMILY_SWISS).Bold()));
    title_lbl->SetForegroundColour(to_wx_colour(ui.m_text_primary));

    const std::string sub_text =
        safe_mode ? "Safe Mode active (--safe-mode) — plugins are paused for this session."
                  : ("User plugins: " + (user_plugins_dir.empty()
                                             ? "~/.config/uyawa/plugins"
                                             : shorten_home_path(user_plugins_dir.string())));
    auto *sub_lbl = new wxStaticText(header_panel, wxID_ANY, wxString::FromUTF8(sub_text));
    sub_lbl->SetFont(ui_small);
    sub_lbl->SetForegroundColour(safe_mode ? plugin_state_colour(PluginState::FAILED, ui, is_dark)
                                           : to_wx_colour(ui.m_text_muted));

    title_col->Add(title_lbl, 0, wxBOTTOM, dlg.FromDIP(2));
    title_col->Add(sub_lbl, 0);
    header_sizer->Add(title_col, 1, wxALIGN_CENTER_VERTICAL);

    auto *search_ctrl =
        new wxTextCtrl(header_panel, wxID_ANY, "", wxDefaultPosition, wxSize(dlg.FromDIP(190), -1));
    search_ctrl->SetFont(ui_font);
    search_ctrl->SetHint("Search plugins...");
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

    std::unordered_set<std::string> disabled_set(disabled_plugins.begin(), disabled_plugins.end());
    std::vector<PluginItem> items;
    std::string selected_id;
    bool show_logs = false;
    bool show_tech = false;

    auto *detail_panel =
        new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    detail_panel->SetFont(ui_font);
    detail_panel->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    auto *detail_sizer = new wxBoxSizer(wxVERTICAL);

    auto *d_name = new wxStaticText(detail_panel, wxID_ANY, "");
    d_name->SetFont(wxFont(wxFontInfo(13.0).Family(wxFONTFAMILY_SWISS).Bold()));
    d_name->SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *d_meta = new wxStaticText(detail_panel, wxID_ANY, "");
    d_meta->SetFont(ui_small);
    d_meta->SetForegroundColour(to_wx_colour(ui.m_text_muted));

    auto *d_status = new wxStaticText(detail_panel, wxID_ANY, "");
    d_status->SetFont(ui_bold);

    auto *d_desc = new wxStaticText(detail_panel, wxID_ANY, "");
    d_desc->SetFont(ui_font);
    d_desc->SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *err_box =
        new wxTextCtrl(detail_panel, wxID_ANY, "", wxDefaultPosition, wxSize(-1, dlg.FromDIP(48)),
                       wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
    err_box->SetFont(mono_font);
    err_box->SetBackgroundColour(is_dark ? wxColour(54, 28, 36) : wxColour(253, 236, 238));
    err_box->SetForegroundColour(is_dark ? wxColour(243, 139, 168) : wxColour(185, 28, 28));

    auto *actions_row = new wxBoxSizer(wxHORIZONTAL);
    PluginPillButton *toggle_btn = nullptr;
    PluginPillButton *log_btn = nullptr;
    PluginPillButton *remove_btn = nullptr;

    // Collapsible technical details (ABI, path, commands)
    PluginPillButton *tech_toggle_btn = nullptr;
    auto *tech_box =
        new wxTextCtrl(detail_panel, wxID_ANY, "", wxDefaultPosition, wxSize(-1, dlg.FromDIP(72)),
                       wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
    tech_box->SetFont(mono_font);
    tech_box->SetBackgroundColour(to_wx_colour(ui.m_surface));
    tech_box->SetForegroundColour(to_wx_colour(ui.m_text_muted));

    // Inline Log Viewer drawer
    auto *log_panel =
        new wxPanel(detail_panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    log_panel->SetBackgroundColour(to_wx_colour(ui.m_surface));
    auto *log_sizer = new wxBoxSizer(wxVERTICAL);
    auto *log_hdr_row = new wxBoxSizer(wxHORIZONTAL);
    auto *log_title = new wxStaticText(log_panel, wxID_ANY, "Plugin Host Log");
    log_title->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    log_hdr_row->Add(log_title, 1, wxALIGN_CENTER_VERTICAL);
    PluginPillButton *copy_log_btn = nullptr;

    auto *log_text =
        new wxTextCtrl(log_panel, wxID_ANY, "", wxDefaultPosition, wxSize(-1, dlg.FromDIP(115)),
                       wxTE_MULTILINE | wxTE_READONLY | wxBORDER_NONE);
    log_text->SetFont(mono_font);
    log_text->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    log_text->SetForegroundColour(to_wx_colour(ui.m_text_primary));

    PluginListRail *rail = nullptr;

    auto rebuild_items = [&]() {
        items.clear();
        std::unordered_set<std::string> seen_ids;

        // 1. Failed loads first
        for (const auto &f : host.FailedLoads()) {
            PluginItem it;
            it.m_id = f.m_id;
            it.m_display_name = f.m_display_name;
            it.m_entry_path = f.m_entry_path;
            it.m_state = PluginState::FAILED;
            it.m_failure_reason = f.m_reason;
            seen_ids.insert(it.m_id);
            items.push_back(std::move(it));
        }

        // 2. Loaded (active) plugins
        for (const auto &p : host.LoadedPlugins()) {
            PluginItem it;
            it.m_id = p.m_id;
            it.m_display_name = p.m_display_name;
            it.m_semver = p.m_semver;
            it.m_description = p.m_description;
            it.m_entry_path = p.m_entry_path;
            it.m_kind = p.m_kind;
            it.m_state = PluginState::ACTIVE;
            it.m_is_bundled = !bundled_plugins_dir.empty() &&
                              p.m_entry_path.string().starts_with(bundled_plugins_dir.string());
            seen_ids.insert(it.m_id);
            items.push_back(std::move(it));
        }

        // 3. Discovered but unloaded / disabled plugins from user & bundled dirs
        auto add_discovered = [&](const std::filesystem::path &dir, bool is_bundled) {
            for (const auto &d : host.DiscoverManifests(dir)) {
                if (seen_ids.contains(d.m_id)) {
                    // Enrich description on loaded item if missing
                    for (auto &existing : items) {
                        if (existing.m_id == d.m_id && existing.m_description.empty() &&
                            !d.m_description.empty()) {
                            existing.m_description = d.m_description;
                        }
                    }
                    continue;
                }
                PluginItem it;
                it.m_id = d.m_id;
                it.m_display_name = d.m_display_name;
                it.m_semver = d.m_semver;
                it.m_description = d.m_description;
                it.m_entry_path = d.m_entry_path;
                it.m_kind = d.m_kind;
                it.m_state = PluginState::DISABLED;
                it.m_is_bundled = is_bundled;
                seen_ids.insert(it.m_id);
                items.push_back(std::move(it));
            }
        };
        add_discovered(user_plugins_dir, false);
        if (!bundled_plugins_dir.empty() && bundled_plugins_dir != user_plugins_dir) {
            add_discovered(bundled_plugins_dir, true);
        }
    };

    auto find_selected = [&]() -> const PluginItem * {
        for (const auto &it : items) {
            if (it.m_id == selected_id) {
                return &it;
            }
        }
        return items.empty() ? nullptr : &items.front();
    };

    std::function<void()> refresh_all;

    auto refresh_detail = [&]() {
        const auto *it = find_selected();
        if (it == nullptr) {
            d_name->SetLabel("No plugins installed");
            d_meta->SetLabel("");
            d_status->SetLabel("");
            d_desc->SetLabel(
                "Drop plugin folders into your plugins directory or click 'Install from file…' "
                "below.");
            d_desc->Wrap(dlg.FromDIP(420));
            err_box->Hide();
            toggle_btn->Hide();
            log_btn->Hide();
            remove_btn->Hide();
            tech_toggle_btn->Hide();
            tech_box->Hide();
            log_panel->Hide();
            detail_panel->Layout();
            return;
        }
        selected_id = it->m_id;

        d_name->SetLabel(wxString::FromUTF8(it->m_display_name));
        const std::string meta = (it->m_semver.empty() ? "" : (it->m_semver + " · ")) + it->m_id +
                                 (it->m_is_bundled ? " · Built-in" : "");
        d_meta->SetLabel(wxString::FromUTF8(meta));

        const char *st_text =
            (it->m_state == PluginState::ACTIVE)
                ? "● Active"
                : (it->m_state == PluginState::FAILED ? "✕ Failed to load" : "⊘ Disabled");
        d_status->SetLabel(wxString::FromUTF8(st_text));
        d_status->SetForegroundColour(plugin_state_colour(it->m_state, ui, is_dark));

        const std::string desc = it->m_description.empty()
                                     ? "Native Uyawa extension registered with the plugin host."
                                     : it->m_description;
        d_desc->SetLabel(wxString::FromUTF8(desc));
        d_desc->Wrap(dlg.FromDIP(420));

        const bool has_err = (it->m_state == PluginState::FAILED && !it->m_failure_reason.empty());
        err_box->Show(has_err);
        if (has_err) {
            err_box->SetValue(wxString::FromUTF8(it->m_failure_reason));
        }

        toggle_btn->Show(it->m_state != PluginState::FAILED);
        toggle_btn->SetLabelText(it->m_state == PluginState::ACTIVE ? "Disable" : "Enable");
        log_btn->Show(true);
        log_btn->SetLabelText(show_logs ? "Hide log" : "View log");
        remove_btn->Show(!it->m_is_bundled && !it->m_entry_path.empty());

        tech_toggle_btn->Show(true);
        tech_toggle_btn->SetLabelText(show_tech ? "▾ Technical details" : "▸ Technical details");
        tech_box->Show(show_tech);
        if (show_tech) {
            std::string cmds;
            for (const auto &c : host.RegisteredCommands()) {
                if (c.m_owner_plugin_id == it->m_id) {
                    if (!cmds.empty()) {
                        cmds += ", ";
                    }
                    cmds += c.m_command_id;
                }
            }
            const std::string tech = "Runtime:  " + kind_label(it->m_kind) +
                                     "\nPath:     " + shorten_home_path(it->m_entry_path.string()) +
                                     (cmds.empty() ? "" : ("\nCommands: " + cmds));
            tech_box->SetValue(wxString::FromUTF8(tech));
        }

        const bool expand_log = show_logs || (it->m_state == PluginState::FAILED);
        log_panel->Show(expand_log);
        if (expand_log) {
            const auto &logs = host.Logs();
            if (logs.empty()) {
                log_text->SetValue("(No plugin log entries yet.)");
            } else {
                std::string all;
                for (const auto &e : logs) {
                    all += e.m_message + "\n";
                }
                log_text->SetValue(wxString::FromUTF8(all));
                log_text->ShowPosition(log_text->GetLastPosition());
            }
        }

        detail_panel->Layout();
        dlg.Layout();
    };

    toggle_btn = new PluginPillButton(detail_panel, registry, "Disable", false, false, [&]() {
        const auto *it = find_selected();
        if (it == nullptr) {
            return;
        }
        const std::string pid = it->m_id;
        const std::filesystem::path entry = it->m_entry_path;
        if (it->m_state == PluginState::ACTIVE) {
            (void)host.UnloadPlugin(pid);
            disabled_set.insert(pid);
            if (callbacks.m_on_toggle_disabled) {
                callbacks.m_on_toggle_disabled(pid, true);
            }
            if (callbacks.m_on_toast) {
                callbacks.m_on_toast("Disabled plugin: " + it->m_display_name);
            }
        } else {
            if (!entry.empty()) {
                const auto res = host.LoadNativePlugin(entry);
                if (res.has_value()) {
                    disabled_set.erase(pid);
                    if (callbacks.m_on_toggle_disabled) {
                        callbacks.m_on_toggle_disabled(pid, false);
                    }
                    if (callbacks.m_on_toast) {
                        callbacks.m_on_toast("Enabled plugin: " + it->m_display_name);
                    }
                }
            }
        }
        refresh_all();
    });

    log_btn = new PluginPillButton(detail_panel, registry, "View log", false, false, [&]() {
        show_logs = !show_logs;
        refresh_detail();
    });

    remove_btn = new PluginPillButton(detail_panel, registry, "Remove", false, true, [&]() {
        const auto *it = find_selected();
        if (it == nullptr || it->m_is_bundled || it->m_entry_path.empty()) {
            return;
        }
        const bool ok = show_mdl_confirm_dialog(
            &dlg, registry, "Remove Plugin", "Unload and remove \"" + it->m_display_name + "\"?",
            shorten_home_path(it->m_entry_path.string()), "Remove", "Cancel", true);
        if (!ok) {
            return;
        }
        const std::string pid = it->m_id;
        const std::filesystem::path entry = it->m_entry_path;
        (void)host.UnloadPlugin(pid);
        host.ClearFailedLoad(entry);
        std::error_code ec;
        std::filesystem::remove(entry, ec);
        if (callbacks.m_on_toast) {
            callbacks.m_on_toast("Removed plugin: " + it->m_display_name);
        }
        selected_id.clear();
        refresh_all();
    });

    actions_row->Add(toggle_btn, 0, wxRIGHT, dlg.FromDIP(8));
    actions_row->Add(log_btn, 0, wxRIGHT, dlg.FromDIP(8));
    actions_row->Add(remove_btn, 0);

    tech_toggle_btn =
        new PluginPillButton(detail_panel, registry, "▸ Technical details", false, false, [&]() {
            show_tech = !show_tech;
            refresh_detail();
        });

    copy_log_btn = new PluginPillButton(log_panel, registry, "Copy log", false, false, [&]() {
        copy_text_to_clipboard(log_text->GetValue().utf8_string());
        if (callbacks.m_on_toast) {
            callbacks.m_on_toast("Copied plugin log");
        }
    });
    log_hdr_row->Add(copy_log_btn, 0);
    log_sizer->Add(log_hdr_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(8));
    log_sizer->Add(log_text, 1, wxEXPAND | wxALL, dlg.FromDIP(8));
    log_panel->SetSizer(log_sizer);

    detail_sizer->Add(d_name, 0, wxBOTTOM, dlg.FromDIP(2));
    detail_sizer->Add(d_meta, 0, wxBOTTOM, dlg.FromDIP(4));
    detail_sizer->Add(d_status, 0, wxBOTTOM, dlg.FromDIP(10));
    detail_sizer->Add(d_desc, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(12));
    detail_sizer->Add(err_box, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(10));
    detail_sizer->Add(actions_row, 0, wxBOTTOM, dlg.FromDIP(12));
    detail_sizer->Add(tech_toggle_btn, 0, wxBOTTOM, dlg.FromDIP(6));
    detail_sizer->Add(tech_box, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(10));
    detail_sizer->Add(log_panel, 1, wxEXPAND);

    auto *detail_pad = new wxBoxSizer(wxVERTICAL);
    detail_pad->Add(detail_sizer, 1, wxEXPAND | wxALL, dlg.FromDIP(16));
    detail_panel->SetSizer(detail_pad);

    rail = new PluginListRail(&dlg, registry, [&](const std::string &id) {
        selected_id = id;
        refresh_detail();
    });
    rail->SetMinSize(wxSize(dlg.FromDIP(248), -1));

    refresh_all = [&]() {
        rebuild_items();
        const std::string query = search_ctrl->GetValue().utf8_string();
        if (selected_id.empty() && !items.empty()) {
            selected_id = items.front().m_id;
        }
        rail->SetItems(items, query, selected_id);
        const std::string first_vis = rail->FirstVisibleId();
        if (!first_vis.empty() && !query.empty()) {
            selected_id = first_vis;
            rail->SetItems(items, query, selected_id);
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

    auto *install_btn =
        new PluginPillButton(footer_panel, registry, "Install from file…", false, false, [&]() {
#ifdef _WIN32
            const char *wild = "Uyawa Native Plugins (*.dll)|*.dll|All files (*.*)|*.*";
#else
            const char *wild = "Uyawa Native Plugins (*.so)|*.so|All files (*.*)|*.*";
#endif
            wxFileDialog fd(&dlg, "Install Native Uyawa Plugin",
                            wxString::FromUTF8(user_plugins_dir.string()), "", wild,
                            wxFD_OPEN | wxFD_FILE_MUST_EXIST);
            if (fd.ShowModal() != wxID_OK) {
                return;
            }
            const std::filesystem::path picked(fd.GetPath().utf8_string());
            const bool trusted = show_mdl_confirm_dialog(
                &dlg, registry, "Load Native Plugin?",
                "Native plugins run with Uyawa's full system permissions. Only load plugins from "
                "sources you trust. (Start with 'uyawa --safe-mode' to bypass plugins.)",
                picked.string(), "Load Plugin", "Cancel", false);
            if (!trusted) {
                return;
            }
            const auto res = host.LoadNativePlugin(picked);
            if (res.has_value()) {
                selected_id = res->m_id;
                if (callbacks.m_on_toast) {
                    callbacks.m_on_toast("Loaded plugin: " + res->m_display_name);
                }
            } else {
                selected_id = picked.stem().string();
            }
            refresh_all();
        });

    auto *open_dir_btn =
        new PluginPillButton(footer_panel, registry, "Open folder", false, false, [&]() {
            if (!user_plugins_dir.empty()) {
                std::error_code ec;
                std::filesystem::create_directories(user_plugins_dir, ec);
                wxLaunchDefaultApplication(wxString::FromUTF8(user_plugins_dir.string()));
            }
        });

    auto *close_btn = new PluginPillButton(footer_panel, registry, "Close", false, false,
                                           [&]() { dlg.EndModal(wxID_OK); });

    footer_sizer->Add(install_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(8));
    footer_sizer->Add(open_dir_btn, 0, wxALIGN_CENTER_VERTICAL);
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
