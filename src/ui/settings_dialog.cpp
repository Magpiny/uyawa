// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/settings_dialog.cpp
// Purpose:     Master-detail MDL v2.0 Settings dialog with instant apply
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/settings_dialog.hpp"

#include <wx/dcbuffer.h>
#include <wx/dialog.h>
#include <wx/graphics.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "uyawa/ui/mdl_dialogs.hpp"
#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

struct ThemeOption {
    const char *m_label;
    uyawa::theme::ThemeId m_id;
    uyawa::theme::Polarity m_polarity;
};

constexpr std::array<ThemeOption, 10> kSettingsThemeOptions{{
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

[[nodiscard]] std::string to_lower_copy(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

/// @brief Compact theme-aware MDL button matching Language Servers & Plugins dialogs.
class SettingsPillButton final : public wxPanel {
   public:
    SettingsPillButton(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                       const std::string &label, bool primary, std::function<void()> on_click)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(registry),
          m_label(label),
          m_primary(primary),
          m_on_click(std::move(on_click)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetCursor(wxCursor(wxCURSOR_HAND));
        UpdateBestSize();

        Bind(wxEVT_PAINT, &SettingsPillButton::OnPaint, this);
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
            m_pressed = true;
            Refresh(false);
        });
        Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &) {
            const bool fire = m_pressed && m_hovered;
            m_pressed = false;
            Refresh(false);
            if (fire && m_on_click) {
                m_on_click();
            }
        });
    }

   private:
    void UpdateBestSize() {
        wxClientDC dc(this);
        const wxFont f(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS));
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

        wxFont f(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS));
        if (m_primary) {
            f.SetWeight(wxFONTWEIGHT_SEMIBOLD);
        }
        dc.SetFont(f);
        dc.SetTextForeground(fg);
        const wxSize tw = dc.GetTextExtent(wxString::FromUTF8(m_label));
        dc.DrawText(wxString::FromUTF8(m_label), (sz.GetWidth() - tw.GetWidth()) / 2,
                    (sz.GetHeight() - tw.GetHeight()) / 2);
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    std::string m_label;
    bool m_primary{false};
    bool m_hovered{false};
    bool m_pressed{false};
    std::function<void()> m_on_click;
};

/// @brief Custom-painted MDL pill toggle switch (uses active theme accent, never OS teal).
class MdlToggleSwitch final : public wxPanel {
   public:
    MdlToggleSwitch(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry, bool initial,
                    std::function<void(bool)> on_toggle)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(registry),
          m_value(initial),
          m_on_toggle(std::move(on_toggle)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetCursor(wxCursor(wxCURSOR_HAND));
        SetMinSize(wxSize(FromDIP(38), FromDIP(22)));

        Bind(wxEVT_PAINT, &MdlToggleSwitch::OnPaint, this);
        Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent &) {
            m_hovered = true;
            Refresh(false);
        });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            m_hovered = false;
            Refresh(false);
        });
        Bind(wxEVT_LEFT_UP, [this](wxMouseEvent &) {
            m_value = !m_value;
            Refresh(false);
            if (m_on_toggle) {
                m_on_toggle(m_value);
            }
        });
    }

    void SetValue(bool v) {
        if (m_value != v) {
            m_value = v;
            Refresh(false);
        }
    }

   private:
    void OnPaint(wxPaintEvent &) {
        wxAutoBufferedPaintDC dc(this);
        const auto &theme = m_registry.Active();
        const auto &ui = theme.m_ui;
        const wxSize sz = GetClientSize();

        wxWindow *p = GetParent();
        dc.SetBrush(wxBrush(p != nullptr ? p->GetBackgroundColour() : to_wx_colour(ui.m_canvas)));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

        const int track_w = FromDIP(36);
        const int track_h = FromDIP(20);
        const int tx = (sz.GetWidth() - track_w) / 2;
        const int ty = (sz.GetHeight() - track_h) / 2;
        const int knob_d = track_h - FromDIP(4);
        const int kx = m_value ? (tx + track_w - knob_d - FromDIP(2)) : (tx + FromDIP(2));
        const int ky = ty + FromDIP(2);

        wxColour track_col = m_value ? to_wx_colour(ui.m_accent) : to_wx_colour(ui.m_border_strong);
        if (m_hovered && !m_value) {
            track_col = to_wx_colour(ui.m_text_muted);
        }
        const wxColour knob_col =
            m_value ? to_wx_colour(ui.m_on_accent) : to_wx_colour(ui.m_surface_elev);

        if (std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc)); gc) {
            gc->SetBrush(wxBrush(track_col));
            gc->SetPen(*wxTRANSPARENT_PEN);
            gc->DrawRoundedRectangle(static_cast<double>(tx), static_cast<double>(ty),
                                     static_cast<double>(track_w), static_cast<double>(track_h),
                                     static_cast<double>(track_h) * 0.5);
            gc->SetBrush(wxBrush(knob_col));
            gc->DrawEllipse(static_cast<double>(kx), static_cast<double>(ky),
                            static_cast<double>(knob_d), static_cast<double>(knob_d));
        }
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    bool m_value{false};
    bool m_hovered{false};
    std::function<void(bool)> m_on_toggle;
};

/// @brief Owner-drawn MDL dropdown immune to light-only native GTK combobox theming.
class MdlDropdown final : public wxPanel {
   public:
    MdlDropdown(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                std::vector<std::string> items, int initial_sel, int width_dip,
                std::function<void(int)> on_change)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                  wxBORDER_NONE | wxWANTS_CHARS),
          m_registry(registry),
          m_items(std::move(items)),
          m_selected(std::clamp(initial_sel, 0, std::max(0, static_cast<int>(m_items.size()) - 1))),
          m_on_change(std::move(on_change)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetCursor(wxCursor(wxCURSOR_HAND));
        SetMinSize(wxSize(FromDIP(width_dip), FromDIP(28)));

        Bind(wxEVT_PAINT, &MdlDropdown::OnPaint, this);
        Bind(wxEVT_ENTER_WINDOW, [this](wxMouseEvent &) {
            m_hovered = true;
            Refresh(false);
        });
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            m_hovered = false;
            Refresh(false);
        });
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent &) {
            SetFocus();
            OpenMenu();
        });
        Bind(wxEVT_MOUSEWHEEL, [this](wxMouseEvent &evt) {
            if (m_items.empty()) {
                return;
            }
            const int delta = evt.GetWheelRotation() > 0 ? -1 : 1;
            const int next =
                std::clamp(m_selected + delta, 0, static_cast<int>(m_items.size()) - 1);
            if (next != m_selected) {
                m_selected = next;
                Refresh(false);
                if (m_on_change) {
                    m_on_change(m_selected);
                }
            }
        });
        Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &evt) {
            const int key = evt.GetKeyCode();
            if (key == WXK_SPACE || key == WXK_RETURN) {
                OpenMenu();
                return;
            }
            if ((key == WXK_UP || key == WXK_DOWN) && !m_items.empty()) {
                const int next = std::clamp(m_selected + (key == WXK_DOWN ? 1 : -1), 0,
                                            static_cast<int>(m_items.size()) - 1);
                if (next != m_selected) {
                    m_selected = next;
                    Refresh(false);
                    if (m_on_change) {
                        m_on_change(m_selected);
                    }
                }
                return;
            }
            evt.Skip();
        });
    }

    void SetSelection(int idx) {
        const int clamped = std::clamp(idx, 0, std::max(0, static_cast<int>(m_items.size()) - 1));
        if (m_selected != clamped) {
            m_selected = clamped;
            Refresh(false);
        }
    }

   private:
    void OpenMenu() {
        if (m_items.empty()) {
            return;
        }
        wxMenu menu;
        constexpr int kBaseId = wxID_HIGHEST + 900;
        for (std::size_t i = 0U; i < m_items.size(); ++i) {
            const bool cur = (static_cast<int>(i) == m_selected);
            const std::string lbl = cur ? ("●  " + m_items[i]) : ("    " + m_items[i]);
            menu.Append(kBaseId + static_cast<int>(i), wxString::FromUTF8(lbl));
        }
        const int chosen = GetPopupMenuSelectionFromUser(menu, 0, GetClientSize().GetHeight() + 2);
        if (chosen >= kBaseId && chosen < kBaseId + static_cast<int>(m_items.size())) {
            const int next = chosen - kBaseId;
            if (next != m_selected) {
                m_selected = next;
                Refresh(false);
                if (m_on_change) {
                    m_on_change(m_selected);
                }
            }
        }
    }

    void OnPaint(wxPaintEvent &) {
        wxAutoBufferedPaintDC dc(this);
        const auto &theme = m_registry.Active();
        const auto &ui = theme.m_ui;
        const bool is_dark = theme.m_polarity == uyawa::theme::Polarity::DARK;
        const wxSize sz = GetClientSize();

        wxWindow *p = GetParent();
        dc.SetBrush(wxBrush(p != nullptr ? p->GetBackgroundColour() : to_wx_colour(ui.m_canvas)));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

        wxColour bg = to_wx_colour(ui.m_surface_elev);
        if (m_hovered) {
            bg = bg.ChangeLightness(is_dark ? 114 : 95);
        }
        const wxColour border = to_wx_colour(m_hovered ? ui.m_accent : ui.m_border_strong);

        if (std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc)); gc) {
            gc->SetBrush(wxBrush(bg));
            gc->SetPen(wxPen(border, 1));
            gc->DrawRoundedRectangle(0.5, 0.5, static_cast<double>(sz.GetWidth() - 1),
                                     static_cast<double>(sz.GetHeight() - 1),
                                     static_cast<double>(FromDIP(5)));

            // Crisp right chevron
            const double cx = static_cast<double>(sz.GetWidth() - FromDIP(14));
            const double cy = static_cast<double>(sz.GetHeight()) * 0.5;
            const double arm = static_cast<double>(FromDIP(3));
            wxGraphicsPenInfo pen(to_wx_colour(m_hovered ? ui.m_accent : ui.m_text_muted), 1.6);
            pen.Cap(wxCAP_ROUND).Join(wxJOIN_ROUND);
            gc->SetPen(gc->CreatePen(pen));
            wxGraphicsPath chev = gc->CreatePath();
            chev.MoveToPoint(cx - arm, cy - arm * 0.45);
            chev.AddLineToPoint(cx, cy + arm * 0.55);
            chev.AddLineToPoint(cx + arm, cy - arm * 0.45);
            gc->StrokePath(chev);
        }

        if (!m_items.empty() && m_selected >= 0 &&
            static_cast<std::size_t>(m_selected) < m_items.size()) {
            dc.SetFont(wxFont(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS)));
            dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
            const wxString txt = wxString::FromUTF8(m_items[static_cast<std::size_t>(m_selected)]);
            const wxSize te = dc.GetTextExtent(txt);
            dc.DrawText(txt, FromDIP(10), (sz.GetHeight() - te.GetHeight()) / 2);
        }
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    std::vector<std::string> m_items;
    int m_selected{0};
    bool m_hovered{false};
    std::function<void(int)> m_on_change;
};

/// @brief Compact 28-DIP theme-native numeric stepper matching MdlDropdown height.
class MdlStepper final : public wxPanel {
   public:
    MdlStepper(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry, int min_val,
               int max_val, int initial_val, std::function<void(int)> on_change)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                  wxBORDER_NONE | wxWANTS_CHARS),
          m_registry(registry),
          m_min(min_val),
          m_max(max_val),
          m_value(std::clamp(initial_val, min_val, max_val)),
          m_on_change(std::move(on_change)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(wxSize(FromDIP(96), FromDIP(28)));

        Bind(wxEVT_PAINT, &MdlStepper::OnPaint, this);
        Bind(wxEVT_MOTION, &MdlStepper::OnMotion, this);
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            if (m_hover_zone != 0) {
                m_hover_zone = 0;
                SetCursor(wxNullCursor);
                Refresh(false);
            }
        });
        Bind(wxEVT_LEFT_DOWN, &MdlStepper::OnLeftDown, this);
        Bind(wxEVT_MOUSEWHEEL,
             [this](wxMouseEvent &evt) { Step(evt.GetWheelRotation() > 0 ? 1 : -1); });
        Bind(wxEVT_KEY_DOWN, [this](wxKeyEvent &evt) {
            const int key = evt.GetKeyCode();
            if (key == WXK_UP || key == WXK_RIGHT) {
                Step(1);
                return;
            }
            if (key == WXK_DOWN || key == WXK_LEFT) {
                Step(-1);
                return;
            }
            evt.Skip();
        });
    }

    void SetValue(int v) {
        const int clamped = std::clamp(v, m_min, m_max);
        if (m_value != clamped) {
            m_value = clamped;
            Refresh(false);
        }
    }

   private:
    [[nodiscard]] int ButtonWidth() const { return FromDIP(26); }

    [[nodiscard]] int HitZone(int x) const {
        const int w = GetClientSize().GetWidth();
        const int bw = ButtonWidth();
        if (x >= w - bw) {
            return 2;  // '+'
        }
        if (x >= w - (bw * 2)) {
            return 1;  // '-'
        }
        return 0;
    }

    void Step(int delta) {
        const int next = std::clamp(m_value + delta, m_min, m_max);
        if (next != m_value) {
            m_value = next;
            Refresh(false);
            if (m_on_change) {
                m_on_change(m_value);
            }
        }
    }

    void OnMotion(wxMouseEvent &evt) {
        const int z = HitZone(evt.GetPosition().x);
        if (z != m_hover_zone) {
            m_hover_zone = z;
            SetCursor(z != 0 ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
            Refresh(false);
        }
    }

    void OnLeftDown(wxMouseEvent &evt) {
        SetFocus();
        const int z = HitZone(evt.GetPosition().x);
        if (z == 1) {
            Step(-1);
        } else if (z == 2) {
            Step(1);
        }
    }

    void OnPaint(wxPaintEvent &) {
        wxAutoBufferedPaintDC dc(this);
        const auto &theme = m_registry.Active();
        const auto &ui = theme.m_ui;
        const bool is_dark = theme.m_polarity == uyawa::theme::Polarity::DARK;
        const wxSize sz = GetClientSize();
        const int bw = ButtonWidth();
        const int minus_x = sz.GetWidth() - (bw * 2);
        const int plus_x = sz.GetWidth() - bw;

        wxWindow *p = GetParent();
        dc.SetBrush(wxBrush(p != nullptr ? p->GetBackgroundColour() : to_wx_colour(ui.m_canvas)));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

        if (std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc)); gc) {
            gc->SetBrush(wxBrush(to_wx_colour(ui.m_surface_elev)));
            gc->SetPen(
                wxPen(to_wx_colour(m_hover_zone != 0 ? ui.m_accent : ui.m_border_strong), 1));
            gc->DrawRoundedRectangle(0.5, 0.5, static_cast<double>(sz.GetWidth() - 1),
                                     static_cast<double>(sz.GetHeight() - 1),
                                     static_cast<double>(FromDIP(5)));

            // Hover highlight on '-' or '+' segment
            if (m_hover_zone == 1 || m_hover_zone == 2) {
                const int hx = (m_hover_zone == 1) ? minus_x : plus_x;
                wxColour hbg = to_wx_colour(ui.m_surface_elev).ChangeLightness(is_dark ? 122 : 92);
                gc->SetBrush(wxBrush(hbg));
                gc->SetPen(*wxTRANSPARENT_PEN);
                gc->DrawRectangle(static_cast<double>(hx + 1), 1.5, static_cast<double>(bw - 2),
                                  static_cast<double>(sz.GetHeight() - 3));
            }

            // Internal 1px dividers
            gc->SetPen(wxPen(to_wx_colour(ui.m_border), 1));
            gc->StrokeLine(static_cast<double>(minus_x) + 0.5, 2.0,
                           static_cast<double>(minus_x) + 0.5,
                           static_cast<double>(sz.GetHeight() - 2));
            gc->StrokeLine(static_cast<double>(plus_x) + 0.5, 2.0,
                           static_cast<double>(plus_x) + 0.5,
                           static_cast<double>(sz.GetHeight() - 2));
        }

        // Value readout
        dc.SetFont(wxFont(wxFontInfo(9.0).Family(wxFONTFAMILY_SWISS)));
        dc.SetTextForeground(to_wx_colour(ui.m_text_primary));
        const wxString val_ws = wxString::Format("%d", m_value);
        const wxSize ve = dc.GetTextExtent(val_ws);
        dc.DrawText(val_ws, (minus_x - ve.GetWidth()) / 2, (sz.GetHeight() - ve.GetHeight()) / 2);

        // '-' and '+' glyphs
        const auto draw_btn_glyph = [&](int bx, const char *glyph, bool enabled, bool hovered) {
            dc.SetTextForeground(to_wx_colour(
                !enabled ? ui.m_border_strong : (hovered ? ui.m_accent : ui.m_text_primary)));
            const wxString g = wxString::FromUTF8(glyph);
            const wxSize ge = dc.GetTextExtent(g);
            dc.DrawText(g, bx + (bw - ge.GetWidth()) / 2, (sz.GetHeight() - ge.GetHeight()) / 2);
        };
        draw_btn_glyph(minus_x, "−", m_value > m_min, m_hover_zone == 1);
        draw_btn_glyph(plus_x, "+", m_value < m_max, m_hover_zone == 2);
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    int m_min{0};
    int m_max{100};
    int m_value{0};
    int m_hover_zone{0};
    std::function<void(int)> m_on_change;
};

/// @brief Compact live theme preview strip showing canvas, syntax tokens & accent.
class ThemePreviewCard final : public wxPanel {
   public:
    ThemePreviewCard(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(registry) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinSize(wxSize(-1, FromDIP(54)));
        Bind(wxEVT_PAINT, &ThemePreviewCard::OnPaint, this);
    }

   private:
    void OnPaint(wxPaintEvent &) {
        wxAutoBufferedPaintDC dc(this);
        const auto &t = m_registry.Active();
        const auto &ui = t.m_ui;
        const auto &syn = t.m_syntax;
        const wxSize sz = GetClientSize();

        dc.SetBrush(wxBrush(to_wx_colour(ui.m_canvas)));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

        if (std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc)); gc) {
            gc->SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
            gc->SetPen(wxPen(to_wx_colour(ui.m_border), 1));
            gc->DrawRoundedRectangle(0.5, 0.5, static_cast<double>(sz.GetWidth() - 1),
                                     static_cast<double>(sz.GetHeight() - 1),
                                     static_cast<double>(FromDIP(6)));
        }

        const wxFont mono(wxFontInfo(8.5).Family(wxFONTFAMILY_TELETYPE));
        dc.SetFont(mono);
        int x = FromDIP(12);
        const int y1 = FromDIP(10);
        const int y2 = FromDIP(30);

        auto draw_tok = [&](int &cx, int cy, const char *txt, std::uint32_t col) {
            const wxString ws = wxString::FromUTF8(txt);
            dc.SetTextForeground(to_wx_colour(col));
            dc.DrawText(ws, cx, cy);
            cx += dc.GetTextExtent(ws).GetWidth();
        };

        draw_tok(x, y1, "// Live theme preview", syn.m_comment);
        x = FromDIP(12);
        draw_tok(x, y2, "const ", syn.m_keyword);
        draw_tok(x, y2, "theme", syn.m_variable);
        draw_tok(x, y2, " = ", syn.m_operator_tok);
        draw_tok(x, y2, "resolve", syn.m_function);
        draw_tok(x, y2, "(", syn.m_operator_tok);
        draw_tok(x, y2, "\"tulivu\"", syn.m_string);
        draw_tok(x, y2, ", ", syn.m_operator_tok);
        draw_tok(x, y2, "42", syn.m_number);
        draw_tok(x, y2, ");", syn.m_operator_tok);
    }

    const uyawa::theme::ThemeRegistry &m_registry;
};

/// @brief Left category navigation rail matching Language Servers & Plugins dialogs.
class SettingsCategoryRail final : public wxPanel {
   public:
    SettingsCategoryRail(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                         std::vector<std::string> categories,
                         std::function<void(std::size_t)> on_select)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                  wxBORDER_NONE | wxWANTS_CHARS),
          m_registry(registry),
          m_categories(std::move(categories)),
          m_on_select(std::move(on_select)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        Bind(wxEVT_PAINT, &SettingsCategoryRail::OnPaint, this);
        Bind(wxEVT_MOTION, &SettingsCategoryRail::OnMouseMove, this);
        Bind(wxEVT_LEAVE_WINDOW, [this](wxMouseEvent &) {
            if (m_hovered != -1) {
                m_hovered = -1;
                SetCursor(wxNullCursor);
                Refresh(false);
            }
        });
        Bind(wxEVT_LEFT_DOWN, &SettingsCategoryRail::OnClick, this);
        Bind(wxEVT_KEY_DOWN, &SettingsCategoryRail::OnKeyDown, this);
    }

    void SetSelection(std::size_t idx) {
        if (idx < m_categories.size() && idx != m_selected) {
            m_selected = idx;
            Refresh(false);
        }
    }

   private:
    [[nodiscard]] int RowHeight() const { return FromDIP(32); }

    [[nodiscard]] int HitTest(int y) const {
        const int top = FromDIP(8);
        if (y < top) {
            return -1;
        }
        const int idx = (y - top) / RowHeight();
        return (idx >= 0 && static_cast<std::size_t>(idx) < m_categories.size()) ? idx : -1;
    }

    void OnMouseMove(wxMouseEvent &evt) {
        const int hit = HitTest(evt.GetPosition().y);
        if (hit != m_hovered) {
            m_hovered = hit;
            SetCursor(hit >= 0 ? wxCursor(wxCURSOR_HAND) : wxNullCursor);
            Refresh(false);
        }
    }

    void OnClick(wxMouseEvent &evt) {
        SetFocus();
        const int hit = HitTest(evt.GetPosition().y);
        if (hit >= 0 && static_cast<std::size_t>(hit) != m_selected) {
            m_selected = static_cast<std::size_t>(hit);
            Refresh(false);
            if (m_on_select) {
                m_on_select(m_selected);
            }
        }
    }

    void OnKeyDown(wxKeyEvent &evt) {
        if (evt.GetKeyCode() == WXK_DOWN && m_selected + 1U < m_categories.size()) {
            ++m_selected;
            Refresh(false);
            if (m_on_select) {
                m_on_select(m_selected);
            }
            return;
        }
        if (evt.GetKeyCode() == WXK_UP && m_selected > 0U) {
            --m_selected;
            Refresh(false);
            if (m_on_select) {
                m_on_select(m_selected);
            }
            return;
        }
        evt.Skip();
    }

    void OnPaint(wxPaintEvent &) {
        wxAutoBufferedPaintDC dc(this);
        const auto &ui = m_registry.Active().m_ui;
        const wxSize sz = GetClientSize();

        dc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.DrawRectangle(0, 0, sz.GetWidth(), sz.GetHeight());

        const wxFont norm_font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS));
        const wxFont sel_font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS).Bold());

        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        const int rh = RowHeight();
        int y = FromDIP(8);
        for (std::size_t i = 0U; i < m_categories.size(); ++i) {
            const bool selected = (i == m_selected);
            const bool hovered = (static_cast<int>(i) == m_hovered);
            if (gc && (selected || hovered)) {
                const wxColour pill =
                    selected ? to_wx_colour(ui.m_selection_bg) : to_wx_colour(ui.m_surface_elev);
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

            dc.SetFont(selected ? sel_font : norm_font);
            dc.SetTextForeground(to_wx_colour(selected ? ui.m_text_primary : ui.m_text_muted));
            const wxString lbl = wxString::FromUTF8(m_categories[i]);
            const wxSize tw = dc.GetTextExtent(lbl);
            dc.DrawText(lbl, FromDIP(18), y + (rh - tw.GetHeight()) / 2);
            y += rh;
        }
    }

    const uyawa::theme::ThemeRegistry &m_registry;
    std::vector<std::string> m_categories;
    std::size_t m_selected{0U};
    int m_hovered{-1};
    std::function<void(std::size_t)> m_on_select;
};

}  // namespace

void show_settings_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                          const uyawa::services::EditorSettings &current_settings,
                          const UiEditorPreferences &current_ui_prefs,
                          const std::filesystem::path &settings_file,
                          SettingsDialogCallbacks callbacks) {
    uyawa::services::EditorSettings live_settings = current_settings;
    UiEditorPreferences live_ui = current_ui_prefs;

    wxDialog dlg(parent, wxID_ANY, "Settings — Uyawa", wxDefaultPosition,
                 wxSize(parent->FromDIP(680), parent->FromDIP(460)),
                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    dlg.SetMinSize(wxSize(dlg.FromDIP(580), dlg.FromDIP(380)));

    const wxFont ui_font(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS));
    const wxFont ui_small(wxFontInfo(8.5).Family(wxFONTFAMILY_SWISS));
    const wxFont sec_font(wxFontInfo(8.0).Family(wxFONTFAMILY_SWISS).Bold());
    dlg.SetFont(ui_font);

    auto *root_sizer = new wxBoxSizer(wxVERTICAL);

    // ── Header Bar ────────────────────────────────────────────────────────────
    auto *header_panel =
        new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    header_panel->SetFont(ui_font);
    auto *header_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto *title_col = new wxBoxSizer(wxVERTICAL);
    auto *title_lbl = new wxStaticText(header_panel, wxID_ANY, "Settings");
    title_lbl->SetFont(wxFont(wxFontInfo(12.0).Family(wxFONTFAMILY_SWISS).Bold()));

    auto *sub_lbl = new wxStaticText(header_panel, wxID_ANY, "Changes apply and save immediately.");
    sub_lbl->SetFont(ui_small);

    title_col->Add(title_lbl, 0, wxBOTTOM, dlg.FromDIP(2));
    title_col->Add(sub_lbl, 0);
    header_sizer->Add(title_col, 1, wxALIGN_CENTER_VERTICAL);

    auto *search_ctrl =
        new wxTextCtrl(header_panel, wxID_ANY, "", wxDefaultPosition, wxSize(dlg.FromDIP(190), -1));
    search_ctrl->SetFont(ui_font);
    search_ctrl->SetHint("Search settings...");
    header_sizer->Add(search_ctrl, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, dlg.FromDIP(12));

    header_panel->SetSizer(header_sizer);
    root_sizer->Add(header_panel, 0, wxEXPAND | wxALL, dlg.FromDIP(12));

    std::vector<wxPanel *> dividers;
    auto make_divider = [&](wxWindow *p, bool vertical) {
        auto *line = new wxPanel(p, wxID_ANY, wxDefaultPosition,
                                 vertical ? wxSize(1, -1) : wxSize(-1, 1), wxBORDER_NONE);
        dividers.push_back(line);
        return line;
    };
    root_sizer->Add(make_divider(&dlg, false), 0, wxEXPAND);

    // ── Body (Left Category Rail + Right Settings Pane) ───────────────────────
    auto *body_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto *detail_panel =
        new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    detail_panel->SetFont(ui_font);
    auto *detail_sizer = new wxBoxSizer(wxVERTICAL);

    struct SettingRowMeta {
        std::size_t m_category{0U};  // 0=Appearance, 1=Editor, 2=Files
        std::string m_keywords;
        wxWindow *m_row_panel{nullptr};
        std::function<bool()> m_extra_visible;
    };
    std::vector<SettingRowMeta> all_rows;
    std::vector<wxStaticText *> primary_labels;
    std::vector<wxStaticText *> muted_labels;
    std::vector<wxPanel *> row_panels;

    auto add_section_hdr = [&](std::size_t cat, const char *title) {
        auto *p =
            new wxPanel(detail_panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
        auto *s = new wxBoxSizer(wxHORIZONTAL);
        auto *lbl = new wxStaticText(p, wxID_ANY, title);
        lbl->SetFont(sec_font);
        muted_labels.push_back(lbl);
        s->Add(lbl, 1, wxALIGN_CENTER_VERTICAL);
        p->SetSizer(s);
        detail_sizer->Add(p, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(8));
        row_panels.push_back(p);
        all_rows.push_back(SettingRowMeta{cat, "", p, {}});
    };

    auto make_row = [&](std::size_t cat, const char *label_txt, const char *keywords,
                        wxWindow *&out_parent, wxBoxSizer *&out_sizer,
                        std::function<bool()> extra_vis = {}) {
        auto *row =
            new wxPanel(detail_panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
        row->SetFont(ui_font);
        auto *rs = new wxBoxSizer(wxHORIZONTAL);
        auto *lbl = new wxStaticText(row, wxID_ANY, label_txt);
        lbl->SetFont(ui_font);
        primary_labels.push_back(lbl);
        rs->Add(lbl, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(12));
        row->SetSizer(rs);
        detail_sizer->Add(row, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(10));
        row_panels.push_back(row);
        all_rows.push_back(SettingRowMeta{cat, to_lower_copy(keywords), row, std::move(extra_vis)});
        out_parent = row;
        out_sizer = rs;
    };

    std::function<void()> apply_live;
    std::function<void()> update_visibility;
    std::function<void()> reapply_dialog_theme;

    // ── Category 0: APPEARANCE ────────────────────────────────────────────────
    add_section_hdr(0U, "APPEARANCE");

    wxWindow *rp = nullptr;
    wxBoxSizer *rs = nullptr;

    make_row(0U, "Color theme", "color theme dark light mawe ziwa udongo msitu jioni appearance",
             rp, rs);
    std::vector<std::string> theme_names;
    int selected_theme = 0;
    for (std::size_t i = 0U; i < kSettingsThemeOptions.size(); ++i) {
        theme_names.emplace_back(kSettingsThemeOptions[i].m_label);
        if (kSettingsThemeOptions[i].m_id == live_settings.m_theme_id &&
            kSettingsThemeOptions[i].m_polarity == live_settings.m_polarity) {
            selected_theme = static_cast<int>(i);
        }
    }
    auto *theme_choice =
        new MdlDropdown(rp, registry, std::move(theme_names), selected_theme, 160, [&](int idx) {
            if (idx >= 0 && static_cast<std::size_t>(idx) < kSettingsThemeOptions.size()) {
                live_settings.m_theme_id =
                    kSettingsThemeOptions[static_cast<std::size_t>(idx)].m_id;
                live_settings.m_polarity =
                    kSettingsThemeOptions[static_cast<std::size_t>(idx)].m_polarity;
                apply_live();
            }
        });
    rs->Add(theme_choice, 0, wxALIGN_CENTER_VERTICAL);

    // Live theme preview card
    auto *preview_wrap =
        new wxPanel(detail_panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    auto *preview_sz = new wxBoxSizer(wxVERTICAL);
    auto *preview_card = new ThemePreviewCard(preview_wrap, registry);
    preview_sz->Add(preview_card, 0, wxEXPAND);
    preview_wrap->SetSizer(preview_sz);
    detail_sizer->Add(preview_wrap, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(12));
    row_panels.push_back(preview_wrap);
    all_rows.push_back(SettingRowMeta{0U, "color theme preview appearance", preview_wrap, {}});

    make_row(0U, "Font size (px)", "font size px text appearance", rp, rs);
    auto *font_spin = new MdlStepper(
        rp, registry, 10, 32, static_cast<int>(live_settings.m_font_size), [&](int val) {
            live_settings.m_font_size = static_cast<std::uint16_t>(std::clamp(val, 10, 32));
            apply_live();
        });
    rs->Add(font_spin, 0, wxALIGN_CENTER_VERTICAL);

    make_row(0U, "Font ligatures", "font ligatures glyphs coding appearance", rp, rs);
    auto *lig_switch =
        new MdlToggleSwitch(rp, registry, live_settings.m_enable_ligatures, [&](bool v) {
            live_settings.m_enable_ligatures = v;
            apply_live();
        });
    rs->Add(lig_switch, 0, wxALIGN_CENTER_VERTICAL);

    make_row(0U, "Editor font family", "font family system nerd jetbrains fira appearance", rp, rs);
    auto *choose_font_btn = new SettingsPillButton(rp, registry, "Choose font…", false, [&]() {
        if (callbacks.m_on_select_font) {
            callbacks.m_on_select_font();
        }
    });
    rs->Add(choose_font_btn, 0, wxALIGN_CENTER_VERTICAL);

    // ── Category 1: EDITOR ────────────────────────────────────────────────────
    add_section_hdr(1U, "EDITOR");

    make_row(1U, "Tab width", "tab width spaces indent editor", rp, rs);
    const int init_tab_idx =
        live_settings.m_tab_width == 2U ? 0 : (live_settings.m_tab_width == 8U ? 2 : 1);
    auto *tab_choice = new MdlDropdown(
        rp, registry, {"2 spaces", "4 spaces", "8 spaces"}, init_tab_idx, 120, [&](int idx) {
            live_settings.m_tab_width = (idx == 0) ? 2U : ((idx == 2) ? 8U : 4U);
            apply_live();
        });
    rs->Add(tab_choice, 0, wxALIGN_CENTER_VERTICAL);

    make_row(1U, "Insert spaces on Tab", "insert spaces tab indent editor", rp, rs);
    auto *spaces_switch =
        new MdlToggleSwitch(rp, registry, live_settings.m_insert_spaces, [&](bool v) {
            live_settings.m_insert_spaces = v;
            apply_live();
        });
    rs->Add(spaces_switch, 0, wxALIGN_CENTER_VERTICAL);

    make_row(1U, "Show line numbers", "line numbers gutter editor", rp, rs);
    auto *gutter_switch =
        new MdlToggleSwitch(rp, registry, live_ui.m_show_line_numbers, [&](bool v) {
            live_ui.m_show_line_numbers = v;
            apply_live();
        });
    rs->Add(gutter_switch, 0, wxALIGN_CENTER_VERTICAL);

    make_row(1U, "Highlight active line", "highlight active line cursor editor", rp, rs);
    auto *active_line_switch =
        new MdlToggleSwitch(rp, registry, live_ui.m_highlight_active_line, [&](bool v) {
            live_ui.m_highlight_active_line = v;
            apply_live();
        });
    rs->Add(active_line_switch, 0, wxALIGN_CENTER_VERTICAL);

    make_row(1U, "Show Git gutter signs", "git gutter signs diff editor", rp, rs);
    auto *git_gutter_switch =
        new MdlToggleSwitch(rp, registry, live_settings.m_show_git_gutter, [&](bool v) {
            live_settings.m_show_git_gutter = v;
            apply_live();
        });
    rs->Add(git_gutter_switch, 0, wxALIGN_CENTER_VERTICAL);

    // ── Category 2: FILES ─────────────────────────────────────────────────────
    add_section_hdr(2U, "FILES");

    make_row(2U, "Autosave", "autosave save files delay focus", rp, rs);
    const int init_autosave_idx =
        live_settings.m_autosave_mode == uyawa::core::AutosaveMode::OFF
            ? 0
            : (live_settings.m_autosave_mode == uyawa::core::AutosaveMode::ON_FOCUS_LOSS ? 2 : 1);
    auto *autosave_choice =
        new MdlDropdown(rp, registry, {"Off", "After Delay", "On Focus Change"}, init_autosave_idx,
                        160, [&](int idx) {
                            live_settings.m_autosave_mode =
                                (idx == 0) ? uyawa::core::AutosaveMode::OFF
                                           : ((idx == 2) ? uyawa::core::AutosaveMode::ON_FOCUS_LOSS
                                                         : uyawa::core::AutosaveMode::AFTER_DELAY);
                            apply_live();
                            update_visibility();
                        });
    rs->Add(autosave_choice, 0, wxALIGN_CENTER_VERTICAL);

    make_row(2U, "Autosave delay (seconds)", "autosave delay seconds files", rp, rs, [&]() {
        return live_settings.m_autosave_mode == uyawa::core::AutosaveMode::AFTER_DELAY;
    });
    const int init_sec = std::clamp(
        static_cast<int>(
            std::lround(static_cast<double>(live_settings.m_autosave_delay_ms) / 1000.0)),
        1, 60);
    auto *delay_spin = new MdlStepper(rp, registry, 1, 60, init_sec, [&](int val) {
        live_settings.m_autosave_delay_ms =
            static_cast<std::uint32_t>(std::clamp(val, 1, 60) * 1000);
        apply_live();
    });
    rs->Add(delay_spin, 0, wxALIGN_CENTER_VERTICAL);

    auto *detail_pad = new wxBoxSizer(wxVERTICAL);
    detail_pad->Add(detail_sizer, 1, wxEXPAND | wxALL, dlg.FromDIP(16));
    detail_panel->SetSizer(detail_pad);

    std::size_t active_category = 0U;
    auto *rail = new SettingsCategoryRail(&dlg, registry, {"Appearance", "Editor", "Files"},
                                          [&](std::size_t idx) {
                                              active_category = idx;
                                              update_visibility();
                                          });
    rail->SetMinSize(wxSize(dlg.FromDIP(170), -1));

    body_sizer->Add(rail, 0, wxEXPAND);
    body_sizer->Add(make_divider(&dlg, true), 0, wxEXPAND);
    body_sizer->Add(detail_panel, 1, wxEXPAND);
    root_sizer->Add(body_sizer, 1, wxEXPAND);

    // ── Footer Bar ────────────────────────────────────────────────────────────
    root_sizer->Add(make_divider(&dlg, false), 0, wxEXPAND);
    auto *footer_panel =
        new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    footer_panel->SetFont(ui_font);
    auto *footer_sizer = new wxBoxSizer(wxHORIZONTAL);

    auto *reset_btn =
        new SettingsPillButton(footer_panel, registry, "Reset to defaults", false, [&]() {
            if (!show_mdl_confirm_dialog(&dlg, registry, "Reset Settings",
                                         "Reset Appearance, Editor, and Files settings to "
                                         "defaults?",
                                         {}, "Reset", "Cancel", true)) {
                return;
            }
            live_settings = uyawa::services::EditorSettings{};
            live_ui = UiEditorPreferences{};
            theme_choice->SetSelection(0);
            font_spin->SetValue(static_cast<int>(live_settings.m_font_size));
            lig_switch->SetValue(live_settings.m_enable_ligatures);
            tab_choice->SetSelection(1);
            spaces_switch->SetValue(live_settings.m_insert_spaces);
            gutter_switch->SetValue(live_ui.m_show_line_numbers);
            active_line_switch->SetValue(live_ui.m_highlight_active_line);
            git_gutter_switch->SetValue(live_settings.m_show_git_gutter);
            autosave_choice->SetSelection(1);
            delay_spin->SetValue(1);
            apply_live();
            update_visibility();
            if (callbacks.m_on_toast) {
                callbacks.m_on_toast("Settings reset to defaults");
            }
        });

    auto *open_cfg_btn =
        new SettingsPillButton(footer_panel, registry, "Open config file", false, [&]() {
            if (callbacks.m_on_open_config_file) {
                callbacks.m_on_open_config_file();
                dlg.EndModal(wxID_OK);
            }
        });
    open_cfg_btn->Show(!settings_file.empty());

    auto *close_btn = new SettingsPillButton(footer_panel, registry, "Close", false,
                                             [&]() { dlg.EndModal(wxID_OK); });

    footer_sizer->Add(reset_btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, dlg.FromDIP(8));
    footer_sizer->Add(open_cfg_btn, 0, wxALIGN_CENTER_VERTICAL);
    footer_sizer->AddStretchSpacer(1);
    footer_sizer->Add(close_btn, 0, wxALIGN_CENTER_VERTICAL);
    footer_panel->SetSizer(footer_sizer);
    root_sizer->Add(footer_panel, 0, wxEXPAND | wxALL, dlg.FromDIP(10));

    // ── Live Binding & Theme Refresh ──────────────────────────────────────────
    reapply_dialog_theme = [&]() {
        const auto &ui = registry.Active().m_ui;
        dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
        dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));
        header_panel->SetBackgroundColour(to_wx_colour(ui.m_surface));
        footer_panel->SetBackgroundColour(to_wx_colour(ui.m_surface));
        detail_panel->SetBackgroundColour(to_wx_colour(ui.m_canvas));
        title_lbl->SetForegroundColour(to_wx_colour(ui.m_text_primary));
        sub_lbl->SetForegroundColour(to_wx_colour(ui.m_text_muted));
        search_ctrl->SetBackgroundColour(to_wx_colour(ui.m_canvas));
        search_ctrl->SetForegroundColour(to_wx_colour(ui.m_text_primary));
        for (auto *d : dividers) {
            d->SetBackgroundColour(to_wx_colour(ui.m_border));
        }
        for (auto *rp_item : row_panels) {
            rp_item->SetBackgroundColour(to_wx_colour(ui.m_canvas));
        }
        for (auto *pl : primary_labels) {
            pl->SetForegroundColour(to_wx_colour(ui.m_text_primary));
        }
        for (auto *ml : muted_labels) {
            ml->SetForegroundColour(to_wx_colour(ui.m_text_muted));
        }
        dlg.Refresh(true);
    };

    apply_live = [&]() {
        if (callbacks.m_on_apply) {
            callbacks.m_on_apply(live_settings, live_ui);
        }
        reapply_dialog_theme();
    };

    update_visibility = [&]() {
        const std::string q = to_lower_copy(search_ctrl->GetValue().utf8_string());
        for (const auto &r : all_rows) {
            bool show = false;
            if (q.empty()) {
                show = (r.m_category == active_category);
            } else {
                show = !r.m_keywords.empty() && (r.m_keywords.find(q) != std::string::npos);
            }
            if (show && r.m_extra_visible) {
                show = r.m_extra_visible();
            }
            r.m_row_panel->Show(show);
        }
        detail_panel->Layout();
        dlg.Layout();
    };

    search_ctrl->Bind(wxEVT_TEXT, [&](wxCommandEvent &) { update_visibility(); });

    dlg.SetSizer(root_sizer);
    reapply_dialog_theme();
    update_visibility();
    rail->SetFocus();
    dlg.CentreOnParent();
    (void)dlg.ShowModal();
}

}  // namespace uyawa::ui
