// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/about_dialog.cpp
// Purpose:     About, Shortcuts & License dialogs
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/about_dialog.hpp"

#include <wx/dcbuffer.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "uyawa/ui/icon_library.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

constexpr std::string_view kApache20Summary =
    "Apache License\n"
    "Version 2.0, January 2004\n"
    "http://www.apache.org/licenses/\n\n"
    "Copyright (c) 2026 Magpiny. All rights reserved.\n\n"
    "Licensed under the Apache License, Version 2.0 (the \"License\");\n"
    "you may not use this file except in compliance with the License.\n"
    "You may obtain a copy of the License at\n\n"
    "    http://www.apache.org/licenses/LICENSE-2.0\n\n"
    "Unless required by applicable law or agreed to in writing, software\n"
    "distributed under the License is distributed on an \"AS IS\" BASIS,\n"
    "WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.\n"
    "See the License for the specific language governing permissions and\n"
    "limitations under the License.\n";

[[nodiscard]] std::string load_license_text() {
    std::error_code ec;
    const auto local_license = std::filesystem::current_path(ec) / "LICENSE";
    if (!ec && std::filesystem::is_regular_file(local_license, ec)) {
        std::ifstream ifs(local_license);
        if (ifs) {
            std::ostringstream oss;
            oss << ifs.rdbuf();
            if (!oss.str().empty()) {
                return oss.str();
            }
        }
    }
    return std::string(kApache20Summary);
}

/// @brief Custom owner-drawn MDL v2.0 rounded button with hand cursor & Tulivu styling.
class MdlActionButton final : public wxPanel {
   public:
    MdlActionButton(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                    std::string label, bool primary, std::function<void()> on_click)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(&registry),
          m_label(std::move(label)),
          m_primary(primary),
          m_on_click(std::move(on_click)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetCursor(wxCursor(wxCURSOR_HAND));
        wxClientDC dc(this);
        wxFont f(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS).Bold());
        dc.SetFont(f);
        const wxSize ext = dc.GetTextExtent(wxString::FromUTF8(m_label));
        SetMinSize(wxSize(std::max(FromDIP(88), ext.GetWidth() + FromDIP(28)), FromDIP(32)));

        Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
            wxAutoBufferedPaintDC pdc(this);
            const wxSize sz = GetClientSize();
            const auto &ui = m_registry->Active().m_ui;
            pdc.SetPen(*wxTRANSPARENT_PEN);
            pdc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
            pdc.DrawRectangle(wxRect(sz));

            const auto bg = m_primary ? (m_hover ? ui.m_accent_hover : ui.m_accent)
                                      : (m_hover ? ui.m_surface_elev : ui.m_canvas);
            const auto fg = m_primary ? ui.m_on_accent : ui.m_text_primary;
            const auto border = m_primary ? ui.m_accent : ui.m_border_strong;

            pdc.SetPen(wxPen(to_wx_colour(border), 1));
            pdc.SetBrush(wxBrush(to_wx_colour(bg)));
            pdc.DrawRoundedRectangle(0, 0, sz.GetWidth(), sz.GetHeight(),
                                     static_cast<double>(FromDIP(uyawa::theme::radius::SM)));

            wxFont font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS).Bold());
            pdc.SetFont(font);
            pdc.SetTextForeground(to_wx_colour(fg));
            const wxString ws = wxString::FromUTF8(m_label);
            const wxSize text_ext = pdc.GetTextExtent(ws);
            pdc.DrawText(ws, (sz.GetWidth() - text_ext.GetWidth()) / 2,
                         (sz.GetHeight() - text_ext.GetHeight()) / 2);
        });
        Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent &) {
            m_hover = true;
            Refresh(false);
        });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            m_hover = false;
            Refresh(false);
        });
        Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &) {
            if (m_on_click) {
                m_on_click();
            }
        });
    }

   private:
    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::string m_label;
    bool m_primary{false};
    bool m_hover{false};
    std::function<void()> m_on_click;
};

/// @brief Custom owner-drawn MDL v2.0 hero banner with glowing accent bar, emblem & version pill.
class MdlHeroBanner final : public wxPanel {
   public:
    MdlHeroBanner(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry, std::string title,
                  std::string pill, std::string subtitle)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(&registry),
          m_title(std::move(title)),
          m_pill(std::move(pill)),
          m_subtitle(std::move(subtitle)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(wxSize(FromDIP(560), FromDIP(108)));

        Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
            wxAutoBufferedPaintDC dc(this);
            const wxSize sz = GetClientSize();
            const auto &ui = m_registry->Active().m_ui;

            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
            dc.DrawRectangle(wxRect(sz));

            dc.SetBrush(wxBrush(to_wx_colour(ui.m_accent)));
            dc.DrawRectangle(0, 0, sz.GetWidth(), FromDIP(3));

            dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
            dc.DrawLine(0, sz.GetHeight() - 1, sz.GetWidth(), sz.GetHeight() - 1);

            const int pad = FromDIP(20);
            const int well_sz = FromDIP(64);
            const int well_y = (sz.GetHeight() - well_sz) / 2;
            dc.SetPen(wxPen(to_wx_colour(ui.m_border_strong), 1));
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            dc.DrawRoundedRectangle(pad, well_y, well_sz, well_sz,
                                    static_cast<double>(FromDIP(uyawa::theme::radius::MD)));

            const auto logo = render_tinted_svg(UiIconId::APP_LOGO, ui.m_accent, wxSize(46, 46))
                                  .GetBitmapFor(this);
            if (logo.IsOk()) {
                dc.DrawBitmap(logo, pad + ((well_sz - logo.GetWidth()) / 2),
                              well_y + ((well_sz - logo.GetHeight()) / 2), true);
            }

            const int text_x = pad + well_sz + FromDIP(18);
            wxFont title_font(wxFontInfo(18.0).Family(wxFONTFAMILY_SWISS).Bold());
            dc.SetFont(title_font);
            dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
            const wxString title_ws = wxString::FromUTF8(m_title);
            const wxSize title_ext = dc.GetTextExtent(title_ws);
            const int title_y = well_y + FromDIP(4);
            dc.DrawText(title_ws, text_x, title_y);

            if (!m_pill.empty()) {
                wxFont pill_font(wxFontInfo(8.5).Family(wxFONTFAMILY_SWISS).Bold());
                dc.SetFont(pill_font);
                const wxString pill_ws = wxString::FromUTF8(m_pill);
                const wxSize pill_ext = dc.GetTextExtent(pill_ws);
                const int px = text_x + title_ext.GetWidth() + FromDIP(10);
                const int pw = pill_ext.GetWidth() + FromDIP(16);
                const int ph = pill_ext.GetHeight() + FromDIP(6);
                const int py = title_y + ((title_ext.GetHeight() - ph) / 2);

                dc.SetPen(*wxTRANSPARENT_PEN);
                dc.SetBrush(wxBrush(to_wx_colour(ui.m_accent)));
                dc.DrawRoundedRectangle(px, py, pw, ph, static_cast<double>(ph) * 0.5);
                dc.SetTextForeground(to_wx_colour(ui.m_on_accent));
                dc.DrawText(pill_ws, px + FromDIP(8), py + FromDIP(3));
            }

            wxFont sub_font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS));
            dc.SetFont(sub_font);
            dc.SetTextForeground(to_wx_colour(ui.m_text_muted));
            dc.DrawText(wxString::FromUTF8(m_subtitle), text_x,
                        title_y + title_ext.GetHeight() + FromDIP(6));
        });
    }

   private:
    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::string m_title;
    std::string m_pill;
    std::string m_subtitle;
};

/// @brief Custom owner-drawn MDL v2.0 card presenting product features or shortcuts cleanly.
class MdlFeatureCard final : public wxPanel {
   public:
    MdlFeatureCard(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                   std::vector<std::pair<std::string, std::string>> rows, int left_col_dip,
                   bool left_pill_style = false)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(&registry),
          m_rows(std::move(rows)),
          m_left_col_dip(left_col_dip),
          m_left_pill_style(left_pill_style) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);

        const int target_w = FromDIP(560);
        wxClientDC measure_dc(this);
        const int total_h = ComputeLayoutHeight(measure_dc, target_w);
        SetMinSize(wxSize(target_w, total_h));

        Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
            wxAutoBufferedPaintDC dc(this);
            const wxSize sz = GetClientSize();
            const auto &ui = m_registry->Active().m_ui;

            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
            dc.DrawRectangle(wxRect(sz));

            dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
            dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
            dc.DrawRoundedRectangle(0, 0, sz.GetWidth(), sz.GetHeight(),
                                    static_cast<double>(FromDIP(uyawa::theme::radius::MD)));

            const int pad_x = FromDIP(16);
            const int v_pad = FromDIP(8);
            const int left_col_w = FromDIP(m_left_col_dip);
            const int right_max_w =
                std::max(FromDIP(120), sz.GetWidth() - pad_x - left_col_w - pad_x);

            wxFont left_font(
                wxFontInfo(9.5)
                    .Family(m_left_pill_style ? wxFONTFAMILY_TELETYPE : wxFONTFAMILY_SWISS)
                    .Bold());
            wxFont right_font(wxFontInfo(10.0).Family(wxFONTFAMILY_SWISS));

            dc.SetFont(right_font);
            const int line_h = std::max(FromDIP(18), dc.GetCharHeight() + FromDIP(2));

            int y = FromDIP(8);
            for (std::size_t i = 0U; i < m_rows.size(); ++i) {
                dc.SetFont(right_font);
                const auto wrapped = WrapText(dc, m_rows[i].second, right_max_w);
                const int text_block_h = static_cast<int>(wrapped.size()) * line_h;
                const int row_h = std::max(FromDIP(32), text_block_h + (v_pad * 2));

                if (i > 0U) {
                    dc.SetPen(wxPen(to_wx_colour(ui.m_border), 1));
                    dc.DrawLine(pad_x, y, sz.GetWidth() - pad_x, y);
                }

                dc.SetFont(left_font);
                const wxString lw = wxString::FromUTF8(m_rows[i].first);
                const wxSize lext = dc.GetTextExtent(lw);
                if (m_left_pill_style) {
                    const int pw = lext.GetWidth() + FromDIP(14);
                    const int ph = lext.GetHeight() + FromDIP(6);
                    const int py = y + ((row_h - ph) / 2);
                    dc.SetPen(wxPen(to_wx_colour(ui.m_border_strong), 1));
                    dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
                    dc.DrawRoundedRectangle(pad_x, py, pw, ph,
                                            static_cast<double>(FromDIP(uyawa::theme::radius::XS)));
                    dc.SetTextForeground(to_wx_colour(ui.m_accent));
                    dc.DrawText(lw, pad_x + FromDIP(7), py + FromDIP(3));
                } else {
                    dc.SetTextForeground(to_wx_colour(ui.m_accent));
                    dc.DrawText(lw, pad_x, y + v_pad);
                }

                dc.SetFont(right_font);
                dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
                int ty = y + ((row_h - text_block_h) / 2);
                for (const auto &line : wrapped) {
                    dc.DrawText(line, pad_x + left_col_w, ty);
                    ty += line_h;
                }
                y += row_h;
            }
        });
    }

   private:
    [[nodiscard]] static std::vector<wxString> WrapText(wxDC &dc, const std::string &text,
                                                        int max_w) {
        std::vector<wxString> lines;
        std::istringstream iss(text);
        std::string word;
        std::string current;
        while (iss >> word) {
            const std::string candidate = current.empty() ? word : (current + " " + word);
            if (!current.empty() &&
                dc.GetTextExtent(wxString::FromUTF8(candidate)).GetWidth() > max_w) {
                lines.push_back(wxString::FromUTF8(current));
                current = word;
            } else {
                current = candidate;
            }
        }
        if (!current.empty()) {
            lines.push_back(wxString::FromUTF8(current));
        }
        if (lines.empty()) {
            lines.emplace_back("");
        }
        return lines;
    }

    [[nodiscard]] int ComputeLayoutHeight(wxDC &dc, int width) const {
        const int pad_x = FromDIP(16);
        const int v_pad = FromDIP(8);
        const int left_col_w = FromDIP(m_left_col_dip);
        const int right_max_w = std::max(FromDIP(120), width - pad_x - left_col_w - pad_x);
        wxFont right_font(wxFontInfo(10.0).Family(wxFONTFAMILY_SWISS));
        dc.SetFont(right_font);
        const int line_h = std::max(FromDIP(18), dc.GetCharHeight() + FromDIP(2));

        int total = FromDIP(16);
        for (const auto &row : m_rows) {
            const auto wrapped = WrapText(dc, row.second, right_max_w);
            const int text_block_h = static_cast<int>(wrapped.size()) * line_h;
            total += std::max(FromDIP(32), text_block_h + (v_pad * 2));
        }
        return total;
    }

    const uyawa::theme::ThemeRegistry *m_registry{nullptr};
    std::vector<std::pair<std::string, std::string>> m_rows;
    int m_left_col_dip{150};
    bool m_left_pill_style{false};
};

}  // namespace

void show_license_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry) {
    const auto &ui = registry.Active().m_ui;
    wxDialog dlg(parent, wxID_ANY, "Apache-2.0 License — Uyawa", wxDefaultPosition,
                 wxSize(680, 540), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *root = new wxBoxSizer(wxVERTICAL);

    auto *hero =
        new MdlHeroBanner(&dlg, registry, "Apache License 2.0", "OPEN SOURCE",
                          "Free to use, modify, and distribute · Copyright (c) 2026 Magpiny");
    root->Add(hero, 0, wxEXPAND);

    auto *viewer = new wxTextCtrl(&dlg, wxID_ANY, wxString::FromUTF8(load_license_text()),
                                  wxDefaultPosition, wxDefaultSize,
                                  wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP | wxBORDER_NONE);
    viewer->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    viewer->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    wxFont mono(wxFontInfo(9.5).Family(wxFONTFAMILY_TELETYPE));
    viewer->SetFont(mono);
    root->Add(viewer, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(16));

    auto *footer = new wxBoxSizer(wxHORIZONTAL);
    auto *note = new wxStaticText(&dlg, wxID_ANY, "SPDX-License-Identifier: Apache-2.0");
    note->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    footer->Add(note, 1, wxALIGN_CENTER_VERTICAL);

    auto *close_btn =
        new MdlActionButton(&dlg, registry, "Close", true, [&dlg]() { dlg.EndModal(wxID_OK); });
    footer->Add(close_btn, 0);

    root->Add(footer, 0, wxEXPAND | wxALL, dlg.FromDIP(16));

    dlg.SetSizer(root);
    dlg.CentreOnParent();
    (void)dlg.ShowModal();
}

void show_shortcuts_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry) {
    const auto &ui = registry.Active().m_ui;
    wxDialog dlg(parent, wxID_ANY, "Keyboard Shortcuts — Uyawa", wxDefaultPosition, wxDefaultSize,
                 wxDEFAULT_DIALOG_STYLE);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *root = new wxBoxSizer(wxVERTICAL);
    auto *hero =
        new MdlHeroBanner(&dlg, registry, "Keyboard Shortcuts", "QUICK REF",
                          "Navigate, edit, diff, and run commands without leaving the keyboard");
    root->Add(hero, 0, wxEXPAND);

    std::vector<std::pair<std::string, std::string>> rows{
        {"Ctrl+P", "Quick Open any file in workspace (fuzzy search)"},
        {"Ctrl+Shift+P", "Open Command Palette"},
        {"Ctrl+Shift+F", "Search across entire workspace"},
        {"Ctrl+F / Ctrl+H", "Find or Replace in current file"},
        {"Ctrl+G", "Go to Line"},
        {"F12 / Ctrl+K", "Go to Definition / Show Hover Documentation"},
        {"Ctrl+Space", "Trigger live LSP Autocomplete"},
        {"Ctrl+/ / Alt+Up", "Toggle Line Comment / Move Line Up or Down"},
        {"Ctrl+Shift+D", "Open side-by-side Split Diff view"},
        {"Ctrl+Shift+[ / ]", "Toggle Code Fold / Unfold All Regions"},
        {"Ctrl+` / Ctrl+B", "Toggle Integrated Terminal / Cycle Sidebar"},
        {"Ctrl+Shift+M / F8", "Preview Markdown / Cycle Tulivu Theme"},
    };
    auto *card = new MdlFeatureCard(&dlg, registry, std::move(rows), 165, true);
    root->Add(card, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(16));

    auto *footer = new wxBoxSizer(wxHORIZONTAL);
    footer->AddStretchSpacer(1);
    auto *close_btn =
        new MdlActionButton(&dlg, registry, "Close", true, [&dlg]() { dlg.EndModal(wxID_OK); });
    footer->Add(close_btn, 0);
    root->Add(footer, 0, wxEXPAND | wxALL, dlg.FromDIP(16));

    dlg.SetSizerAndFit(root);
    dlg.CentreOnParent();
    (void)dlg.ShowModal();
}

void show_about_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                       std::string_view renderer_badge) {
    const auto &ui = registry.Active().m_ui;
    wxDialog dlg(parent, wxID_ANY, "About Uyawa", wxDefaultPosition, wxDefaultSize,
                 wxDEFAULT_DIALOG_STYLE);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *root = new wxBoxSizer(wxVERTICAL);

    auto *hero =
        new MdlHeroBanner(&dlg, registry, "Uyawa", "v1.0.2",
                          "Feather weight, and blazing fast on both legacy and shiny hardware");
    root->Add(hero, 0, wxEXPAND);

    std::vector<std::pair<std::string, std::string>> capabilities{
        {"Instant Editing", "Handles large codebases, multi-cursor edits & code folding smoothly"},
        {"Live Intelligence", "Real-time diagnostics, hover docs, autocomplete & F12 navigation"},
        {"Built-in Git & Diff", "Live gutter change bars and side-by-side Split Diff views"},
        {"Integrated Tools", "Instant shell terminal, task runner, Markdown & image preview"},
        {"Adaptive Themes", "10 handcrafted Tulivu dark & light themes plus native plugins"},
    };
    auto *card = new MdlFeatureCard(&dlg, registry, std::move(capabilities), 152, false);
    root->Add(card, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(16));

    std::string meta_str = "Copyright (c) 2026 Magpiny · ";
    meta_str.append(renderer_badge.empty() ? "CPU" : renderer_badge);
    auto *copy_lbl = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(meta_str));
    copy_lbl->SetFont(wxFont(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS)));
    copy_lbl->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    root->Add(copy_lbl, 0, wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(16));

    auto *footer = new wxBoxSizer(wxHORIZONTAL);
    footer->AddStretchSpacer(1);

    auto *keys_btn = new MdlActionButton(&dlg, registry, "Shortcuts", false, [&dlg, &registry]() {
        show_shortcuts_dialog(&dlg, registry);
    });
    footer->Add(keys_btn, 0, wxRIGHT, dlg.FromDIP(8));

    auto *lic_btn = new MdlActionButton(&dlg, registry, "License", false, [&dlg, &registry]() {
        show_license_dialog(&dlg, registry);
    });
    footer->Add(lic_btn, 0, wxRIGHT, dlg.FromDIP(8));

    auto *ok_btn =
        new MdlActionButton(&dlg, registry, "Close", true, [&dlg]() { dlg.EndModal(wxID_OK); });
    footer->Add(ok_btn, 0);

    root->Add(footer, 0, wxEXPAND | wxALL, dlg.FromDIP(16));

    dlg.SetSizerAndFit(root);
    dlg.CentreOnParent();
    (void)dlg.ShowModal();
}

}  // namespace uyawa::ui
