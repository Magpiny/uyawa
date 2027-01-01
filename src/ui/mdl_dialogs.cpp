// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/mdl_dialogs.cpp
// Purpose:     Custom owner-drawn MDL v2.0 + Tulivu Confirm, Prompt & Alert dialogs
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-22
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/mdl_dialogs.hpp"

#include <wx/dcbuffer.h>
#include <wx/dialog.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>
#include <cstdint>
#include <functional>

#include "uyawa/ui/wx_color_bridge.hpp"

namespace uyawa::ui {

namespace {

enum class PillTone : std::uint8_t { SECONDARY, PRIMARY, DESTRUCTIVE };

/// @brief Owner-drawn MDL v2.0 rounded pill button with hand cursor & hover feedback.
class MdlDialogButton final : public wxPanel {
   public:
    MdlDialogButton(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                    std::string label, PillTone tone, std::function<void()> on_click)
        : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE),
          m_registry(&registry),
          m_label(std::move(label)),
          m_tone(tone),
          m_on_click(std::move(on_click)) {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetCursor(wxCursor(wxCURSOR_HAND));

        wxClientDC dc(this);
        wxFont f(wxFontInfo(9.2).Family(wxFONTFAMILY_SWISS).Bold());
        dc.SetFont(f);
        const wxSize ext = dc.GetTextExtent(wxString::FromUTF8(m_label));
        SetMinSize(wxSize(std::max(FromDIP(82), ext.GetWidth() + FromDIP(28)), FromDIP(30)));

        Bind(wxEVT_PAINT, [this](wxPaintEvent &) {
            wxAutoBufferedPaintDC pdc(this);
            const wxSize sz = GetClientSize();
            const auto &theme = m_registry->Active();
            const auto &ui = theme.m_ui;

            pdc.SetPen(*wxTRANSPARENT_PEN);
            pdc.SetBrush(wxBrush(to_wx_colour(ui.m_surface)));
            pdc.DrawRectangle(wxRect(sz));

            std::uint32_t bg = ui.m_canvas;
            std::uint32_t fg = ui.m_text_primary;
            std::uint32_t border = ui.m_border_strong;
            if (m_tone == PillTone::PRIMARY) {
                bg = m_hover ? ui.m_accent_hover : ui.m_accent;
                fg = ui.m_on_accent;
                border = bg;
            } else if (m_tone == PillTone::DESTRUCTIVE) {
                bg = theme.m_status.m_error;
                fg = (theme.m_polarity == uyawa::theme::Polarity::DARK) ? 0x260E0CU : 0xF8FAFCU;
                border = bg;
            } else if (m_hover) {
                bg = ui.m_surface_elev;
            }

            pdc.SetPen(wxPen(to_wx_colour(border), 1));
            pdc.SetBrush(wxBrush(to_wx_colour(bg)));
            pdc.DrawRoundedRectangle(0, 0, sz.GetWidth(), sz.GetHeight(),
                                     static_cast<double>(FromDIP(6)));

            wxFont bf(wxFontInfo(9.2).Family(wxFONTFAMILY_SWISS).Bold());
            pdc.SetFont(bf);
            pdc.SetTextForeground(to_wx_colour(fg));
            const wxString ws = wxString::FromUTF8(m_label);
            const wxSize te = pdc.GetTextExtent(ws);
            pdc.DrawText(ws, (sz.GetWidth() - te.GetWidth()) / 2,
                         (sz.GetHeight() - te.GetHeight()) / 2);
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
    PillTone m_tone{PillTone::SECONDARY};
    std::function<void()> m_on_click;
    bool m_hover{false};
};

/// @brief Styled monospace pill card for file paths / technical details inside dialogs.
wxPanel *make_detail_pill(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                          std::string_view detail) {
    const auto &ui = registry.Active().m_ui;
    auto *card = new wxPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
    card->SetBackgroundColour(to_wx_colour(ui.m_sunken));
    auto *cs = new wxBoxSizer(wxVERTICAL);
    auto *txt = new wxStaticText(card, wxID_ANY, wxString::FromUTF8(detail));
    wxFont mf(wxFontInfo(8.8).Family(wxFONTFAMILY_TELETYPE));
    txt->SetFont(mf);
    txt->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    txt->Wrap(parent->FromDIP(420));
    cs->Add(txt, 0, wxEXPAND | wxALL, parent->FromDIP(9));
    card->SetSizer(cs);
    return card;
}

}  // namespace

bool show_mdl_confirm_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                             std::string_view title, std::string_view message,
                             std::string_view detail, std::string_view confirm_label,
                             std::string_view cancel_label, bool destructive) {
    const auto &theme = registry.Active();
    const auto &ui = theme.m_ui;

    wxDialog dlg(parent, wxID_ANY, wxString::FromUTF8(title), wxDefaultPosition, wxDefaultSize,
                 wxCAPTION | wxCLOSE_BOX | wxSTAY_ON_TOP);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));
    dlg.SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS)));

    auto *root = new wxBoxSizer(wxVERTICAL);

    // Top 2px semantic accent bar
    auto *accent_bar = new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxSize(-1, dlg.FromDIP(2)));
    accent_bar->SetBackgroundColour(
        to_wx_colour(destructive ? theme.m_status.m_error : ui.m_accent));
    root->Add(accent_bar, 0, wxEXPAND);

    auto *body = new wxBoxSizer(wxVERTICAL);

    auto *heading = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(title));
    heading->SetFont(wxFont(wxFontInfo(11.0).Family(wxFONTFAMILY_SWISS).Bold()));
    heading->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    body->Add(heading, 0, wxBOTTOM, dlg.FromDIP(6));

    auto *msg = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(message));
    msg->SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS)));
    msg->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    msg->Wrap(dlg.FromDIP(420));
    body->Add(msg, 0, wxBOTTOM, dlg.FromDIP(detail.empty() ? 16 : 10));

    if (!detail.empty()) {
        body->Add(make_detail_pill(&dlg, registry, detail), 0, wxEXPAND | wxBOTTOM,
                  dlg.FromDIP(16));
    }

    auto *btn_row = new wxBoxSizer(wxHORIZONTAL);
    btn_row->AddStretchSpacer(1);
    btn_row->Add(new MdlDialogButton(&dlg, registry, std::string(cancel_label), PillTone::SECONDARY,
                                     [&]() { dlg.EndModal(wxID_CANCEL); }),
                 0, wxRIGHT, dlg.FromDIP(8));
    btn_row->Add(new MdlDialogButton(&dlg, registry, std::string(confirm_label),
                                     destructive ? PillTone::DESTRUCTIVE : PillTone::PRIMARY,
                                     [&]() { dlg.EndModal(wxID_OK); }),
                 0);
    body->Add(btn_row, 0, wxEXPAND);

    root->Add(body, 1, wxEXPAND | wxALL, dlg.FromDIP(18));
    dlg.SetSizerAndFit(root);
    dlg.SetMinSize(wxSize(dlg.FromDIP(380), dlg.GetSize().GetHeight()));
    dlg.Fit();
    dlg.CentreOnParent();

    dlg.Bind(wxEVT_CHAR_HOOK, [&](wxKeyEvent &evt) {
        if (evt.GetKeyCode() == WXK_ESCAPE) {
            dlg.EndModal(wxID_CANCEL);
            return;
        }
        if (evt.GetKeyCode() == WXK_RETURN || evt.GetKeyCode() == WXK_NUMPAD_ENTER) {
            dlg.EndModal(wxID_OK);
            return;
        }
        evt.Skip();
    });

    return dlg.ShowModal() == wxID_OK;
}

MdlConfirmResult show_mdl_tri_confirm_dialog(wxWindow *parent,
                                             const uyawa::theme::ThemeRegistry &registry,
                                             std::string_view title, std::string_view message,
                                             std::string_view primary_label,
                                             std::string_view secondary_label,
                                             std::string_view cancel_label) {
    const auto &ui = registry.Active().m_ui;

    wxDialog dlg(parent, wxID_ANY, wxString::FromUTF8(title), wxDefaultPosition, wxDefaultSize,
                 wxCAPTION | wxCLOSE_BOX | wxSTAY_ON_TOP);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));
    dlg.SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS)));

    auto *root = new wxBoxSizer(wxVERTICAL);
    auto *accent_bar = new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxSize(-1, dlg.FromDIP(2)));
    accent_bar->SetBackgroundColour(to_wx_colour(ui.m_accent));
    root->Add(accent_bar, 0, wxEXPAND);

    auto *body = new wxBoxSizer(wxVERTICAL);
    auto *heading = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(title));
    heading->SetFont(wxFont(wxFontInfo(11.0).Family(wxFONTFAMILY_SWISS).Bold()));
    heading->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    body->Add(heading, 0, wxBOTTOM, dlg.FromDIP(6));

    auto *msg = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(message));
    msg->SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS)));
    msg->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    msg->Wrap(dlg.FromDIP(420));
    body->Add(msg, 0, wxBOTTOM, dlg.FromDIP(16));

    MdlConfirmResult result = MdlConfirmResult::CANCEL;
    auto *btn_row = new wxBoxSizer(wxHORIZONTAL);
    btn_row->Add(
        new MdlDialogButton(&dlg, registry, std::string(secondary_label), PillTone::SECONDARY,
                            [&]() {
                                result = MdlConfirmResult::SECONDARY;
                                dlg.EndModal(wxID_NO);
                            }),
        0);
    btn_row->AddStretchSpacer(1);
    btn_row->Add(new MdlDialogButton(&dlg, registry, std::string(cancel_label), PillTone::SECONDARY,
                                     [&]() {
                                         result = MdlConfirmResult::CANCEL;
                                         dlg.EndModal(wxID_CANCEL);
                                     }),
                 0, wxRIGHT, dlg.FromDIP(8));
    btn_row->Add(new MdlDialogButton(&dlg, registry, std::string(primary_label), PillTone::PRIMARY,
                                     [&]() {
                                         result = MdlConfirmResult::CONFIRM;
                                         dlg.EndModal(wxID_YES);
                                     }),
                 0);
    body->Add(btn_row, 0, wxEXPAND);

    root->Add(body, 1, wxEXPAND | wxALL, dlg.FromDIP(18));
    dlg.SetSizerAndFit(root);
    dlg.SetMinSize(wxSize(dlg.FromDIP(400), dlg.GetSize().GetHeight()));
    dlg.Fit();
    dlg.CentreOnParent();

    dlg.Bind(wxEVT_CHAR_HOOK, [&](wxKeyEvent &evt) {
        if (evt.GetKeyCode() == WXK_ESCAPE) {
            result = MdlConfirmResult::CANCEL;
            dlg.EndModal(wxID_CANCEL);
            return;
        }
        if (evt.GetKeyCode() == WXK_RETURN || evt.GetKeyCode() == WXK_NUMPAD_ENTER) {
            result = MdlConfirmResult::CONFIRM;
            dlg.EndModal(wxID_YES);
            return;
        }
        evt.Skip();
    });

    (void)dlg.ShowModal();
    return result;
}

std::optional<std::string> show_mdl_prompt_dialog(wxWindow *parent,
                                                  const uyawa::theme::ThemeRegistry &registry,
                                                  std::string_view title, std::string_view prompt,
                                                  std::string_view initial_value,
                                                  std::string_view ok_label) {
    const auto &ui = registry.Active().m_ui;

    wxDialog dlg(parent, wxID_ANY, wxString::FromUTF8(title), wxDefaultPosition, wxDefaultSize,
                 wxCAPTION | wxCLOSE_BOX | wxSTAY_ON_TOP);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));
    dlg.SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS)));

    auto *root = new wxBoxSizer(wxVERTICAL);
    auto *accent_bar = new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxSize(-1, dlg.FromDIP(2)));
    accent_bar->SetBackgroundColour(to_wx_colour(ui.m_accent));
    root->Add(accent_bar, 0, wxEXPAND);

    auto *body = new wxBoxSizer(wxVERTICAL);
    auto *lbl = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(prompt));
    lbl->SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS).Bold()));
    lbl->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    body->Add(lbl, 0, wxBOTTOM, dlg.FromDIP(8));

    auto *input =
        new wxTextCtrl(&dlg, wxID_ANY, wxString::FromUTF8(initial_value), wxDefaultPosition,
                       wxSize(dlg.FromDIP(380), -1), wxTE_PROCESS_ENTER);
    input->SetBackgroundColour(to_wx_colour(ui.m_canvas));
    input->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    input->SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS)));
    input->SelectAll();
    body->Add(input, 0, wxEXPAND | wxBOTTOM, dlg.FromDIP(14));

    auto *btn_row = new wxBoxSizer(wxHORIZONTAL);
    btn_row->AddStretchSpacer(1);
    btn_row->Add(new MdlDialogButton(&dlg, registry, "Cancel", PillTone::SECONDARY,
                                     [&]() { dlg.EndModal(wxID_CANCEL); }),
                 0, wxRIGHT, dlg.FromDIP(8));
    btn_row->Add(new MdlDialogButton(&dlg, registry, std::string(ok_label), PillTone::PRIMARY,
                                     [&]() { dlg.EndModal(wxID_OK); }),
                 0);
    body->Add(btn_row, 0, wxEXPAND);

    root->Add(body, 1, wxEXPAND | wxALL, dlg.FromDIP(18));
    dlg.SetSizerAndFit(root);
    dlg.CentreOnParent();

    input->Bind(wxEVT_TEXT_ENTER, [&](wxCommandEvent &) { dlg.EndModal(wxID_OK); });
    dlg.Bind(wxEVT_CHAR_HOOK, [&](wxKeyEvent &evt) {
        if (evt.GetKeyCode() == WXK_ESCAPE) {
            dlg.EndModal(wxID_CANCEL);
            return;
        }
        evt.Skip();
    });
    input->SetFocus();

    if (dlg.ShowModal() == wxID_OK) {
        return input->GetValue().utf8_string();
    }
    return std::nullopt;
}

void show_mdl_message_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                             std::string_view title, std::string_view message,
                             std::string_view detail, bool is_error) {
    const auto &theme = registry.Active();
    const auto &ui = theme.m_ui;

    wxDialog dlg(parent, wxID_ANY, wxString::FromUTF8(title), wxDefaultPosition, wxDefaultSize,
                 wxCAPTION | wxCLOSE_BOX | wxSTAY_ON_TOP);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));
    dlg.SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS)));

    auto *root = new wxBoxSizer(wxVERTICAL);
    auto *accent_bar = new wxPanel(&dlg, wxID_ANY, wxDefaultPosition, wxSize(-1, dlg.FromDIP(2)));
    accent_bar->SetBackgroundColour(to_wx_colour(is_error ? theme.m_status.m_error : ui.m_accent));
    root->Add(accent_bar, 0, wxEXPAND);

    auto *body = new wxBoxSizer(wxVERTICAL);
    auto *heading = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(title));
    heading->SetFont(wxFont(wxFontInfo(11.0).Family(wxFONTFAMILY_SWISS).Bold()));
    heading->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    body->Add(heading, 0, wxBOTTOM, dlg.FromDIP(6));

    auto *msg = new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(message));
    msg->SetFont(wxFont(wxFontInfo(9.5).Family(wxFONTFAMILY_SWISS)));
    msg->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    msg->Wrap(dlg.FromDIP(420));
    body->Add(msg, 0, wxBOTTOM, dlg.FromDIP(detail.empty() ? 16 : 10));

    if (!detail.empty()) {
        body->Add(make_detail_pill(&dlg, registry, detail), 0, wxEXPAND | wxBOTTOM,
                  dlg.FromDIP(16));
    }

    auto *btn_row = new wxBoxSizer(wxHORIZONTAL);
    btn_row->AddStretchSpacer(1);
    btn_row->Add(new MdlDialogButton(&dlg, registry, "OK", PillTone::PRIMARY,
                                     [&]() { dlg.EndModal(wxID_OK); }),
                 0);
    body->Add(btn_row, 0, wxEXPAND);

    root->Add(body, 1, wxEXPAND | wxALL, dlg.FromDIP(18));
    dlg.SetSizerAndFit(root);
    dlg.SetMinSize(wxSize(dlg.FromDIP(360), dlg.GetSize().GetHeight()));
    dlg.Fit();
    dlg.CentreOnParent();

    dlg.Bind(wxEVT_CHAR_HOOK, [&](wxKeyEvent &evt) {
        if (evt.GetKeyCode() == WXK_ESCAPE || evt.GetKeyCode() == WXK_RETURN ||
            evt.GetKeyCode() == WXK_NUMPAD_ENTER) {
            dlg.EndModal(wxID_OK);
            return;
        }
        evt.Skip();
    });

    (void)dlg.ShowModal();
}

}  // namespace uyawa::ui
