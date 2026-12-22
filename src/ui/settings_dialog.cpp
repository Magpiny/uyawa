// /////////////////////////////////////////////////////////////////////////////
// Name:        src/ui/settings_dialog.cpp
// Purpose:     MDL-styled Editor Settings modal dialog implementation
// Author:      Wanjare <wanjare@magpiny.dev>
// Created:     2026-12-21
// Copyright:   (c) 2026 Magpiny. All rights reserved.
// Licence:     Apache-2.0
// /////////////////////////////////////////////////////////////////////////////

// SPDX-License-Identifier: Apache-2.0

#include "uyawa/ui/settings_dialog.hpp"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/statline.h>
#include <wx/stattext.h>

#include <array>
#include <cstdint>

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

}  // namespace

void show_settings_dialog(wxWindow *parent, const uyawa::theme::ThemeRegistry &registry,
                          const uyawa::services::EditorSettings &current_settings,
                          const UiEditorPreferences &current_ui_prefs,
                          SettingsApplyCallback on_apply) {
    const auto &ui = registry.Active().m_ui;
    wxDialog dlg(parent, wxID_ANY, "Uyawa Settings", wxDefaultPosition, wxDefaultSize,
                 wxDEFAULT_DIALOG_STYLE);
    dlg.SetBackgroundColour(to_wx_colour(ui.m_surface));
    dlg.SetForegroundColour(to_wx_colour(ui.m_text_primary));

    auto *root = new wxBoxSizer(wxVERTICAL);

    auto *heading = new wxStaticText(&dlg, wxID_ANY, "Editor Preferences");
    wxFont h_font = heading->GetFont();
    h_font.SetPointSize(h_font.GetPointSize() + 3);
    h_font.SetWeight(wxFONTWEIGHT_BOLD);
    heading->SetFont(h_font);
    heading->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    root->Add(heading, 0, wxLEFT | wxRIGHT | wxTOP, dlg.FromDIP(16));

    auto *sub = new wxStaticText(&dlg, wxID_ANY,
                                 "Changes apply immediately to all open editor tabs and persist "
                                 "to your Uyawa configuration.");
    sub->SetForegroundColour(to_wx_colour(ui.m_text_muted));
    root->Add(sub, 0, wxLEFT | wxRIGHT | wxTOP | wxBOTTOM, dlg.FromDIP(12));

    auto *grid = new wxFlexGridSizer(2, dlg.FromDIP(10), dlg.FromDIP(16));
    grid->AddGrowableCol(1, 1);

    auto add_label = [&](const char *text) {
        auto *lbl = new wxStaticText(&dlg, wxID_ANY, text);
        lbl->SetForegroundColour(to_wx_colour(ui.m_text_primary));
        grid->Add(lbl, 0, wxALIGN_CENTER_VERTICAL);
    };

    // Theme choice
    add_label("Color Theme:");
    wxArrayString theme_names;
    int selected_theme = 0;
    for (std::size_t i = 0; i < kSettingsThemeOptions.size(); ++i) {
        theme_names.Add(kSettingsThemeOptions[i].m_label);
        if (kSettingsThemeOptions[i].m_id == current_settings.m_theme_id &&
            kSettingsThemeOptions[i].m_polarity == current_settings.m_polarity) {
            selected_theme = static_cast<int>(i);
        }
    }
    auto *theme_choice =
        new wxChoice(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, theme_names);
    theme_choice->SetSelection(selected_theme);
    grid->Add(theme_choice, 1, wxEXPAND);

    // Font size
    add_label("Editor Font Size (px):");
    auto *font_spin =
        new wxSpinCtrl(&dlg, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 10,
                       32, static_cast<int>(current_settings.m_font_size));
    grid->Add(font_spin, 1, wxEXPAND);

    // Tab width
    add_label("Tab Width:");
    wxArrayString tab_choices;
    tab_choices.Add("2 spaces");
    tab_choices.Add("4 spaces");
    tab_choices.Add("8 spaces");
    auto *tab_choice = new wxChoice(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, tab_choices);
    if (current_settings.m_tab_width == 2U) {
        tab_choice->SetSelection(0);
    } else if (current_settings.m_tab_width == 8U) {
        tab_choice->SetSelection(2);
    } else {
        tab_choice->SetSelection(1);
    }
    grid->Add(tab_choice, 1, wxEXPAND);

    // Autosave mode
    add_label("Autosave Mode:");
    wxArrayString autosave_choices;
    autosave_choices.Add("Off");
    autosave_choices.Add("After Delay");
    autosave_choices.Add("On Focus Change");
    auto *autosave_choice =
        new wxChoice(&dlg, wxID_ANY, wxDefaultPosition, wxDefaultSize, autosave_choices);
    switch (current_settings.m_autosave_mode) {
        case uyawa::core::AutosaveMode::OFF:
            autosave_choice->SetSelection(0);
            break;
        case uyawa::core::AutosaveMode::AFTER_DELAY:
            autosave_choice->SetSelection(1);
            break;
        case uyawa::core::AutosaveMode::ON_FOCUS_LOSS:
            autosave_choice->SetSelection(2);
            break;
    }
    grid->Add(autosave_choice, 1, wxEXPAND);

    // Autosave delay
    add_label("Autosave Delay (ms):");
    auto *delay_spin =
        new wxSpinCtrl(&dlg, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 250,
                       60000, static_cast<int>(current_settings.m_autosave_delay_ms));
    grid->Add(delay_spin, 1, wxEXPAND);

    root->Add(grid, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(16));

    // Checkboxes
    auto *spaces_cb = new wxCheckBox(&dlg, wxID_ANY, "Insert spaces when pressing Tab");
    spaces_cb->SetValue(current_settings.m_insert_spaces);
    spaces_cb->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    root->Add(spaces_cb, 0, wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(8));

    auto *gutter_cb = new wxCheckBox(&dlg, wxID_ANY, "Show line numbers in gutter");
    gutter_cb->SetValue(current_ui_prefs.m_show_line_numbers);
    gutter_cb->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    root->Add(gutter_cb, 0, wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(8));

    auto *active_line_cb = new wxCheckBox(&dlg, wxID_ANY, "Highlight active line");
    active_line_cb->SetValue(current_ui_prefs.m_highlight_active_line);
    active_line_cb->SetForegroundColour(to_wx_colour(ui.m_text_primary));
    root->Add(active_line_cb, 0, wxLEFT | wxRIGHT | wxBOTTOM, dlg.FromDIP(14));

    root->Add(new wxStaticLine(&dlg), 0, wxEXPAND | wxLEFT | wxRIGHT, dlg.FromDIP(16));

    auto gather_and_apply = [&]() {
        uyawa::services::EditorSettings next = current_settings;
        const int t_idx = theme_choice->GetSelection();
        if (t_idx >= 0 && static_cast<std::size_t>(t_idx) < kSettingsThemeOptions.size()) {
            next.m_theme_id = kSettingsThemeOptions[static_cast<std::size_t>(t_idx)].m_id;
            next.m_polarity = kSettingsThemeOptions[static_cast<std::size_t>(t_idx)].m_polarity;
        }
        next.m_font_size = static_cast<std::uint16_t>(font_spin->GetValue());

        const int tw_idx = tab_choice->GetSelection();
        next.m_tab_width = (tw_idx == 0) ? 2U : ((tw_idx == 2) ? 8U : 4U);
        next.m_insert_spaces = spaces_cb->GetValue();

        const int as_idx = autosave_choice->GetSelection();
        if (as_idx == 0) {
            next.m_autosave_mode = uyawa::core::AutosaveMode::OFF;
        } else if (as_idx == 2) {
            next.m_autosave_mode = uyawa::core::AutosaveMode::ON_FOCUS_LOSS;
        } else {
            next.m_autosave_mode = uyawa::core::AutosaveMode::AFTER_DELAY;
        }
        next.m_autosave_delay_ms = static_cast<std::uint32_t>(delay_spin->GetValue());

        UiEditorPreferences next_ui;
        next_ui.m_show_line_numbers = gutter_cb->GetValue();
        next_ui.m_highlight_active_line = active_line_cb->GetValue();

        if (on_apply) {
            on_apply(next, next_ui);
        }
    };

    auto *btn_row = new wxBoxSizer(wxHORIZONTAL);
    btn_row->AddStretchSpacer(1);

    auto *apply_btn = new wxButton(&dlg, wxID_APPLY, "Apply");
    apply_btn->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) { gather_and_apply(); });
    btn_row->Add(apply_btn, 0, wxRIGHT, dlg.FromDIP(8));

    auto *cancel_btn = new wxButton(&dlg, wxID_CANCEL, "Cancel");
    btn_row->Add(cancel_btn, 0, wxRIGHT, dlg.FromDIP(8));

    auto *save_btn = new wxButton(&dlg, wxID_OK, "Save");
    save_btn->SetDefault();
    save_btn->Bind(wxEVT_BUTTON, [&](wxCommandEvent &) {
        gather_and_apply();
        dlg.EndModal(wxID_OK);
    });
    btn_row->Add(save_btn, 0);

    root->Add(btn_row, 0, wxEXPAND | wxALL, dlg.FromDIP(14));

    dlg.SetSizerAndFit(root);
    dlg.CentreOnParent();
    (void)dlg.ShowModal();
}

}  // namespace uyawa::ui
